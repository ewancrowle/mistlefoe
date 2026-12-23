#include "gfx/renderer.h"

#include <bx/math.h>

#include <algorithm>

#include "shaders/fs_blur.h"
#include "shaders/fs_ground.h"
#include "shaders/fs_pixel.h"
#include "shaders/fs_present.h"
#include "shaders/fs_scene.h"
#include "shaders/fs_shadow.h"
#include "shaders/fs_ui.h"
#include "shaders/vs_ground.h"
#include "shaders/vs_quad.h"
#include "shaders/vs_scene.h"
#include "shaders/vs_shadow.h"
#include "shaders/vs_ui.h"

namespace mf {

namespace {
constexpr float kEyeDistance = 60, kFar = 120;
constexpr uint16_t kShadowSize = 2048;
constexpr float kShadowRadius = 23;
constexpr float kMaskHalf = 60;
constexpr int kLights = 16;
constexpr uint16_t kInstanceStride = 64;
enum View : bgfx::ViewId { ShadowView, SceneView, PixelView, BlurH, BlurV, PresentView, UiView };

template <size_t A, size_t B>
bgfx::ProgramHandle program(const uint8_t (&vs)[A], const uint8_t (&fs)[B]) {
  return bgfx::createProgram(bgfx::createShader(bgfx::makeRef(vs, A)), bgfx::createShader(bgfx::makeRef(fs, B)), true);
}
}  // namespace

V3 Camera::forward() const { return {-std::sin(yaw) * std::cos(pitch), -std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
V3 Camera::right() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }
V3 Camera::up() const { return cross(right(), forward()); }

// The browser paces frames itself; a native window has to ask to wait for the display.
#ifdef __EMSCRIPTEN__
static constexpr uint32_t kReset = BGFX_RESET_NONE;
#elif defined(__ANDROID__)
// Present at the end of a frame: by the next one the surface may be gone.
static constexpr uint32_t kReset = BGFX_RESET_VSYNC | BGFX_RESET_FLIP_AFTER_RENDER;
#else
static constexpr uint32_t kReset = BGFX_RESET_VSYNC;
#endif

bool Renderer::init(void* window, void* display, void* context, int w, int h) {
  bgfx::Init init;
#ifdef _WIN32
  init.type = bgfx::RendererType::Direct3D11;  // the only one its shaders are built for
#else
  init.type = bgfx::RendererType::Count;
#endif
  init.swapChain.nwh = window;
  init.swapChain.ndt = display;
  init.platformData.context = context;
  init.swapChain.width = w;
  init.swapChain.height = h;
  init.reset = kReset;
  init.limits.minTransientVbSize = 4 << 20;
  if (!bgfx::init(init)) return false;
  window_ = window, w_ = w, h_ = h;

  meshLayout_.begin()
      .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
      .add(bgfx::Attrib::Normal, 4, bgfx::AttribType::Uint8, true)
      .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
      .add(bgfx::Attrib::Color1, 4, bgfx::AttribType::Uint8, true)
      .end();
  quadLayout_.begin().add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float).end();
  uiLayout_.begin()
      .add(bgfx::Attrib::Position, 2, bgfx::AttribType::Float)
      .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
      .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
      .end();

  scene_ = program(vs_scene, fs_scene);
  shadow_ = program(vs_shadow, fs_shadow);
  ground_ = program(vs_ground, fs_ground);
  pixel_ = program(vs_quad, fs_pixel);
  blur_ = program(vs_quad, fs_blur);
  present_ = program(vs_quad, fs_present);
  ui_ = program(vs_ui, fs_ui);

  static const float tri[] = {-1, -1, 0, 3, -1, 0, -1, 3, 0};
  quadVb_ = bgfx::createVertexBuffer(bgfx::makeRef(tri, sizeof tri), quadLayout_);

  auto vec = [](const char* n, uint16_t c = 1) { return bgfx::createUniform(n, bgfx::UniformType::Vec4, c); };
  auto tex = [](const char* n) { return bgfx::createUniform(n, bgfx::UniformType::Sampler); };
  uTime_ = vec("u_time"), uSunDir_ = vec("u_sunDir"), uSunColor_ = vec("u_sunColor"), uSky_ = vec("u_skyColor");
  uGnd_ = vec("u_groundColor"), uFocus_ = vec("u_focus"), uViewDir_ = vec("u_viewDir");
  uShadowMtx_ = bgfx::createUniform("u_shadowMtx", bgfx::UniformType::Mat4);
  uLightPos_ = vec("u_lightPos", kLights), uLightColor_ = vec("u_lightColor", kLights), uLightCount_ = vec("u_lightCount");
  uGround_ = vec("u_ground"), uPulse_ = vec("u_pulse"), uPulseColor_ = vec("u_pulseColor");
  uRes_ = vec("u_res"), uEdge_ = vec("u_edge"), uGrade_ = vec("u_grade"), uOrigin_ = vec("u_origin");
  uBlur_ = vec("u_blur"), uPresent_ = vec("u_present"), uScale_ = vec("u_scale"), uScreen_ = vec("u_screen");
  sShadow_ = tex("s_shadow"), sMask_ = tex("s_mask"), sColor_ = tex("s_color"), sNormal_ = tex("s_normal");
  sDepth_ = tex("s_depth"), sBloom_ = tex("s_bloom");

  shadowTex_ = bgfx::createTexture2D(kShadowSize, kShadowSize, false, 1, bgfx::TextureFormat::D16,
                                     BGFX_TEXTURE_RT | BGFX_SAMPLER_COMPARE_LEQUAL | BGFX_SAMPLER_UVW_CLAMP);
  shadowFb_ = bgfx::createFrameBuffer(1, &shadowTex_, true);
  createTargets();
  return true;
}

void Renderer::setPixelSize(int px) {
  if (px == pxSetting_) return;
  pxSetting_ = px;
  createTargets();
}

void Renderer::setRows(float rows) {
  if (rows == rows_) return;
  rows_ = rows;
  createTargets();
}

void Renderer::resize(void* window, int w, int h) {
  if (window == window_ && w == w_ && h == h_) return;
  window_ = window, w_ = w, h_ = h;
  bgfx::SwapChain sc;
  sc.nwh = window;
  sc.width = w, sc.height = h;
  bgfx::reset(kReset, &sc);
  createTargets();
}

void Renderer::destroyTargets() {
  if (!targets_) return;
  bgfx::destroy(sceneFb_);
  bgfx::destroy(inkFb_);
  for (auto fb : bloomFb_) bgfx::destroy(fb);
  targets_ = false;
}

void Renderer::createTargets() {
  destroyTargets();
  px_ = pxSetting_ > 0 ? pxSetting_ : std::max(1, int(std::lround(h_ / rows_)));
  // Two spare pixels hide the sub-pixel scroll at the borders.
  lw_ = (w_ + px_ - 1) / px_ + 2;
  lh_ = (h_ + px_ - 1) / px_ + 2;
  const uint64_t point = BGFX_TEXTURE_RT | BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP;
  colorTex_ = bgfx::createTexture2D(lw_, lh_, false, 1, bgfx::TextureFormat::RGBA8, point);
  normalTex_ = bgfx::createTexture2D(lw_, lh_, false, 1, bgfx::TextureFormat::RGBA8, point);
  depthTex_ = bgfx::createTexture2D(lw_, lh_, false, 1, bgfx::TextureFormat::D24S8, point);
  bgfx::TextureHandle t[] = {colorTex_, normalTex_, depthTex_};
  sceneFb_ = bgfx::createFrameBuffer(3, t, true);
  inkTex_ = bgfx::createTexture2D(lw_, lh_, false, 1, bgfx::TextureFormat::RGBA8, point);
  inkFb_ = bgfx::createFrameBuffer(1, &inkTex_, true);
  for (int i = 0; i < 2; i++) {
    bloomTex_[i] = bgfx::createTexture2D(std::max(1, lw_ / 3), std::max(1, lh_ / 3), false, 1, bgfx::TextureFormat::RGBA8,
                                         BGFX_TEXTURE_RT | BGFX_SAMPLER_UVW_CLAMP);
    bloomFb_[i] = bgfx::createFrameBuffer(1, &bloomTex_[i], true);
  }
  targets_ = true;
}

MeshId Renderer::addMesh(const MeshBuilder& m) {
  Mesh g;
  g.vb = bgfx::createVertexBuffer(bgfx::copy(m.verts.data(), uint32_t(m.verts.size() * sizeof(Vertex))), meshLayout_);
  g.ib = bgfx::createIndexBuffer(bgfx::copy(m.indices.data(), uint32_t(m.indices.size() * 4)), BGFX_BUFFER_INDEX32);
  m.bounds(g.center, g.radius);
  meshes_.push_back(std::move(g));
  return int(meshes_.size()) - 1;
}

void Renderer::setUiAtlas(const std::vector<uint8_t>& alpha, int w, int h) {
  atlas_ = bgfx::createTexture2D(uint16_t(w), uint16_t(h), false, 1, bgfx::TextureFormat::R8, BGFX_SAMPLER_POINT | BGFX_SAMPLER_UVW_CLAMP,
                                 bgfx::copy(alpha.data(), uint32_t(alpha.size())));
}

void Renderer::setGround(const Village& v) {
  const float g = 75;
  const float q[] = {-g, 0, -g, g, 0, -g, g, 0, g, -g, 0, -g, g, 0, g, -g, 0, g};
  groundVb_ = bgfx::createVertexBuffer(bgfx::copy(q, sizeof q), quadLayout_);

  // Signed distances packed into bytes: one half is the border of each area.
  const int n = 512;
  std::vector<uint8_t> px(n * n * 4);
  Rng rng(77);
  struct Blob { float x, z, r; };
  std::vector<Blob> blobs;
  for (int i = 0; i < 70; i++) blobs.push_back({rng.range(-45, 45), rng.range(-45, 45), rng.range(1.5f, 4.0f)});
  auto byte = [](float f) { return uint8_t(clamp(f, 0, 1) * 255); };
  for (int j = 0; j < n; j++)
    for (int i = 0; i < n; i++) {
      float x = ((i + 0.5f) / n * 2 - 1) * kMaskHalf, z = ((j + 0.5f) / n * 2 - 1) * kMaskHalf;
      float stone = 10.6f - std::sqrt(x * x + z * z), dirt = -99;
      for (auto& p : v.paths)
        for (size_t k = 0; k + 1 < p.points.size(); k++) {
          V2 a = p.points[k], b = p.points[k + 1];
          float dx = b.x - a.x, dz = b.y - a.y;
          float t = clamp(((x - a.x) * dx + (z - a.y) * dz) / (dx * dx + dz * dz), 0, 1);
          float d = p.width * 0.5f - std::hypot(x - a.x - dx * t, z - a.y - dz * t);
          (p.stone ? stone : dirt) = std::max(p.stone ? stone : dirt, d);
        }
      float e = std::hypot((x - v.pondX) / v.pondRx, (z - v.pondZ) / v.pondRz);
      float bare = 0.1f + 0.35f * smooth(-2.2f, 0.0f, std::max(stone, dirt));
      for (auto& b : blobs) bare = std::max(bare, 0.85f * (1 - std::hypot(x - b.x, z - b.z) / b.r));
      uint8_t* o = &px[(j * n + i) * 4];
      o[0] = byte(0.5f + stone / 3), o[1] = byte(0.5f + dirt / 3), o[2] = byte(0.5f + (1 - e) * 1.4f), o[3] = byte(bare);
    }
  mask_ = bgfx::createTexture2D(n, n, false, 1, bgfx::TextureFormat::RGBA8, BGFX_SAMPLER_UVW_CLAMP, bgfx::copy(px.data(), uint32_t(px.size())));
}

void Renderer::begin(const FrameParams& f) {
  f_ = f;
  lights_.clear();
  for (auto& m : meshes_) m.batch.clear();

  // Snap the camera to whole low-res pixels, and remember the rest for the
  // final upscale. Edges hold still while the view still scrolls smoothly.
  auto& c = f_.camera;
  V3 r = c.right(), u = c.up(), d = c.forward();
  upp_ = c.height / (float(h_) / px_);
  float a = dot(c.target, r) / upp_, b = dot(c.target, u) / upp_;
  originX_ = std::floor(a + 0.5f), originY_ = std::floor(b + 0.5f);
  fracX_ = a - originX_, fracY_ = b - originY_;
  V3 t = c.target - r * (fracX_ * upp_) - u * (fracY_ * upp_);
  eye_ = t - d * kEyeDistance;

  float n = f.night;
  sunDir_ = normalize({0.78f, lerp(0.66f, 0.9f, n), -0.38f});
  sun_ = n < 0.5f ? mix(hex(0xffd29a) * 1.16f, hex(0xff9a68) * 0.98f, n * 2) : mix(hex(0xff9a68) * 0.98f, hex(0x6f86d8) * 0.55f, n * 2 - 1);
  sky_ = n < 0.5f ? mix(hex(0x8089c4), hex(0x716aa8), n * 2) : mix(hex(0x716aa8), hex(0x3f4682), n * 2 - 1);
  gnd_ = n < 0.5f ? mix(hex(0x77688a), hex(0x5f4c78), n * 2) : mix(hex(0x5f4c78), hex(0x2f2c55), n * 2 - 1);
}

void Renderer::draw(MeshId id, const Instance& i) {
  if (id < 0) return;
  auto& m = meshes_[id];
  // Anything that can neither be seen nor throw a visible shadow is skipped.
  V3 p = i.pos + rotateY(m.center, i.yaw) * i.scale - f_.camera.target;
  float reach = kShadowRadius + m.radius * i.scale + 3;
  if (p.x * p.x + p.z * p.z > reach * reach) return;
  const float d[16] = {i.pos.x, i.pos.y, i.pos.z, i.scale, std::sin(i.yaw), std::cos(i.yaw), i.stretch, i.lean,
                       i.tint.r, i.tint.g, i.tint.b, i.flash, i.frost, i.opacity, i.seeThrough, i.glow};
  m.batch.insert(m.batch.end(), d, d + 16);
}

void Renderer::quad(bgfx::ViewId view, bgfx::ProgramHandle prog) {
  bgfx::setVertexBuffer(0, quadVb_);
  bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A);
  bgfx::submit(view, prog);
}

void Renderer::end(const std::vector<UiVertex>& ui, const std::vector<uint16_t>& uiIndices) {
  const bgfx::Caps* caps = bgfx::getCaps();
  const bool ndc = caps->homogeneousDepth, bottom = caps->originBottomLeft;
  auto bv = [](V3 v) { return bx::Vec3(v.x, v.y, v.z); };

  // --- cameras
  float view[16], proj[16], sview[16], sproj[16];
  bx::mtxLookAt(view, bv(eye_), bv(eye_ + f_.camera.forward()), bv(f_.camera.up()), bx::Handedness::Right);
  float hx = lw_ * upp_ * 0.5f, hy = lh_ * upp_ * 0.5f;
  bx::mtxOrtho(proj, -hx, hx, -hy, hy, 0, kFar, 0, ndc, bx::Handedness::Right);

  V3 up{0, 1, 0};
  V3 sr = normalize(cross(up, sunDir_)), su = cross(sunDir_, sr);
  float texel = 2 * kShadowRadius / kShadowSize;
  V3 t = f_.camera.target;
  float sa = std::floor(dot(t, sr) / texel) * texel, sb = std::floor(dot(t, su) / texel) * texel;
  t = sr * sa + su * sb + sunDir_ * dot(t, sunDir_);
  bx::mtxLookAt(sview, bv(t + sunDir_ * 50), bv(t), bv(su), bx::Handedness::Right);
  bx::mtxOrtho(sproj, -kShadowRadius, kShadowRadius, -kShadowRadius, kShadowRadius, 0, 100, 0, ndc, bx::Handedness::Right);
  float svp[16];
  bx::mtxMul(svp, sview, sproj);
  const float sy = bottom ? 0.5f : -0.5f, sz = ndc ? 0.5f : 1.0f, tz = ndc ? 0.5f : 0.0f;
  const float crop[16] = {0.5f, 0, 0, 0, 0, sy, 0, 0, 0, 0, sz, 0, 0.5f, 0.5f, tz, 1};
  bx::mtxMul(shadowMtx_, svp, crop);

  bgfx::setViewFrameBuffer(ShadowView, shadowFb_);
  bgfx::setViewRect(ShadowView, 0, 0, kShadowSize, kShadowSize);
  bgfx::setViewClear(ShadowView, BGFX_CLEAR_DEPTH, 0, 1.0f, 0);
  bgfx::setViewTransform(ShadowView, sview, sproj);
  bgfx::setViewFrameBuffer(SceneView, sceneFb_);
  bgfx::setViewRect(SceneView, 0, 0, uint16_t(lw_), uint16_t(lh_));
  bgfx::setViewClear(SceneView, BGFX_CLEAR_COLOR | BGFX_CLEAR_DEPTH, 0x4a4468ff, 1.0f, 0);
  bgfx::setViewTransform(SceneView, view, proj);
  bgfx::touch(ShadowView);
  bgfx::touch(SceneView);

  // --- uniforms
  auto set = [](bgfx::UniformHandle h, float x, float y = 0, float z = 0, float w = 0) {
    const float v[4] = {x, y, z, w};
    bgfx::setUniform(h, v);
  };
  V3 fwd = f_.camera.forward();
  auto sceneUniforms = [&] {
    set(uTime_, f_.time, 1, 0, smooth(0.1f, 0.6f, f_.night));
    set(uSunDir_, sunDir_.x, sunDir_.y, sunDir_.z, 1);
    set(uSunColor_, sun_.r, sun_.g, sun_.b);
    set(uSky_, sky_.r, sky_.g, sky_.b);
    set(uGnd_, gnd_.r, gnd_.g, gnd_.b);
    set(uFocus_, f_.focus.x, f_.focus.y, f_.focus.z, f_.focusRadius);
    set(uViewDir_, fwd.x, fwd.y, fwd.z);
    bgfx::setUniform(uShadowMtx_, shadowMtx_);
    bgfx::setTexture(0, sShadow_, shadowTex_);
  };
  // The nearest lights win; each fades out before it can drop off the list.
  V3 at = f_.camera.target;
  auto dist = [&](const Light& l) { return std::hypot(l.pos.x - at.x, l.pos.z - at.z); };
  std::sort(lights_.begin(), lights_.end(), [&](const Light& a, const Light& b) { return dist(a) < dist(b); });
  int count = std::min<int>(int(lights_.size()), kLights);
  float edge = int(lights_.size()) > kLights ? dist(lights_[kLights]) : 30.0f;
  float lp[kLights][4] = {}, lc[kLights][4] = {};
  float level = lerp(0.35f, 1.15f, smooth(0.1f, 0.7f, f_.night));
  for (int i = 0; i < count; i++) {
    auto& l = lights_[i];
    float k = level * clamp((edge - dist(l)) / 2.5f, 0, 1);
    lp[i][0] = l.pos.x, lp[i][1] = l.pos.y, lp[i][2] = l.pos.z, lp[i][3] = l.radius;
    lc[i][0] = l.color.r * k, lc[i][1] = l.color.g * k, lc[i][2] = l.color.b * k;
  }
  auto lightUniforms = [&] {
    set(uLightCount_, float(count));
    bgfx::setUniform(uLightPos_, lp, kLights);
    bgfx::setUniform(uLightColor_, lc, kLights);
  };

  // --- geometry
  const uint64_t depthState = BGFX_STATE_WRITE_Z | BGFX_STATE_DEPTH_TEST_LEQUAL;
  const uint64_t colorState = depthState | BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A;
  for (auto& m : meshes_) {
    uint32_t n = uint32_t(m.batch.size() / 16);
    if (!n || bgfx::getAvailInstanceDataBuffer(n, kInstanceStride) < n) continue;
    bgfx::InstanceDataBuffer idb;
    bgfx::allocInstanceDataBuffer(&idb, n, kInstanceStride);
    std::copy(m.batch.begin(), m.batch.end(), reinterpret_cast<float*>(idb.data));
    set(uTime_, f_.time, 1);
    bgfx::setVertexBuffer(0, m.vb);
    bgfx::setIndexBuffer(m.ib);
    bgfx::setInstanceDataBuffer(&idb);
    bgfx::setState(depthState);
    bgfx::submit(ShadowView, shadow_);
    sceneUniforms();
    lightUniforms();
    bgfx::setVertexBuffer(0, m.vb);
    bgfx::setIndexBuffer(m.ib);
    bgfx::setInstanceDataBuffer(&idb);
    bgfx::setState(colorState);
    bgfx::submit(SceneView, scene_);
  }
  if (bgfx::isValid(groundVb_)) {
    sceneUniforms();
    lightUniforms();
    set(uGround_, kMaskHalf);
    set(uPulse_, f_.pulse.center.x, f_.pulse.radius, f_.pulse.center.z, f_.pulse.strength);
    set(uPulseColor_, f_.pulse.color.r, f_.pulse.color.g, f_.pulse.color.b);
    bgfx::setTexture(1, sMask_, mask_);
    bgfx::setVertexBuffer(0, groundVb_);
    bgfx::setState(colorState);
    bgfx::submit(SceneView, ground_);
  }

  // --- outline, glow, upscale
  auto pass = [&](bgfx::ViewId v, bgfx::FrameBufferHandle fb, int w, int h) {
    bgfx::setViewFrameBuffer(v, fb);
    bgfx::setViewRect(v, 0, 0, uint16_t(w), uint16_t(h));
    bgfx::setViewClear(v, BGFX_CLEAR_NONE);
  };
  float vs = bottom ? 1.0f : -1.0f;
  pass(PixelView, inkFb_, lw_, lh_);
  set(uTime_, f_.time);
  set(uSunColor_, sun_.r, sun_.g, sun_.b);
  set(uRes_, float(lw_), float(lh_), 1.0f / lw_, 1.0f / lh_);
  set(uEdge_, 0.28f, 0.42f, kFar, lerp(0.10f, 0.06f, f_.night));
  Rgb grade = mix({1.03f, 1.0f, 0.97f}, {0.97f, 0.98f, 1.06f}, f_.night);
  set(uGrade_, grade.r, grade.g, grade.b, f_.saturation);
  set(uOrigin_, originX_, originY_ * vs);
  bgfx::setTexture(0, sColor_, colorTex_);
  bgfx::setTexture(1, sNormal_, normalTex_);
  bgfx::setTexture(2, sDepth_, depthTex_);
  quad(PixelView, pixel_);

  int bw = std::max(1, lw_ / 3), bh = std::max(1, lh_ / 3);
  pass(BlurH, bloomFb_[0], bw, bh);
  set(uBlur_, 1.6f / bw, 0, 1);
  bgfx::setTexture(0, sColor_, inkTex_);
  quad(BlurH, blur_);
  pass(BlurV, bloomFb_[1], bw, bh);
  set(uBlur_, 0, 1.6f / bh, 0);
  bgfx::setTexture(0, sColor_, bloomTex_[0]);
  quad(BlurV, blur_);

  pass(PresentView, BGFX_INVALID_HANDLE, w_, h_);
  set(uScale_, float(w_) / px_ / lw_, float(h_) / px_ / lh_);
  set(uPresent_, (1 + fracX_) / lw_, (1 + fracY_ * vs) / lh_, lerp(0.75f, 1.5f, f_.night), 0.55f);
  set(uScreen_, f_.wash.r, f_.wash.g, f_.wash.b, f_.washAmount);
  bgfx::setTexture(0, sColor_, inkTex_);
  bgfx::setTexture(1, sBloom_, bloomTex_[1]);
  quad(PresentView, present_);

  // --- interface
  float ortho[16];
  bx::mtxOrtho(ortho, 0, float(w_), float(h_), 0, 0, 1, 0, ndc);
  pass(UiView, BGFX_INVALID_HANDLE, w_, h_);
  bgfx::setViewMode(UiView, bgfx::ViewMode::Sequential);
  bgfx::setViewTransform(UiView, nullptr, ortho);
  if (!ui.empty() && bgfx::isValid(atlas_)) {
    bgfx::TransientVertexBuffer tvb;
    bgfx::TransientIndexBuffer tib;
    if (bgfx::allocTransientBuffers(&tvb, uiLayout_, uint32_t(ui.size()), &tib, uint32_t(uiIndices.size()))) {
      std::copy(ui.begin(), ui.end(), reinterpret_cast<UiVertex*>(tvb.data));
      std::copy(uiIndices.begin(), uiIndices.end(), reinterpret_cast<uint16_t*>(tib.data));
      bgfx::setVertexBuffer(0, &tvb);
      bgfx::setIndexBuffer(&tib);
      bgfx::setTexture(0, sColor_, atlas_);
      bgfx::setState(BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA, BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA));
      bgfx::submit(UiView, ui_);
    }
  }
  bgfx::frame();
}

void Renderer::pickRay(float px, float py, V3& o, V3& d) const {
  auto& c = f_.camera;
  float x = (px / w_ - 0.5f) * w_ / px_ * upp_, y = (0.5f - py / h_) * h_ / px_ * upp_;
  d = c.forward();
  o = c.target + c.right() * x + c.up() * y - d * kEyeDistance;
}

bool Renderer::project(V3 p, float& px, float& py) const {
  auto& c = f_.camera;
  V3 r = p - c.target;
  px = (dot(r, c.right()) / upp_ * px_ / w_ + 0.5f) * w_;
  py = (0.5f - dot(r, c.up()) / upp_ * px_ / h_) * h_;
  return px >= 0 && py >= 0 && px <= w_ && py <= h_;
}

}  // namespace mf

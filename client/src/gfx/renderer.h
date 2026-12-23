#pragma once
#include <bgfx/bgfx.h>

#include <vector>

#include "gfx/mesh.h"
#include "world/village.h"

namespace mf {

using MeshId = int;

struct Instance {
  V3 pos;
  float scale = 1;
  float yaw = 0, stretch = 1, lean = 0;
  Rgb tint{1, 1, 1};
  float flash = 0, frost = 0, opacity = 1, seeThrough = 0, glow = 0;
};

struct Light {
  V3 pos;
  float radius;
  Rgb color;
};

struct Pulse {
  V3 center;
  float radius = 0, strength = 0;
  Rgb color;
};

struct Camera {
  V3 target;
  float yaw = kPi / 4, pitch = 38 * kDeg, height = 17;  // height: metres visible top to bottom
  V3 forward() const;
  V3 right() const;
  V3 up() const;
};

struct FrameParams {
  Camera camera;
  float time = 0;
  float night = 0;       // 0 golden afternoon .. 1 moonlight
  V3 focus;              // things in front of this point dissolve
  float focusRadius = 0;
  Pulse pulse;
  Rgb wash;              // full-screen colour, for stuns and fades
  float washAmount = 0;
  float saturation = 1.06f;
};

struct UiVertex {
  float x, y, u, v;
  uint32_t abgr;
};

class Renderer {
 public:
  bool init(void* window, void* display, void* context, int w, int h);
  void resize(void* window, int w, int h);
  void setPixelSize(int px);  // 0 picks one from the window height
  void setRows(float rows);   // how many low-res rows the automatic size aims for
  int width() const { return w_; }
  int height() const { return h_; }

  MeshId addMesh(const MeshBuilder& m);
  void setGround(const Village& v);
  void setUiAtlas(const std::vector<uint8_t>& alpha, int w, int h);

  void begin(const FrameParams& f);
  void light(const Light& l) { lights_.push_back(l); }
  void draw(MeshId mesh, const Instance& i);
  void end(const std::vector<UiVertex>& ui, const std::vector<uint16_t>& uiIndices);

  // World point under a framebuffer pixel, as a ray for picking.
  void pickRay(float px, float py, V3& origin, V3& dir) const;
  bool project(V3 world, float& px, float& py) const;

 private:
  struct Mesh {
    bgfx::VertexBufferHandle vb;
    bgfx::IndexBufferHandle ib;
    V3 center;
    float radius;
    std::vector<float> batch;
  };
  void createTargets();
  void destroyTargets();
  void quad(bgfx::ViewId view, bgfx::ProgramHandle prog);
  void setSceneUniforms();

  int w_ = 0, h_ = 0, px_ = 3, pxSetting_ = 0, lw_ = 0, lh_ = 0;
  float rows_ = 360;
  FrameParams f_;
  std::vector<Light> lights_;
  std::vector<Mesh> meshes_;
  float upp_ = 0.05f, fracX_ = 0, fracY_ = 0, originX_ = 0, originY_ = 0;
  V3 eye_, sunDir_;
  Rgb sun_, sky_, gnd_;
  float shadowMtx_[16];
  bool targets_ = false;
  void* window_ = nullptr;

  bgfx::VertexLayout meshLayout_, quadLayout_, uiLayout_;
  bgfx::ProgramHandle scene_, shadow_, ground_, pixel_, blur_, present_, ui_;
  bgfx::VertexBufferHandle quadVb_, groundVb_ = BGFX_INVALID_HANDLE;
  bgfx::TextureHandle mask_ = BGFX_INVALID_HANDLE, atlas_ = BGFX_INVALID_HANDLE;
  bgfx::TextureHandle shadowTex_, colorTex_, normalTex_, depthTex_, inkTex_, bloomTex_[2];
  bgfx::FrameBufferHandle shadowFb_, sceneFb_, inkFb_, bloomFb_[2];
  bgfx::UniformHandle uTime_, uSunDir_, uSunColor_, uSky_, uGnd_, uFocus_, uViewDir_, uShadowMtx_, uLightPos_, uLightColor_, uLightCount_;
  bgfx::UniformHandle uGround_, uPulse_, uPulseColor_, uRes_, uEdge_, uGrade_, uOrigin_, uBlur_, uPresent_, uScale_, uScreen_;
  bgfx::UniformHandle sShadow_, sMask_, sColor_, sNormal_, sDepth_, sBloom_;
};

}  // namespace mf

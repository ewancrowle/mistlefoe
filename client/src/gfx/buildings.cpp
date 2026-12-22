#include "gfx/models.h"

namespace mf {
using namespace pal;

namespace {

constexpr float kFloor = 2.45f;

Rgb roofColor(const std::string& n) {
  if (n == "red") return hex(0xa9493c);
  if (n == "green") return hex(0x55745a);
  if (n == "slate") return hex(0x646a88);
  return hex(0x8d5644);
}

// Runs f(face width) once per wall, in a frame whose +z looks out of that wall.
template <class F>
void eachWall(MeshBuilder& m, float w, float d, F f) {
  for (int s = 0; s < 4; s++) {
    ScopedFrame fr(m);
    m.turn(s * kPi / 2);
    bool side = s % 2;
    m.move(0, 0, (side ? w : d) * 0.5f);
    f(side ? d : w, s);
  }
}

void window(MeshBuilder& m, float x, float y, float w, float h, bool lit, bool shutters = false, bool arched = false) {
  ScopedFrame f(m);
  m.move(x, y, 0);
  Rgb frame = m.rng.chance(0.5f) ? woodPale : beam;
  if (lit) m.paint(pal::window, 0.04f).glow(1);
  else m.paint(pane);
  m.box(0, 0, 0.03f, w, h, 0.05f);
  if (arched) {
    m.box(0, h, 0.03f, w * 0.72f, h * 0.14f, 0.05f);
    m.paint(frame).beam({-w * 0.56f, h, 0.07f}, {0, h * 1.24f, 0.07f}, 0.1f);
    m.beam({w * 0.56f, h, 0.07f}, {0, h * 1.24f, 0.07f}, 0.1f);
  } else {
    m.paint(frame).box(0, h, 0.07f, w + 0.24f, 0.11f, 0.12f);
  }
  m.paint(frame);
  m.box(-w * 0.5f - 0.04f, 0, 0.07f, 0.1f, h, 0.1f);
  m.box(w * 0.5f + 0.04f, 0, 0.07f, 0.1f, h, 0.1f);
  m.box(0, 0, 0.07f, 0.06f, h, 0.06f);
  m.box(0, h * 0.5f, 0.07f, w, 0.06f, 0.06f);
  m.box(0, -0.12f, 0.11f, w + 0.34f, 0.12f, 0.24f);
  m.paint(snow).box(0, 0, 0.13f, w + 0.26f, 0.07f, 0.2f);
  if (shutters)
    for (float s : {-1.0f, 1.0f}) {
      m.paint(green, 0.06f).box(s * (w * 0.5f + 0.27f), -0.02f, 0.06f, 0.3f, h + 0.04f, 0.07f);
      m.paint(firLight).box(s * (w * 0.5f + 0.27f), h * 0.3f, 0.1f, 0.2f, 0.06f, 0.03f);
      m.box(s * (w * 0.5f + 0.27f), h * 0.65f, 0.1f, 0.2f, 0.06f, 0.03f);
    }
}

void door(MeshBuilder& m, float x, Rgb color, bool wide = false) {
  ScopedFrame f(m);
  m.move(x, 0, 0);
  float w = wide ? 1.5f : 1.0f;
  m.paint(stone, 0.05f).box(0, 0, 0.35f, w + 0.6f, 0.14f, 0.7f);
  m.paint(snow).box(-w * 0.4f, 0.14f, 0.5f, 0.5f, 0.05f, 0.34f);
  for (int i = 0; i < 5; i++) m.paint(color, 0.08f).box(-w * 0.4f + i * w * 0.2f, 0.14f, 0.05f, w * 0.195f, 1.8f, 0.08f);
  m.paint(beam);
  m.box(-w * 0.5f - 0.08f, 0, 0.08f, 0.16f, 2.0f, 0.16f);
  m.box(w * 0.5f + 0.08f, 0, 0.08f, 0.16f, 2.0f, 0.16f);
  m.box(0, 1.94f, 0.08f, w + 0.46f, 0.16f, 0.18f);
  m.paint(iron).box(0, 0.5f, 0.1f, w * 0.85f, 0.06f, 0.03f);
  m.box(0, 1.6f, 0.1f, w * 0.85f, 0.06f, 0.03f);
  m.paint(gold).box(w * 0.33f, 0.98f, 0.12f, 0.08f, 0.08f, 0.06f);
  wreath(m, 0, 1.38f, 0.14f, 0.23f);
  // Little hood with snow.
  ScopedFrame h(m);
  m.move(0, 2.32f, 0.02f);
  m.tiltX(0.45f);
  m.paint(woodDark).box(0, 0, 0.36f, w + 0.8f, 0.08f, 0.8f);
  m.paint(snow).box(0.04f, 0.08f, 0.33f, w + 0.7f, 0.12f, 0.66f);
}

void stoneFace(MeshBuilder& m, float w, float h, float rowH, float fill) {
  int rows = std::max(1, int(h / rowH));
  float rh = h / rows;
  for (int r = 0; r < rows; r++) {
    float x = -w * 0.5f + (r % 2 ? 0.0f : -0.2f);
    while (x < w * 0.5f) {
      float l = m.rng.range(0.42f, 0.85f), a = std::max(x, -w * 0.5f), b = std::min(x + l, w * 0.5f);
      if (b - a > 0.12f && m.rng.chance(fill)) {
        Rgb c = m.rng.chance(0.2f) ? mix(stone, hex(0x9a8272), 0.7f) : m.rng.chance(0.2f) ? stoneDark : stone;
        m.paint(c, 0.09f).box((a + b) * 0.5f, r * rh + 0.02f, 0.0f, b - a - 0.05f, rh - 0.05f, m.rng.range(0.08f, 0.16f));
      }
      x += l;
    }
  }
}

void plankFace(MeshBuilder& m, float w, float h, Rgb c) {
  int n = std::max(2, int(w / 0.33f));
  float pw = w / n;
  for (int i = 0; i < n; i++) m.paint(c, 0.1f).box(-w * 0.5f + (i + 0.5f) * pw, 0, 0.0f, pw - 0.03f, h - m.rng.range(0, 0.03f), 0.08f);
}

void beamFace(MeshBuilder& m, float w, float h, bool braces) {
  Rgb c = beam;
  m.paint(c, 0.05f);
  m.box(0, 0, 0.03f, w + 0.12f, 0.17f, 0.16f);
  m.box(0, h - 0.17f, 0.03f, w + 0.12f, 0.17f, 0.16f);
  for (float s : {-1.0f, 1.0f}) m.box(s * (w * 0.5f - 0.05f), 0, 0.03f, 0.2f, h, 0.18f);
  int n = std::max(1, int(w / 1.55f));
  float step = w / n;
  for (int i = 1; i < n; i++) m.paint(c, 0.06f).box(-w * 0.5f + i * step, 0, 0.03f, 0.13f, h, 0.12f);
  if (!braces) return;
  for (int i = 0; i < n; i += std::max(1, n - 1)) {
    float x0 = -w * 0.5f + i * step + 0.1f, x1 = x0 + step - 0.2f;
    if (i == 0) std::swap(x0, x1);
    m.paint(c, 0.06f).beam({x0, 0.15f, 0.05f}, {x1, h - 0.15f, 0.05f}, 0.1f, 0.12f);
    if (n == 1) break;
  }
}

// Walls of one storey: solid core plus surface detail on all four faces.
void storey(MeshBuilder& m, const std::string& style, float w, float d, float h, float jetty) {
  Rgb core = style == "stone" ? stoneDark : style == "plaster" ? plaster : style == "plank" ? hex(0x7c2f2c) : woodDark;
  m.paint(core).box(0, 0, 0, w, h, d);
  eachWall(m, w, d, [&](float fw, int) {
    if (style == "stone") {
      stoneFace(m, fw, h, 0.34f, 0.86f);
    } else if (style == "plaster") {
      // A few brick patches where the render has come away.
      for (int i = 0; i < 4; i++) m.paint(hex(0xd9bf98), 0.05f).box(m.rng.range(-fw * 0.42f, fw * 0.42f), m.rng.range(0.3f, h - 0.5f), 0.01f, 0.36f, 0.13f, 0.03f);
      beamFace(m, fw, h, true);
    } else if (style == "plank") {
      plankFace(m, fw, h, hex(0xa23c36));
      m.paint(cream).box(0, h - 0.16f, 0.05f, fw + 0.1f, 0.14f, 0.08f);
      for (float s : {-1.0f, 1.0f}) m.box(s * (fw * 0.5f - 0.04f), 0, 0.05f, 0.18f, h, 0.1f);
    } else {
      plankFace(m, fw, h, wood);
      beamFace(m, fw, h, false);
    }
  });
  if (jetty > 0)  // joist ends under an overhanging floor
    eachWall(m, w, d, [&](float fw, int) {
      for (float x = -fw * 0.5f + 0.3f; x < fw * 0.5f; x += 0.75f) m.paint(beam, 0.08f).box(x, -0.2f, 0.02f, 0.17f, 0.2f, jetty * 1.2f + 0.2f);
    });
}

void bulbsAlong(MeshBuilder& m, V3 a, V3 b, int first) {
  float len = length(b - a);
  int n = std::max(2, int(len / 0.42f));
  for (int i = 0; i <= n; i++) {
    V3 p = lerp(a, b, float(i) / n);
    m.paint(bulbColor(first + i)).glow(1).box(p.x, p.y - 0.16f - 0.06f * (i % 2), p.z, 0.1f, 0.13f, 0.1f);
  }
}

// Gable roof with its ridge along z. Every shingle is a box; above a ragged
// line they give way to snow.
void gableRoof(MeshBuilder& m, float w, float d, float y, float rise, float over, Rgb color, float snowLine) {
  float half = w * 0.5f, slope = std::sqrt(half * half + rise * rise);
  float c = half / slope, s = rise / slope;
  float length_ = slope + over, zlen = d + over * 2;
  int rows = std::max(4, int(length_ / 0.42f)), cols = std::max(6, int(zlen / 0.46f));
  float rl = length_ / rows, cl = zlen / cols;
  std::vector<float> line(cols + 1);
  for (float side : {-1.0f, 1.0f}) {
    float v = snowLine;
    for (auto& l : line) {
      v = lerp(v + m.rng.range(-0.17f, 0.17f), snowLine, 0.3f);
      l = v;
    }
    ScopedFrame f(m);
    V3 up{-side * c, s, 0}, n{side * s, c, 0};
    m.basis(up, n, {0, 0, 1}, {side * (half + over * c), y - over * s, 0});
    m.paint(color * 0.6f).box(length_ * 0.5f, -0.1f, 0, length_, 0.12f, zlen - 0.1f);
    for (int r = 0; r < rows; r++)
      for (int k = 0; k < cols; k++) {
        float z = -zlen * 0.5f + (k + 0.5f) * cl + (r % 2 ? cl * 0.25f : -cl * 0.25f);
        float h = float(r) / rows;
        if (h > line[k] ) {
          if (k % 2 == 0 || h < line[k] + 0.22f)
            m.paint(snow, 0.012f).box((r + 0.45f) * rl, 0.03f, z, rl * 1.12f, 0.17f + 0.05f * m.rng.unit(), cl * (h < line[k] + 0.22f ? 1.04f : 2.06f));
          continue;
        }
        Rgb t = m.rng.chance(0.14f) ? mix(color, hex(0xd98a5a), 0.4f) : color;
        ScopedFrame g(m);
        m.move((r + 0.5f) * rl, 0.02f, z);
        m.tiltZ(0.12f);
        m.turn(m.rng.range(-0.06f, 0.06f));
        m.paint(t, 0.1f).box(0, 0, 0, rl * 1.12f, 0.08f, cl * m.rng.range(0.84f, 0.98f));
      }
    // Snow roll and icicles at the eave.
    for (int k = 0; k < cols; k++) {
      float z = -zlen * 0.5f + (k + 0.5f) * cl;
      if (m.rng.chance(0.55f)) m.paint(snow, 0.01f).box(0.05f, 0.06f, z, 0.26f, 0.12f, cl * 1.1f);
    }
  }
  // Barge boards on both gables and a capped ridge.
  for (float z : {-1.0f, 1.0f})
    for (float side : {-1.0f, 1.0f}) {
      V3 a{side * (half + over * c), y - over * s, z * (zlen * 0.5f)}, b{0, y + rise + 0.02f, z * (zlen * 0.5f)};
      m.paint(beam, 0.05f).beam(a, b, 0.1f, 0.24f);
    }
  int ridge = std::max(3, int(zlen / 0.55f));
  for (int i = 0; i < ridge; i++) m.paint(i % 4 ? snow : color * 0.9f, 0.02f).box(0, y + rise - 0.02f, -zlen * 0.5f + (i + 0.5f) * zlen / ridge, 0.42f, 0.24f, zlen / ridge * 0.97f);
  for (float side : {-1.0f, 1.0f}) {
    float x = side * (half + over * c), yy = y - over * s;
    for (int i = 0; i < int(zlen / 0.5f); i++)
      if (m.rng.chance(0.5f)) {
        float z = m.rng.range(-zlen * 0.48f, zlen * 0.48f), l = m.rng.range(0.12f, 0.42f);
        m.paint(ice).cylinder(x, yy - l, z, 0.0f, 0.045f, l, 4, false);
      }
  }
}

// Fills the triangle under a gable, front and back.
void gableWalls(MeshBuilder& m, const std::string& style, float w, float d, float y, float rise, bool lit) {
  for (int s = 0; s < 2; s++) {
    ScopedFrame f(m);
    m.turn(s * kPi);
    m.move(0, y, d * 0.5f);
    Rgb core = style == "stone" ? stone : style == "plaster" ? plaster : style == "plank" ? hex(0xa23c36) : wood;
    m.paint(core).tri({-w * 0.5f, 0, 0}, {w * 0.5f, 0, 0}, {0, rise, 0});
    if (style == "stone") {
      for (int i = 0; i < 16; i++) {
        float yy = m.rng.range(0.05f, rise * 0.8f), hw = w * 0.5f * (1 - yy / rise) - 0.3f;
        if (hw > 0) m.paint(m.rng.chance(0.3f) ? stoneDark : stone, 0.1f).box(m.rng.range(-hw, hw), yy, 0, 0.5f, 0.24f, 0.12f);
      }
    } else {
      m.paint(beam, 0.05f).box(0, 0, 0.03f, w, 0.18f, 0.16f);
      m.box(0, 0, 0.03f, 0.15f, rise * 0.95f, 0.12f);
      for (float k : {-1.0f, 1.0f}) {
        m.beam({k * w * 0.24f, 0.1f, 0.04f}, {k * w * 0.24f, rise * 0.5f, 0.04f}, 0.11f);
        m.beam({k * 0.1f, rise * 0.24f, 0.05f}, {k * w * 0.24f, rise * 0.44f, 0.05f}, 0.09f);
      }
    }
    if (s == 0 && rise > 1.7f) window(m, 0, rise * 0.24f, 0.62f, 0.72f, lit, false, true);
  }
}

void chimney(MeshBuilder& m, float x, float z, float y, float h) {
  m.paint(stoneDark).box(x, y, z, 0.7f, h, 0.7f);
  for (int s = 0; s < 4; s++) {
    ScopedFrame f(m);
    m.move(x, y, z);
    m.turn(s * kPi / 2);
    m.move(0, 0, 0.36f);
    int rows = int(h / 0.3f);
    for (int r = 0; r < rows; r++)
      for (int k = 0; k < 2; k++) m.paint(hex(0x8d8a9c), 0.1f).box(k ? 0.19f : -0.19f, r * 0.3f + 0.02f, (r + k) % 2 * 0.02f, r % 2 ? 0.33f : 0.36f, 0.26f, 0.1f);
  }
  m.paint(hex(0x9b98aa)).box(x, y + h, z, 0.98f, 0.17f, 0.98f);
  m.paint(iron).box(x, y + h + 0.17f, z, 0.5f, 0.1f, 0.5f);
  m.paint(snow).box(x - 0.1f, y + h + 0.17f, z + 0.3f, 0.75f, 0.12f, 0.35f);
  m.box(x + 0.33f, y + h + 0.17f, z - 0.05f, 0.28f, 0.1f, 0.8f);
}

void dormer(MeshBuilder& m, float side, float w, float y, float rise, float z, Rgb color, bool lit) {
  ScopedFrame f(m);
  float half = w * 0.5f;
  m.move(side * half * 0.62f, y + rise * 0.24f, z);
  m.turn(side * kPi / 2);
  m.paint(plaster).box(0, 0, -0.5f, 1.15f, 1.1f, 1.6f);
  m.move(0, 0, 0.3f);
  m.paint(beam);
  for (float k : {-0.55f, 0.55f}) m.box(k, 0, 0.03f, 0.13f, 1.1f, 0.1f);
  window(m, 0, 0.24f, 0.55f, 0.66f, lit);
  m.paint(plaster).tri({-0.6f, 1.1f, 0.02f}, {0.6f, 1.1f, 0.02f}, {0, 1.62f, 0.02f});
  for (float k : {-1.0f, 1.0f}) {
    m.paint(color, 0.05f).beam({k * 0.78f, 1.0f, -0.75f}, {0, 1.72f, -0.75f}, 1.9f, 0.1f);
    m.paint(snow).beam({k * 0.62f, 1.22f, -0.78f}, {0, 1.82f, -0.78f}, 1.8f, 0.13f);
  }
}

void sign(MeshBuilder& m, float x, float y, float z, Rgb board, Rgb icon) {
  m.paint(iron).beam({x, y, z}, {x, y, z + 1.0f}, 0.07f);
  m.paint(board).box(x, y - 0.75f, z + 0.62f, 0.08f, 0.62f, 0.72f);
  m.paint(woodPale).box(x, y - 0.8f, z + 0.62f, 0.12f, 0.08f, 0.8f);
  m.paint(icon).box(x, y - 0.58f, z + 0.62f, 0.14f, 0.28f, 0.3f);
  m.paint(snow).box(x, y - 0.13f, z + 0.62f, 0.14f, 0.07f, 0.76f);
}

void shopAwning(MeshBuilder& m, float y, float w, Rgb cloth) {
  int n = int(w / 0.36f) | 1;
  for (int i = 0; i < n; i++) {
    float x = -w * 0.5f + (i + 0.5f) * w / n, sw = w / n;
    m.paint(i % 2 ? cream : cloth).beam({x, y + 0.45f, 0.05f}, {x, y, 1.0f}, sw, 0.07f);
    m.tri({x - sw * 0.5f, y, 1.01f}, {x + sw * 0.5f, y, 1.01f}, {x, y - 0.26f, 1.01f});
  }
  m.paint(snow).beam({-w * 0.1f, y + 0.53f, 0.05f}, {-w * 0.1f, y + 0.38f, 0.42f}, w * 0.75f, 0.1f);
}

void house(MeshBuilder& m, const Building& b) {
  Rgb roof = roofColor(b.roof);
  float w = b.w - 0.3f, d = b.d - 0.3f, y = 0;
  bool grand = b.floors > 1;
  m.paint(stoneDark).box(0, 0, 0, b.w - 0.08f, 0.45f, b.d - 0.08f);
  eachWall(m, b.w - 0.08f, b.d - 0.08f, [&](float fw, int) { stoneFace(m, fw, 0.5f, 0.25f, 0.95f); });
  for (int f = 0; f < b.floors; f++) {
    float jet = f * 0.42f, sw = w + jet, sd = d + jet;
    // Ground floors of plaster houses are often stone.
    std::string style = f == 0 && b.wall == "plaster" && b.seed % 2 ? "stone" : b.wall;
    {
      ScopedFrame fr(m);
      m.move(0, y, 0);
      storey(m, style, sw, sd, kFloor, jet > 0 ? 0.3f : 0);
      eachWall(m, sw, sd, [&](float fw, int s) {
        int n = std::max(1, int(fw / 2.6f));
        for (int i = 0; i < n; i++) {
          float x = -fw * 0.5f + (i + 0.5f) * fw / n;
          if (f == 0 && s == 0 && (std::fabs(x) < 1.3f || b.kind == "toyshop" || b.kind == "bakery")) continue;
          window(m, x, 0.85f, 0.82f, 0.98f, m.rng.chance(0.62f), f > 0 && b.wall != "timber" && fw / n > 1.9f);
        }
      });
    }
    y += kFloor;
  }
  float top = w + (b.floors - 1) * 0.42f, dep = d + (b.floors - 1) * 0.42f;
  float rise = top * (b.wall == "stone" ? 0.62f : 0.56f), over = 0.55f;
  gableWalls(m, b.wall, top, dep, y, rise, true);
  gableRoof(m, top, dep, y, rise, over, roof, grand ? 0.52f : 0.45f);
  bulbsAlong(m, {-top * 0.5f - over * 0.8f, y - over * 0.62f, dep * 0.5f + over}, {0, y + rise - 0.12f, dep * 0.5f + over + 0.08f}, 0);
  bulbsAlong(m, {0, y + rise - 0.12f, dep * 0.5f + over + 0.08f}, {top * 0.5f + over * 0.8f, y - over * 0.62f, dep * 0.5f + over}, 3);
  for (float side : {-1.0f, 1.0f})
    bulbsAlong(m, {side * (top * 0.5f + over * 0.9f), y - over * 0.65f, -dep * 0.5f}, {side * (top * 0.5f + over * 0.9f), y - over * 0.65f, dep * 0.5f}, 1);
  chimney(m, top * 0.24f, -dep * 0.24f, y + rise * 0.3f, rise * 0.95f);
  if (dep > 7.4f && top > 6.2f) {
    dormer(m, 1, top, y, rise, dep * 0.22f, roof, true);
    dormer(m, -1, top, y, rise, dep * 0.1f, roof, false);
  }

  ScopedFrame front(m);
  m.move(0, 0, b.d * 0.5f - 0.1f);
  if (b.kind == "toyshop") {
    door(m, 0, red);
    for (float x : {-2.6f, 2.6f}) {
      m.paint(beam).box(x, 0.5f, 0.05f, 2.3f, 1.55f, 0.3f);
      m.paint(pal::window).glow(0.95f).box(x, 0.68f, 0.17f, 2.0f, 1.2f, 0.12f);
      for (int i = 0; i < 4; i++) m.paint(bulbColor(i + int(x)), 0.05f).box(x - 0.75f + i * 0.5f, 0.68f, 0.26f, 0.28f, 0.28f + 0.13f * (i % 3), 0.08f);
      m.paint(cream).box(x, 0.66f, 0.28f, 0.07f, 1.24f, 0.05f);
      ScopedFrame aw(m);
      m.move(x, 2.0f, 0.1f);
      shopAwning(m, 0, 2.5f, green);
    }
    sign(m, 1.25f, 3.2f, 0.25f, red, gold);
  } else if (b.kind == "bakery") {
    door(m, -1.6f, woodPale);
    m.paint(beam).box(1.2f, 0.5f, 0.05f, 2.7f, 1.5f, 0.3f);
    m.paint(pal::window).glow(0.95f).box(1.2f, 0.68f, 0.17f, 2.4f, 1.15f, 0.12f);
    for (int i = 0; i < 5; i++) m.paint(hex(0xb06a38), 0.12f).box(0.3f + i * 0.45f, 0.72f + 0.42f * (i % 2), 0.26f, 0.34f, 0.2f, 0.09f);
    m.paint(cream).box(1.2f, 0.66f, 0.28f, 0.07f, 1.2f, 0.05f);
    ScopedFrame aw(m);
    m.move(1.2f, 2.0f, 0.1f);
    shopAwning(m, 0, 3.0f, red);
    sign(m, -2.8f, 3.1f, 0.25f, cream, hex(0xb06a38));
  } else {
    door(m, 0, b.seed % 3 == 0 ? red : b.seed % 3 == 1 ? green : hex(0x4d63a8));
  }
}

void tavern(MeshBuilder& m, const Building& b) {
  house(m, b);
  // Balcony on stilts, as wide as the front.
  const float z0 = b.d * 0.5f + 0.1f, z1 = b.d * 0.5f + 2.5f, y = kFloor + 0.05f, w = b.w;
  for (int i = 0; i < 9; i++) m.paint(wood, 0.1f).box(0, y, z0 + 0.13f + i * 0.268f, w, 0.1f, 0.25f);
  for (float x : {-w * 0.5f + 0.3f, 0.0f, w * 0.5f - 0.3f}) {
    m.paint(beam, 0.05f).box(x, 0, z1 - 0.2f, 0.24f, y, 0.24f);
    m.beam({x, y - 0.7f, z1 - 0.2f}, {x, y - 0.05f, z1 - 0.9f}, 0.12f);
    m.paint(stone).box(x, 0, z1 - 0.2f, 0.42f, 0.2f, 0.42f);
  }
  m.paint(beam).beam({-w * 0.5f, y - 0.06f, z1 - 0.2f}, {w * 0.5f, y - 0.06f, z1 - 0.2f}, 0.2f);
  auto rail = [&](V3 a, V3 c) {
    int n = int(length(c - a) / 0.34f);
    for (int i = 0; i <= n; i++) {
      V3 p = lerp(a, c, float(i) / n);
      m.paint(woodPale, 0.08f).box(p.x, y + 0.1f, p.z, i % 4 ? 0.07f : 0.13f, 0.86f, i % 4 ? 0.07f : 0.13f);
    }
    m.paint(beam).beam(a + V3{0, y + 0.98f, 0}, c + V3{0, y + 0.98f, 0}, 0.13f, 0.1f);
    m.paint(snow).beam(lerp(a, c, 0.06f) + V3{0, y + 1.06f, 0}, lerp(a, c, 0.94f) + V3{0, y + 1.06f, 0}, 0.16f, 0.08f);
    bulbsAlong(m, a + V3{0, y + 0.95f, 0.1f}, c + V3{0, y + 0.95f, 0.1f}, 2);
  };
  rail({-w * 0.5f + 0.1f, 0, z1}, {w * 0.5f - 0.1f, 0, z1});
  rail({-w * 0.5f + 0.1f, 0, z0}, {-w * 0.5f + 0.1f, 0, z1});
  rail({w * 0.5f - 0.1f, 0, z0}, {w * 0.5f - 0.1f, 0, z1});
  for (float x : {-3.0f, 2.6f}) {  // planters and a table
    m.paint(woodDark).box(x, y + 0.1f, z1 - 0.4f, 1.3f, 0.32f, 0.4f);
    for (int i = 0; i < 7; i++) m.paint(i % 3 ? firLight : red, 0.1f).foliage().box(x - 0.5f + i * 0.17f, y + 0.36f, z1 - 0.4f, 0.2f, 0.18f + 0.1f * (i % 2), 0.32f);
    m.paint(snow).box(x, y + 0.56f, z1 - 0.44f, 0.7f, 0.07f, 0.24f);
  }
  sign(m, 1.5f, kFloor - 0.1f, b.d * 0.5f + 0.1f, hex(0x4d63a8), gold);
}

void chapel(MeshBuilder& m, const Building& b) {
  Rgb roof = roofColor(b.roof);
  const float w = b.w - 0.3f, d = b.d - 0.3f, h = 3.6f, rise = 4.0f;
  storey(m, "stone", w, d, h, 0);
  gableWalls(m, "stone", w, d, h, rise, false);
  gableRoof(m, w, d, h, rise, 0.45f, roof, 0.5f);
  eachWall(m, w, d, [&](float fw, int s) {
    if (s % 2 == 0) return;
    for (int i = 0; i < 4; i++) {
      float x = -fw * 0.5f + (i + 0.5f) * fw / 4;
      window(m, x, 1.15f, 0.72f, 1.5f, true, false, true);
      static const Rgb glass[] = {hex(0xe0634f), hex(0x6fb0e8), hex(0x79c77a), hex(0xe7b0e0)};
      for (int k = 0; k < 4; k++) m.paint(glass[(k + i) % 4]).glow(0.95f).box(k % 2 ? 0.18f + x : x - 0.18f, 1.2f + (k / 2) * 0.76f, 0.065f, 0.24f, 0.6f, 0.02f);
      if (i < 3) {
        float bx = -fw * 0.5f + (i + 1) * fw / 4;  // buttresses
        m.paint(stone, 0.05f).box(bx, 0, 0.18f, 0.45f, 2.4f, 0.5f);
        m.paint(snow).box(bx, 2.4f, 0.18f, 0.5f, 0.1f, 0.54f);
      }
    }
  });
  // Bell tower over the door.
  ScopedFrame t(m);
  m.move(0, 0, b.d * 0.5f + 1.2f);
  const float tw = 3.6f, td = 3.2f, th = 7.4f;
  storey(m, "stone", tw, td, th, 0);
  m.paint(stone).box(0, th, 0, tw + 0.5f, 0.28f, td + 0.5f);
  for (float x : {-1.0f, 1.0f})
    for (float z : {-1.0f, 1.0f}) m.paint(stone, 0.05f).box(x * (tw * 0.5f - 0.25f), th + 0.28f, z * (td * 0.5f - 0.25f), 0.5f, 1.8f, 0.5f);
  m.paint(gold).cylinder(0, th + 0.62f, 0, 0.62f, 0.34f, 0.72f, 12);
  m.dome(0, th + 1.34f, 0, 0.34f, 0.25f, 10);
  m.sphere(0, th + 0.6f, 0, 0.15f, 7);
  m.paint(woodDark).beam({-1.4f, th + 1.75f, 0}, {1.4f, th + 1.75f, 0}, 0.14f);
  float y = th + 2.08f;
  m.paint(stone).box(0, y, 0, tw + 0.4f, 0.22f, td + 0.4f);
  // Four-sided spire: shingled skirts with snow on the upper courses.
  for (int i = 0; i < 9; i++) {
    float k = i / 9.0f, s = (1 - k) * 1.02f;
    float yy = y + 0.22f + i * 0.48f;
    bool white = i > 3 || i == 2;
    ScopedFrame f(m);
    m.move(0, yy, 0);
    m.scale(1, 1, td / tw);
    m.turn(kPi / 4);
    m.paint(white ? snow : roof, white ? 0.01f : 0.06f).cylinder(0, 0, 0, tw * 0.76f * s, tw * 0.76f * (s - 0.1f), 0.5f, 4);
  }
  m.paint(gold).glow(0.4f).box(0, y + 4.4f, 0, 0.1f, 1.0f, 0.1f);
  m.box(0, y + 4.95f, 0, 0.52f, 0.1f, 0.1f);
  m.move(0, 0, td * 0.5f);
  door(m, 0, hex(0x6d3b2a), true);
  window(m, 0, 3.5f, 0.95f, 1.35f, true, false, true);
  bulbsAlong(m, {-tw * 0.5f, th + 0.1f, 0.3f}, {tw * 0.5f, th + 0.1f, 0.3f}, 0);
  m.paint(gold).box(0, 5.75f, 0.1f, 1.1f, 1.1f, 0.1f);
  m.paint(cream).glow(0.5f).box(0, 5.85f, 0.14f, 0.9f, 0.9f, 0.06f);
  m.paint(hex(0x25222f)).beam({0, 6.3f, 0.2f}, {0, 6.65f, 0.2f}, 0.07f);
  m.beam({0, 6.3f, 0.2f}, {0.24f, 6.2f, 0.2f}, 0.07f);
}

void barn(MeshBuilder& m, const Building& b) {
  const float w = b.w - 0.2f, d = b.d - 0.2f, h = 3.3f, rise = 3.4f;
  storey(m, "plank", w, d, h, 0);
  gableWalls(m, "plank", w, d, h, rise, true);
  gableRoof(m, w, d, h, rise, 0.55f, hex(0x7a6a72), 0.4f);
  m.move(0, 0, d * 0.5f);
  for (float x : {-0.85f, 0.85f}) {
    m.paint(hex(0x8a302c)).box(x, 0, 0.1f, 1.62f, 2.6f, 0.1f);
    m.paint(cream);
    for (float k : {-0.74f, 0.74f}) m.box(x + k, 0, 0.16f, 0.13f, 2.6f, 0.06f);
    m.box(x, 0, 0.16f, 1.6f, 0.13f, 0.06f);
    m.box(x, 2.47f, 0.16f, 1.6f, 0.13f, 0.06f);
    m.beam({x - 0.7f, 0.1f, 0.18f}, {x + 0.7f, 2.5f, 0.18f}, 0.05f, 0.12f);
    m.beam({x + 0.7f, 0.1f, 0.18f}, {x - 0.7f, 2.5f, 0.18f}, 0.05f, 0.12f);
  }
  wreath(m, 0, 2.9f, 0.2f, 0.4f);
  m.paint(snow).box(-3.4f, 0, 0.35f, 1.6f, 0.3f, 0.9f);
}

void smithy(MeshBuilder& m, const Building& b) {
  Building h = b;
  house(m, h);
  chimney(m, -b.w * 0.32f, -b.d * 0.3f, 1.8f, 5.2f);
  // Open forge beside the door.
  m.move(b.w * 0.5f - 1.5f, 0, b.d * 0.5f + 0.35f);
  m.paint(stone, 0.05f).box(0, 0, 0, 1.5f, 0.8f, 0.7f);
  m.paint(hex(0xff8a3a)).glow(1).box(0, 0.8f, 0, 1.1f, 0.1f, 0.44f);
  m.paint(hex(0xffd15c)).glow(1).box(0.1f, 0.88f, 0, 0.5f, 0.12f, 0.24f);
}

void windmill(MeshBuilder& m, const Building& b) {
  const int n = 8;
  const float h = 7.2f, r0 = 2.8f, r1 = 1.75f;
  m.paint(stoneDark).cylinder(0, 0, 0, r0, r1, h, n);
  for (int row = 0; row < 20; row++) {
    float t = row / 20.0f, r = lerp(r0, r1, t) * 0.985f;
    int c = int(r * 2 * kPi / 0.72f);
    for (int i = 0; i < c; i++) {
      ScopedFrame f(m);
      m.turn(2 * kPi * (i + (row % 2) * 0.5f) / c);
      if (m.rng.chance(0.93f)) m.paint(row < 7 ? stone : plaster * 0.94f, 0.07f).box(0, row * h / 20, r, 0.68f, h / 20 - 0.03f, 0.14f);
    }
  }
  for (float yy : {2.5f, 5.0f}) m.paint(beam).cylinder(0, yy, 0, lerp(r0, r1, yy / h) + 0.14f, lerp(r0, r1, yy / h) + 0.11f, 0.17f, 14);
  for (int i = 0; i < 6; i++) {
    float k = i / 6.0f, r = 2.15f * (1 - k);
    m.paint(i > 2 || i == 1 ? snow : roofColor(b.roof), 0.02f).cylinder(0, h + i * 0.4f, 0, r, r - 0.42f, 0.43f, 12);
  }
  ScopedFrame front(m);
  m.move(0, 0, r0 * 0.96f);
  door(m, 0, green);
  m.move(0, 2.9f, -0.42f);
  window(m, 0, 0, 0.7f, 0.9f, true);
}

}  // namespace

void buildBuilding(MeshBuilder& m, const Building& b) {
  m.rng = Rng(b.seed);
  if (b.kind == "tavern") tavern(m, b);
  else if (b.kind == "chapel") chapel(m, b);
  else if (b.kind == "barn") barn(m, b);
  else if (b.kind == "smithy") smithy(m, b);
  else if (b.kind == "windmill") windmill(m, b);
  else house(m, b);
}

}  // namespace mf

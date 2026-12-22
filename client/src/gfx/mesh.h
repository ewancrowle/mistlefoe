#pragma once
#include <vector>

#include "core/math.h"

namespace mf {

struct Vertex {
  float x, y, z;
  uint8_t normal[4];
  uint8_t color[4];
  uint8_t mat[4];  // glow, sway, tint mask, foliage
};

// Builds models out of a few primitives under a transform stack. All village
// art comes from here; there are no model files.
class MeshBuilder {
 public:
  std::vector<Vertex> verts;
  std::vector<uint32_t> indices;
  Rng rng{1};

  explicit MeshBuilder(uint32_t seed = 1) : rng(seed) { stack_.push_back({}); }

  // Paint used by the next primitives. `vary` shifts brightness per primitive.
  MeshBuilder& paint(Rgb c, float vary = 0.0f) {
    color_ = c, vary_ = vary, glow_ = 0, sway_ = 0, tint_ = 0, foliage_ = 0;
    return *this;
  }
  MeshBuilder& glow(float g) { return glow_ = g, *this; }
  MeshBuilder& sway(float s) { return sway_ = s, *this; }
  MeshBuilder& tint(float t) { return tint_ = t, *this; }
  MeshBuilder& foliage(float f = 1) { return foliage_ = f, *this; }

  void push() { stack_.push_back(stack_.back()); }
  void pop() { stack_.pop_back(); }
  void move(float x, float y, float z);
  void turn(float yaw);  // y axis, same sense as rotateY()
  void tiltX(float a);
  void tiltZ(float a);
  void scale(float x, float y, float z);
  void basis(V3 x, V3 y, V3 z, V3 o);

  void quad(V3 a, V3 b, V3 c, V3 d);
  void tri(V3 a, V3 b, V3 c);
  // Centre x/z, bottom y: most things stand on something.
  void box(float x, float y, float z, float sx, float sy, float sz);
  void beam(V3 a, V3 b, float w, float h = 0);  // square bar between two points
  void cylinder(float x, float y, float z, float r0, float r1, float h, int n = 10, bool caps = true);
  void sphere(float x, float y, float z, float r, int n = 10, float squash = 1);
  void dome(float x, float y, float z, float r, float h, int n = 10);

  // Radius of the bounding circle and height, for culling.
  void bounds(V3& center, float& radius) const;

 private:
  struct Frame {
    V3 x{1, 0, 0}, y{0, 1, 0}, z{0, 0, 1}, o{};
  };
  V3 point(V3 p) const;
  V3 normal(V3 n) const;
  uint32_t vert(V3 p, V3 n);
  void lathe(float x, float y, float z, float r, float h, int n, int rows, float from);
  void begin() { shade_ = 1 + (vary_ > 0 ? rng.range(-vary_, vary_) : 0); }

  std::vector<Frame> stack_;
  Rgb color_;
  float vary_ = 0, glow_ = 0, sway_ = 0, tint_ = 0, foliage_ = 0, shade_ = 1;
};

struct ScopedFrame {
  MeshBuilder& m;
  explicit ScopedFrame(MeshBuilder& b) : m(b) { m.push(); }
  ~ScopedFrame() { m.pop(); }
};

}  // namespace mf

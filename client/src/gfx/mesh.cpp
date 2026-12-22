#include "gfx/mesh.h"

namespace mf {

void MeshBuilder::move(float x, float y, float z) { stack_.back().o = point({x, y, z}); }

void MeshBuilder::turn(float yaw) {
  auto& f = stack_.back();
  float s = std::sin(yaw), c = std::cos(yaw);
  V3 x = f.x * c + f.z * -s, z = f.x * s + f.z * c;
  f.x = x, f.z = z;
}

void MeshBuilder::tiltX(float a) {
  auto& f = stack_.back();
  float s = std::sin(a), c = std::cos(a);
  V3 y = f.y * c + f.z * s, z = f.y * -s + f.z * c;
  f.y = y, f.z = z;
}

void MeshBuilder::tiltZ(float a) {
  auto& f = stack_.back();
  float s = std::sin(a), c = std::cos(a);
  V3 x = f.x * c + f.y * s, y = f.x * -s + f.y * c;
  f.x = x, f.y = y;
}

void MeshBuilder::scale(float x, float y, float z) {
  auto& f = stack_.back();
  f.x = f.x * x, f.y = f.y * y, f.z = f.z * z;
}

void MeshBuilder::basis(V3 x, V3 y, V3 z, V3 o) {
  auto f = stack_.back();
  auto dir = [&](V3 v) { return f.x * v.x + f.y * v.y + f.z * v.z; };
  stack_.back() = {dir(x), dir(y), dir(z), point(o)};
}

V3 MeshBuilder::point(V3 p) const {
  auto& f = stack_.back();
  return f.o + f.x * p.x + f.y * p.y + f.z * p.z;
}

V3 MeshBuilder::normal(V3 n) const {
  auto& f = stack_.back();
  V3 cx = cross(f.y, f.z), cy = cross(f.z, f.x), cz = cross(f.x, f.y);
  float s = dot(f.x, cx) < 0 ? -1.0f : 1.0f;  // mirrored frames
  return normalize((cx * n.x + cy * n.y + cz * n.z) * s);
}

static uint8_t u8(float v) { return uint8_t(clamp(v, 0, 1) * 255.0f + 0.5f); }

uint32_t MeshBuilder::vert(V3 p, V3 n) {
  V3 w = point(p), m = normal(n);
  Rgb c = color_ * shade_;
  verts.push_back({w.x, w.y, w.z,
                   {u8(m.x * 0.5f + 0.5f), u8(m.y * 0.5f + 0.5f), u8(m.z * 0.5f + 0.5f), 0},
                   {u8(c.r), u8(c.g), u8(c.b), 255},
                   {u8(glow_), u8(sway_), u8(tint_), u8(foliage_)}});
  return uint32_t(verts.size() - 1);
}

void MeshBuilder::quad(V3 a, V3 b, V3 c, V3 d) {
  begin();
  V3 n = normalize(cross(b - a, c - a));
  uint32_t i = vert(a, n);
  vert(b, n), vert(c, n), vert(d, n);
  for (uint32_t k : {0, 1, 2, 0, 2, 3}) indices.push_back(i + k);
}

void MeshBuilder::tri(V3 a, V3 b, V3 c) {
  begin();
  V3 n = normalize(cross(b - a, c - a));
  uint32_t i = vert(a, n);
  vert(b, n), vert(c, n);
  for (uint32_t k : {0, 1, 2}) indices.push_back(i + k);
}

void MeshBuilder::box(float x, float y, float z, float sx, float sy, float sz) {
  begin();
  float X = sx * 0.5f, Z = sz * 0.5f;
  static const V3 N[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  for (auto& n : N) {
    V3 u = std::fabs(n.y) > 0.5f ? V3{1, 0, 0} : V3{0, 1, 0};
    V3 v = cross(n, u);
    uint32_t i = uint32_t(verts.size());
    for (V2 s : {V2{-1, -1}, V2{1, -1}, V2{1, 1}, V2{-1, 1}}) {
      V3 p = n + u * s.x + v * s.y;
      vert({x + p.x * X, y + (p.y * 0.5f + 0.5f) * sy, z + p.z * Z}, n);
    }
    for (uint32_t k : {0, 1, 2, 0, 2, 3}) indices.push_back(i + k);
  }
}

void MeshBuilder::beam(V3 a, V3 b, float w, float h) {
  if (h <= 0) h = w;
  V3 d = b - a;
  float len = length(d);
  V3 z = normalize(d);
  V3 x = std::fabs(z.y) > 0.99f ? V3{1, 0, 0} : normalize(cross({0, 1, 0}, z));
  V3 y = cross(z, x);
  ScopedFrame s(*this);
  basis(x, y, z, a);
  box(0, -h * 0.5f, len * 0.5f, w, h, len);
}

void MeshBuilder::cylinder(float x, float y, float z, float r0, float r1, float h, int n, bool caps) {
  begin();
  float slope = (r0 - r1) / std::max(h, 0.001f);
  for (int i = 0; i < n; i++) {
    float a0 = 2 * kPi * i / n, a1 = 2 * kPi * (i + 1) / n;
    V3 d0{std::cos(a0), 0, std::sin(a0)}, d1{std::cos(a1), 0, std::sin(a1)};
    V3 n0 = normalize({d0.x, slope, d0.z}), n1 = normalize({d1.x, slope, d1.z});
    uint32_t k = vert({x + d0.x * r0, y, z + d0.z * r0}, n0);
    vert({x + d1.x * r0, y, z + d1.z * r0}, n1);
    vert({x + d1.x * r1, y + h, z + d1.z * r1}, n1);
    vert({x + d0.x * r1, y + h, z + d0.z * r1}, n0);
    for (uint32_t q : {0, 1, 2, 0, 2, 3}) indices.push_back(k + q);
    if (!caps) continue;
    if (r1 > 0.001f) {
      k = vert({x, y + h, z}, {0, 1, 0});
      vert({x + d0.x * r1, y + h, z + d0.z * r1}, {0, 1, 0});
      vert({x + d1.x * r1, y + h, z + d1.z * r1}, {0, 1, 0});
      for (uint32_t q : {0, 1, 2}) indices.push_back(k + q);
    }
    if (r0 > 0.001f) {
      k = vert({x, y, z}, {0, -1, 0});
      vert({x + d0.x * r0, y, z + d0.z * r0}, {0, -1, 0});
      vert({x + d1.x * r0, y, z + d1.z * r0}, {0, -1, 0});
      for (uint32_t q : {0, 1, 2}) indices.push_back(k + q);
    }
  }
}

void MeshBuilder::lathe(float x, float y, float z, float r, float h, int n, int rows, float from) {
  begin();
  uint32_t base = uint32_t(verts.size());
  for (int j = 0; j <= rows; j++) {
    float t = lerp(from, kPi * 0.5f, float(j) / rows);
    for (int i = 0; i <= n; i++) {
      float a = 2 * kPi * i / n;
      V3 d{std::cos(t) * std::cos(a), std::sin(t), std::cos(t) * std::sin(a)};
      vert({x + d.x * r, y + d.y * h, z + d.z * r}, normalize({d.x / r, d.y / h, d.z / r}));
    }
  }
  for (int j = 0; j < rows; j++)
    for (int i = 0; i < n; i++) {
      uint32_t k = base + j * (n + 1) + i;
      for (uint32_t q : {k, k + 1, k + n + 2, k, k + n + 2, k + n + 1}) indices.push_back(q);
    }
}

void MeshBuilder::sphere(float x, float y, float z, float r, int n, float squash) {
  lathe(x, y, z, r, r * squash, n, std::max(4, n * 2 / 3), -kPi * 0.5f);
}

void MeshBuilder::dome(float x, float y, float z, float r, float h, int n) { lathe(x, y, z, r, h, n, std::max(3, n / 3), 0); }

void MeshBuilder::bounds(V3& center, float& radius) const {
  if (verts.empty()) return;
  V3 lo{1e9f, 1e9f, 1e9f}, hi{-1e9f, -1e9f, -1e9f};
  for (auto& v : verts) {
    lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
    hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
  }
  center = (lo + hi) * 0.5f;
  radius = length(hi - lo) * 0.5f;
}

}  // namespace mf

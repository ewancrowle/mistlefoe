#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mf {

constexpr float kPi = 3.14159265358979f;
constexpr float kDeg = kPi / 180.0f;

struct V2 {
  float x = 0, y = 0;
};

struct V3 {
  float x = 0, y = 0, z = 0;
  V3 operator+(V3 b) const { return {x + b.x, y + b.y, z + b.z}; }
  V3 operator-(V3 b) const { return {x - b.x, y - b.y, z - b.z}; }
  V3 operator*(float s) const { return {x * s, y * s, z * s}; }
  V3& operator+=(V3 b) { return *this = *this + b; }
};

inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline float length(V3 a) { return std::sqrt(dot(a, a)); }
inline V3 normalize(V3 a) {
  float l = length(a);
  return l > 1e-8f ? a * (1.0f / l) : V3{0, 1, 0};
}
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline V3 lerp(V3 a, V3 b, float t) { return a + (b - a) * t; }
inline float clamp(float v, float lo, float hi) { return std::min(std::max(v, lo), hi); }
inline float smooth(float a, float b, float v) {
  float t = clamp((v - a) / (b - a), 0, 1);
  return t * t * (3 - 2 * t);
}
// Frame-rate independent easing towards a target.
inline float approach(float v, float target, float rate, float dt) { return lerp(target, v, std::exp(-rate * dt)); }
inline float wrapAngle(float a) {
  while (a > kPi) a -= 2 * kPi;
  while (a < -kPi) a += 2 * kPi;
  return a;
}
// Rotation about y as used by village.json: at 90 degrees local +z points to world +x.
inline V3 rotateY(V3 p, float yaw) {
  float s = std::sin(yaw), c = std::cos(yaw);
  return {p.x * c + p.z * s, p.y, -p.x * s + p.z * c};
}

// Small deterministic generator, so every client builds the same village.
struct Rng {
  uint32_t s;
  explicit Rng(uint32_t seed = 1) : s(seed * 2654435761u + 1) {}
  uint32_t next() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return s;
  }
  float unit() { return float(next() & 0xffffff) / float(0x1000000); }
  float range(float a, float b) { return a + (b - a) * unit(); }
  int below(int n) { return int(next() >> 4) % n; }
  bool chance(float p) { return unit() < p; }
};

struct Rgb {
  float r = 1, g = 1, b = 1;
  Rgb operator*(float s) const { return {r * s, g * s, b * s}; }
};
constexpr Rgb hex(uint32_t c) { return {float((c >> 16) & 255) / 255.0f, float((c >> 8) & 255) / 255.0f, float(c & 255) / 255.0f}; }
inline Rgb mix(Rgb a, Rgb b, float t) { return {lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t)}; }

}  // namespace mf

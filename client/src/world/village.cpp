#include "world/village.h"

#include <nlohmann/json.hpp>

#include "core/data.h"

namespace mf {

Village Village::load() {
  Blob b = embedded("village.json");
  auto j = nlohmann::json::parse(b.data, b.data + b.size);
  Village v;
  v.half = j["half"];
  v.pondX = j["pond"][0], v.pondZ = j["pond"][1], v.pondRx = j["pond"][2], v.pondRz = j["pond"][3];
  v.wellX = j["well"][0], v.wellZ = j["well"][1];
  for (auto& e : j["buildings"])
    v.buildings.push_back({e["kind"], e["wall"], e["roof"], e["x"], e["z"], float(e["rot"]) * kDeg, e["w"], e["d"], e["floors"], e["seed"]});
  for (auto& e : j["paths"]) {
    Path p{e["w"], int(e["stone"]) != 0, {}};
    for (auto& q : e["pts"]) p.points.push_back({q[0], q[1]});
    v.paths.push_back(p);
  }
  for (auto& e : j["props"]) v.props.push_back({e[0], e[1], e[2], float(e[3]) * kDeg});
  for (auto& e : j["trees"]) v.trees.push_back({e[0], e[1], e[2], e[3], float(e[4]) * kDeg});
  for (auto& e : j["garlands"]) v.garlands.push_back({{e[0], e[1], e[2]}, {e[3], e[4], e[5]}, e[6]});
  for (auto& e : j["stalls"]) v.stalls.push_back({e[0], e[1], float(e[2]) * kDeg, e[3]});
  for (auto& e : j["fences"]) v.fences.push_back({{e[0], e[1]}, {e[2], e[3]}});
  for (auto& e : j["boxes"]) {
    float a = float(e[2]) * kDeg;
    v.boxes.push_back({e[0], e[1], std::cos(a), std::sin(a), e[3], e[4], e[5]});
  }
  for (auto& e : j["circles"]) v.circles.push_back({e[0], e[1], e[2], e[3], -1});
  auto& kinds = gameData().props;
  for (size_t i = 0; i < v.props.size(); i++) {
    auto& p = v.props[i];
    v.circles.push_back({p.x, p.z, kinds[p.kind].r, kinds[p.kind].h, int(i)});
  }
  return v;
}

static float boxDist2(const Box& b, float x, float z) {
  float dx = x - b.x, dz = z - b.z;
  float ox = std::max(std::fabs(dx * b.c - dz * b.s) - b.hw, 0.0f);
  float oz = std::max(std::fabs(dx * b.s + dz * b.c) - b.hd, 0.0f);
  return ox * ox + oz * oz;
}

float Village::support(float x, float z, float r, float maxTop) const {
  float s = 0;
  for (auto& b : boxes)
    if (b.top <= maxTop && b.top > s && boxDist2(b, x, z) < r * r) s = b.top;
  for (auto& c : circles) {
    float dx = x - c.x, dz = z - c.z;
    if (c.top <= maxTop && c.top > s && dx * dx + dz * dz < (r + c.r) * (r + c.r)) s = c.top;
  }
  return s;
}

bool Village::blocked(float x, float y, float z, float r) const {
  if (std::fabs(x) > half || std::fabs(z) > half) return true;
  for (auto& b : boxes)
    if (y < b.top - 0.06f && boxDist2(b, x, z) < r * r) return true;
  for (auto& c : circles) {
    float dx = x - c.x, dz = z - c.z;
    if (y < c.top - 0.06f && dx * dx + dz * dz < (r + c.r) * (r + c.r)) return true;
  }
  return false;
}

V3 Village::slide(V3 p, float dx, float dz, float r) const {
  // Short steps, pushing out of everything overlapped after each one.
  int steps = std::max(1, int(std::ceil(std::sqrt(dx * dx + dz * dz) / 0.12f)));
  for (int i = 0; i < steps; i++) {
    V3 prev = p;
    p.x += dx / steps;
    p.z += dz / steps;
    for (int pass = 0; pass < 3; pass++) {
      for (auto& b : boxes) {
        if (p.y >= b.top - 0.06f) continue;
        float ox = p.x - b.x, oz = p.z - b.z;
        float lx = ox * b.c - oz * b.s, lz = ox * b.s + oz * b.c;
        float qx = clamp(lx, -b.hw, b.hw), qz = clamp(lz, -b.hd, b.hd);
        float ex = lx - qx, ez = lz - qz, d2 = ex * ex + ez * ez;
        if (d2 >= r * r) continue;
        if (d2 > 1e-8f) {
          float d = std::sqrt(d2), k = (r + 0.001f) / d;
          lx = qx + ex * k, lz = qz + ez * k;
        } else {  // centre got inside: leave by the closest face
          float px = b.hw - std::fabs(lx), pz = b.hd - std::fabs(lz);
          if (px < pz) lx = (lx < 0 ? -1.0f : 1.0f) * (b.hw + r + 0.001f);
          else lz = (lz < 0 ? -1.0f : 1.0f) * (b.hd + r + 0.001f);
        }
        p.x = b.x + lx * b.c + lz * b.s;
        p.z = b.z - lx * b.s + lz * b.c;
      }
      for (auto& c : circles) {
        if (p.y >= c.top - 0.06f) continue;
        float ex = p.x - c.x, ez = p.z - c.z, d2 = ex * ex + ez * ez, m = r + c.r;
        if (d2 >= m * m) continue;
        float d = std::sqrt(std::max(d2, 1e-8f)), k = (m + 0.001f) / d;
        p.x = c.x + ex * k, p.z = c.z + ez * k;
      }
    }
    p.x = clamp(p.x, -half, half);
    p.z = clamp(p.z, -half, half);
    if (blocked(p.x, p.y, p.z, r * 0.9f)) p = prev;  // wedged between two things
  }
  return p;
}

static bool slabAxis(float o, float d, float lo, float hi, float& t0, float& t1) {
  if (std::fabs(d) < 1e-7f) return o >= lo && o <= hi;
  float a = (lo - o) / d, b = (hi - o) / d;
  if (a > b) std::swap(a, b);
  t0 = std::max(t0, a);
  t1 = std::min(t1, b);
  return t0 <= t1;
}

bool rayCylinder(V3 o, V3 d, V3 base, float r, float h, float& t) {
  float fx = o.x - base.x, fz = o.z - base.z;
  float a = d.x * d.x + d.z * d.z, b = fx * d.x + fz * d.z, c = fx * fx + fz * fz - r * r;
  float t0 = 0, t1 = 1e9f;
  if (a < 1e-9f) {
    if (c > 0) return false;
  } else {
    float disc = b * b - a * c;
    if (disc < 0) return false;
    disc = std::sqrt(disc);
    t0 = std::max(t0, (-b - disc) / a);
    t1 = (-b + disc) / a;
  }
  if (!slabAxis(o.y, d.y, base.y, base.y + h, t0, t1) || t0 > t1) return false;
  t = t0;
  return true;
}

RayHit Village::raycast(V3 o, V3 d, float range) const {
  RayHit hit;
  hit.t = range;
  if (d.y < -1e-6f && -o.y / d.y < range) hit = {-o.y / d.y, -1, true};
  for (auto& b : boxes) {
    float ox = o.x - b.x, oz = o.z - b.z;
    V3 lo{ox * b.c - oz * b.s, o.y, ox * b.s + oz * b.c};
    V3 ld{d.x * b.c - d.z * b.s, d.y, d.x * b.s + d.z * b.c};
    float t0 = 0, t1 = hit.t;
    if (slabAxis(lo.x, ld.x, -b.hw, b.hw, t0, t1) && slabAxis(lo.y, ld.y, 0, b.top, t0, t1) &&
        slabAxis(lo.z, ld.z, -b.hd, b.hd, t0, t1) && t0 <= t1)
      hit = {t0, -1, true};
  }
  for (auto& c : circles) {
    float t;
    if (rayCylinder(o, d, {c.x, 0, c.z}, c.r, c.top, t) && t < hit.t) hit = {t, c.prop, true};
  }
  return hit;
}

bool Village::onIce(float x, float z) const {
  float a = (x - pondX) / pondRx, b = (z - pondZ) / pondRz;
  return a * a + b * b < 1;
}

}  // namespace mf

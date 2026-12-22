#pragma once
#include <string>
#include <vector>

#include "core/math.h"

namespace mf {

struct Building {
  std::string kind, wall, roof;
  float x, z, yaw, w, d;
  int floors;
  uint32_t seed;
};
struct Path {
  float width;
  bool stone;
  std::vector<V2> points;
};
struct PlacedProp {
  int kind;
  float x, z, yaw;
};
struct Tree {
  float x, z, scale;
  int variant;
  float yaw;
};
struct Garland {
  V3 a, b;
  int kind;  // 0 bulbs, 1 bunting
};
struct Stall {
  float x, z, yaw;
  int color;
};
struct Fence {
  V2 a, b;
};
struct Box {
  float x, z, c, s, hw, hd, top;
};
struct Circle {
  float x, z, r, top;
  int prop;  // index into props, or -1 for scenery
};

struct RayHit {
  float t = 1e9f;
  int prop = -1;
  bool any = false;
};

// shared/village.json plus the collision rules from server/lib/mistlefoe/world.ex.
struct Village {
  float half = 36;
  float pondX, pondZ, pondRx, pondRz, wellX, wellZ;
  std::vector<Building> buildings;
  std::vector<Path> paths;
  std::vector<PlacedProp> props;
  std::vector<Tree> trees;
  std::vector<Garland> garlands;
  std::vector<Stall> stalls;
  std::vector<Fence> fences;
  std::vector<Box> boxes;
  std::vector<Circle> circles;

  static Village load();

  float support(float x, float z, float r, float maxTop) const;
  bool blocked(float x, float y, float z, float r) const;
  // Moves a body, sliding along whatever it meets.
  V3 slide(V3 from, float dx, float dz, float r) const;
  RayHit raycast(V3 o, V3 d, float range) const;
  bool onIce(float x, float z) const;
};

// Ray against an upright cylinder; returns false when it misses.
bool rayCylinder(V3 o, V3 d, V3 base, float r, float h, float& t);

}  // namespace mf

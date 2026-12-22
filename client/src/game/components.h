#pragma once
#include <deque>
#include <string>
#include <vector>

#include "gfx/renderer.h"

namespace mf {

// --- anything placed in the world
struct Transform {
  V3 pos;
  float yaw = 0, scale = 1;
};
struct Model {
  MeshId mesh;
  float seeThrough = 0;
};
struct PropRef {
  int index;  // into Village::props
};
struct Spinner {
  float speed, angle = 0;
  std::vector<MeshId> frames;
};
struct LightSource {
  V3 offset;
  float radius;
  Rgb color;
};
struct Smoke {
  float next = 0;
};

// --- players and decoys
struct NetBody {
  int id;
  struct Sample {
    double at;
    V3 pos;
    float yaw;
  };
  std::deque<Sample> samples;
  int prop = -1, flags = 0;
};
struct Avatar {
  V3 last;
  float walk = 0, speed = 0, pop = 0, hurt = 0;
};
struct Decoy {
  int id, prop;
  float pop = 1;
};

// --- short-lived things
struct Velocity {
  V3 v;
  float gravity = 0, drag = 0;
};
struct Particle {
  float life, ttl, size;
  Rgb color;
  float glow = 0, spin = 0, grow = 0;
};
struct Projectile {
  V3 from, to;
  float t = 0, dur;
  int hit;
};
struct FloatText {
  std::string text;
  Rgb color;
  float life = 0, ttl = 1.4f;
};
struct Ping {
  float life = 0, ttl = 4;
};

}  // namespace mf

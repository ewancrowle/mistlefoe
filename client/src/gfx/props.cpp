#include "gfx/models.h"

namespace mf {
using namespace pal;

Rgb bulbColor(int i) {
  static const Rgb c[] = {hex(0xff5a4d), hex(0xffd15c), hex(0x6be07a), hex(0x67b7ff), hex(0xff8ad1)};
  return c[((i % 5) + 5) % 5];
}

void snowOn(MeshBuilder& m, float x, float y, float z, float sx, float sz, float thick) {
  m.paint(snow, 0.015f).box(x, y, z, sx, thick, sz);
  m.box(x + sx * 0.08f, y + thick, z - sz * 0.05f, sx * 0.72f, thick * 0.5f, sz * 0.7f);
}

void wreath(MeshBuilder& m, float x, float y, float z, float r) {
  for (int i = 0; i < 12; i++) {
    float a = 2 * kPi * i / 12;
    m.paint(i % 2 ? fir : firLight, 0.08f).foliage().box(x + std::cos(a) * r, y + std::sin(a) * r - r * 0.2f, z, r * 0.52f, r * 0.45f, r * 0.4f);
    if (i % 3 == 0) m.paint(red).box(x + std::cos(a) * r, y + std::sin(a) * r, z + r * 0.25f, r * 0.2f, r * 0.2f, r * 0.2f);
  }
  m.paint(red).box(x - r * 0.28f, y - r * 1.15f, z + r * 0.25f, r * 0.42f, r * 0.38f, r * 0.2f);
  m.box(x + r * 0.28f, y - r * 1.15f, z + r * 0.25f, r * 0.42f, r * 0.38f, r * 0.2f);
}

void lanternBody(MeshBuilder& m, float x, float y, float z, float s) {
  m.paint(iron).box(x, y, z, 0.34f * s, 0.07f * s, 0.34f * s);
  m.paint(hex(0xffd98a)).glow(1).box(x, y + 0.07f * s, z, 0.24f * s, 0.32f * s, 0.24f * s);
  m.paint(iron);
  for (int i = 0; i < 4; i++) m.box(x + (i & 1 ? 0.13f : -0.13f) * s, y + 0.07f * s, z + (i & 2 ? 0.13f : -0.13f) * s, 0.05f * s, 0.32f * s, 0.05f * s);
  m.box(x, y + 0.39f * s, z, 0.38f * s, 0.06f * s, 0.38f * s);
  m.cylinder(x, y + 0.45f * s, z, 0.17f * s, 0.03f * s, 0.12f * s, 4);
  m.paint(snow).box(x, y + 0.45f * s, z, 0.3f * s, 0.05f * s, 0.3f * s);
}

static void gift(MeshBuilder& m, float s, float h, Rgb paper, Rgb ribbon) {
  m.paint(paper).box(0, 0, 0, s, h * 0.76f, s);
  m.box(0, h * 0.76f, 0, s * 1.08f, h * 0.12f, s * 1.08f);
  m.paint(ribbon);
  m.box(0, 0, 0, s * 0.2f, h * 0.89f, s * 1.1f);
  m.box(0, 0, 0, s * 1.1f, h * 0.89f, s * 0.2f);
  for (float k : {-1.0f, 1.0f}) {
    ScopedFrame f(m);
    m.move(k * s * 0.13f, h * 0.88f, 0);
    m.tiltZ(k * 0.5f);
    m.box(0, 0, 0, s * 0.3f, h * 0.13f, s * 0.2f);
  }
}

static void barrel(MeshBuilder& m) {
  const int n = 12;
  for (int i = 0; i < n; i++) {
    ScopedFrame f(m);
    m.turn(2 * kPi * i / n);
    m.paint(wood, 0.13f);
    // Two leaning staves per side give the barrel its belly.
    m.quad({-0.09f, 0, 0.33f}, {0.09f, 0, 0.33f}, {0.11f, 0.5f, 0.41f}, {-0.11f, 0.5f, 0.41f});
    m.quad({-0.11f, 0.5f, 0.41f}, {0.11f, 0.5f, 0.41f}, {0.09f, 0.98f, 0.33f}, {-0.09f, 0.98f, 0.33f});
  }
  m.paint(iron).cylinder(0, 0.16f, 0, 0.385f, 0.4f, 0.09f, n, false);
  m.cylinder(0, 0.74f, 0, 0.405f, 0.385f, 0.09f, n, false);
  m.paint(woodPale, 0.05f).cylinder(0, 0.88f, 0, 0.33f, 0.33f, 0.05f, n);
  m.paint(snow).cylinder(0.02f, 0.93f, 0.01f, 0.29f, 0.24f, 0.07f, 9);
}

static void crate(MeshBuilder& m) {
  m.paint(woodDark).box(0, 0.03f, 0, 0.78f, 0.72f, 0.78f);
  for (int side = 0; side < 4; side++) {
    ScopedFrame f(m);
    m.turn(side * kPi / 2);
    for (int i = 0; i < 4; i++) m.paint(woodPale, 0.1f).box(-0.3f + i * 0.2f, 0.06f, 0.39f, 0.185f, 0.66f, 0.05f);
    m.paint(wood, 0.05f).box(0, 0, 0.42f, 0.86f, 0.12f, 0.05f);
    m.box(0, 0.66f, 0.42f, 0.86f, 0.12f, 0.05f);
    m.beam({-0.34f, 0.14f, 0.43f}, {0.34f, 0.64f, 0.43f}, 0.05f, 0.1f);
  }
  for (int i = 0; i < 4; i++) m.paint(woodPale, 0.1f).box(-0.3f + i * 0.2f, 0.75f, 0, 0.185f, 0.05f, 0.84f);
  snowOn(m, 0.08f, 0.8f, -0.06f, 0.55f, 0.5f, 0.045f);
}

static void snowman(MeshBuilder& m) {
  m.paint(snow).sphere(0, 0.38f, 0, 0.45f, 14, 0.9f);
  m.sphere(0, 0.93f, 0, 0.32f, 12);
  m.sphere(0, 1.33f, 0, 0.23f, 12);
  m.paint(hex(0x25222f));
  for (float y : {0.85f, 1.0f}) m.box(0, y, 0.31f, 0.06f, 0.06f, 0.05f);
  for (float x : {-0.09f, 0.09f}) m.box(x, 1.36f, 0.2f, 0.05f, 0.06f, 0.05f);
  m.cylinder(0, 1.5f, 0, 0.25f, 0.25f, 0.04f, 10);
  m.cylinder(0, 1.54f, 0, 0.16f, 0.16f, 0.18f, 10);
  m.paint(red).cylinder(0, 1.54f, 0, 0.17f, 0.17f, 0.05f, 10);
  m.paint(hex(0xf08a3c)).beam({0, 1.31f, 0.2f}, {0, 1.29f, 0.42f}, 0.06f);
  m.paint(red).cylinder(0, 1.1f, 0, 0.25f, 0.23f, 0.1f, 10);
  m.box(0.12f, 0.86f, 0.24f, 0.11f, 0.3f, 0.07f);
  m.paint(woodDark).beam({0.28f, 0.98f, 0}, {0.6f, 1.22f, 0.05f}, 0.05f);
  m.beam({-0.28f, 0.98f, 0}, {-0.6f, 1.16f, 0.08f}, 0.05f);
}

static void candyCane(MeshBuilder& m, float s) {
  V3 prev{0, 0, 0};
  int k = 0;
  auto to = [&](V3 p) {
    m.paint(k++ % 2 ? red : cream).beam(prev * s, p * s, 0.14f * s);
    prev = p;
  };
  for (int i = 1; i <= 7; i++) to({0, i * 0.155f, 0});
  for (int i = 1; i <= 6; i++) {
    float a = kPi * i / 6;
    to({0.2f - std::cos(a) * 0.2f, 1.085f + std::sin(a) * 0.26f, 0});
  }
  m.paint(green).box(0, 0.62f * s, 0.09f * s, 0.26f * s, 0.12f * s, 0.08f * s);
}

static void lamppost(MeshBuilder& m) {
  m.paint(iron).cylinder(0, 0, 0, 0.17f, 0.13f, 0.28f, 8);
  m.cylinder(0, 0.28f, 0, 0.065f, 0.05f, 2.2f, 8);
  m.cylinder(0, 1.2f, 0, 0.09f, 0.09f, 0.07f, 8);
  m.box(0, 2.3f, 0, 0.5f, 0.05f, 0.05f);
  lanternBody(m, 0, 2.48f, 0, 1.15f);
  wreath(m, 0, 1.75f, 0.09f, 0.16f);
  m.paint(snow).cylinder(0, 0, 0, 0.32f, 0.12f, 0.1f, 9);
}

static void bench(MeshBuilder& m) {
  for (int i = 0; i < 3; i++) m.paint(woodPale, 0.08f).box(0, 0.3f, -0.12f + i * 0.13f, 1.05f, 0.05f, 0.11f);
  for (float x : {-0.42f, 0.42f}) {
    m.paint(iron).box(x, 0, 0, 0.07f, 0.3f, 0.32f);
    m.box(x, 0.3f, -0.21f, 0.07f, 0.34f, 0.06f);
  }
  for (int i = 0; i < 2; i++) m.paint(woodPale, 0.08f).box(0, 0.42f + i * 0.13f, -0.24f, 1.05f, 0.1f, 0.045f);
  snowOn(m, -0.14f, 0.35f, 0.02f, 0.62f, 0.28f, 0.05f);
}

static void basket(MeshBuilder& m) {
  m.paint(woodPale).cylinder(0, 0, 0, 0.24f, 0.32f, 0.26f, 10);
  m.paint(wood).cylinder(0, 0.1f, 0, 0.285f, 0.295f, 0.05f, 10, false);
  m.cylinder(0, 0.24f, 0, 0.335f, 0.335f, 0.05f, 10);
  for (int i = 0; i < 7; i++) {
    float a = i * 0.9f;
    m.paint(i % 3 == 0 ? gold : red, 0.08f).sphere(std::cos(a) * 0.18f, 0.33f, std::sin(a) * 0.18f, 0.085f, 6);
  }
  m.paint(red, 0.05f).sphere(0, 0.38f, 0, 0.09f, 6);
}

static void sack(MeshBuilder& m) {
  m.paint(redDark).sphere(0, 0.3f, 0, 0.37f, 10, 0.85f);
  m.cylinder(0, 0.42f, 0, 0.32f, 0.16f, 0.2f, 10);
  m.paint(gold).cylinder(0, 0.6f, 0, 0.17f, 0.17f, 0.05f, 8);
  m.paint(redDark).cylinder(0, 0.65f, 0, 0.14f, 0.25f, 0.1f, 8);
  m.paint(blue).box(0.05f, 0.7f, 0.02f, 0.16f, 0.13f, 0.16f);
  m.paint(green).box(-0.09f, 0.68f, -0.04f, 0.13f, 0.12f, 0.13f);
}

static void sled(MeshBuilder& m) {
  for (float x : {-0.22f, 0.22f}) {
    m.paint(redDark).beam({x, 0.05f, -0.45f}, {x, 0.05f, 0.34f}, 0.05f, 0.07f);
    m.beam({x, 0.05f, 0.34f}, {x, 0.26f, 0.5f}, 0.05f, 0.07f);
    for (float z : {-0.3f, 0.2f}) m.box(x, 0.05f, z, 0.05f, 0.18f, 0.05f);
  }
  for (int i = 0; i < 4; i++) m.paint(woodPale, 0.08f).box(-0.21f + i * 0.14f, 0.23f, -0.06f, 0.125f, 0.05f, 0.82f);
  m.paint(hex(0xd9b98a)).beam({-0.22f, 0.26f, 0.5f}, {0.22f, 0.26f, 0.5f}, 0.035f);
  snowOn(m, 0.03f, 0.28f, -0.16f, 0.34f, 0.34f, 0.04f);
}

static void stump(MeshBuilder& m) {
  m.paint(beam).cylinder(0, 0, 0, 0.4f, 0.31f, 0.36f, 9);
  for (int i = 0; i < 4; i++) {
    float a = i * 1.6f + 0.4f;
    m.paint(beam, 0.08f).beam({std::cos(a) * 0.25f, 0.1f, std::sin(a) * 0.25f}, {std::cos(a) * 0.46f, 0.02f, std::sin(a) * 0.46f}, 0.13f);
  }
  m.paint(woodPale).cylinder(0, 0.36f, 0, 0.28f, 0.28f, 0.03f, 9);
  m.paint(wood).cylinder(0, 0.39f, 0, 0.15f, 0.15f, 0.01f, 8);
  m.paint(snow).cylinder(-0.1f, 0.38f, -0.06f, 0.19f, 0.15f, 0.06f, 7);
}

static void logs(MeshBuilder& m) {
  auto log = [&](float x, float y) {
    ScopedFrame f(m);
    m.move(x, y, -0.45f);
    m.tiltX(kPi / 2);
    m.paint(beam, 0.12f).cylinder(0, 0, 0, 0.135f, 0.135f, 0.9f, 8);
    m.paint(woodPale, 0.05f).cylinder(0, 0.9f, 0, 0.105f, 0.105f, 0.012f, 8);
    m.cylinder(0, -0.012f, 0, 0.105f, 0.105f, 0.012f, 8);
  };
  for (int row = 0; row < 3; row++)
    for (int i = 0; i < 4 - row; i++) log(-0.4f + row * 0.135f + i * 0.268f, 0.135f + row * 0.232f);
  m.paint(snow).box(0, 0.7f, 0, 0.5f, 0.06f, 0.78f);
  m.box(-0.3f, 0.47f, 0.02f, 0.2f, 0.05f, 0.7f);
  m.box(0.3f, 0.47f, -0.05f, 0.2f, 0.05f, 0.66f);
}

// A ring of drooping boughs: alternating long and short points.
static void boughs(MeshBuilder& m, float y, float r, float h, int n, float twist, float sway) {
  for (int i = 0; i < n; i++) {
    float a0 = twist + 2 * kPi * i / n, a1 = twist + 2 * kPi * (i + 0.5f) / n, a2 = twist + 2 * kPi * (i + 1) / n;
    float rr = r * m.rng.range(0.88f, 1.1f);
    V3 top{0, y + h, 0}, tip{std::cos(a1) * rr, y - h * 0.1f, std::sin(a1) * rr};
    V3 l{std::cos(a0) * r * 0.62f, y + h * 0.16f, std::sin(a0) * r * 0.62f}, q{std::cos(a2) * r * 0.62f, y + h * 0.16f, std::sin(a2) * r * 0.62f};
    m.sway(sway);
    m.tri(top, l, tip);
    m.tri(top, tip, q);
  }
}

static void firShape(MeshBuilder& m, float height, float radius, int tiers, float snowAmount, float base) {
  for (int t = 0; t < tiers; t++) {
    float k = float(t) / tiers, y = base + (height - base) * k * 0.92f;
    float r = radius * (1 - k * 0.86f), h = (height - base) / tiers * 1.75f;
    float tw = t * 0.7f + m.rng.unit();
    float s = 0.1f + 0.3f * k;
    m.paint(mix(fir, firLight, k * 0.55f), 0.1f).foliage();
    boughs(m, y, r, h, 11, tw, s);
    m.paint(mix(fir, firLight, 0.7f), 0.1f).foliage();
    boughs(m, y + h * 0.13f, r * 0.84f, h * 0.9f, 9, tw + 0.3f, s);
    if (snowAmount > 0) {
      m.paint(snow, 0.02f).foliage();
      boughs(m, y + h * 0.24f, r * 0.74f * snowAmount, h * 0.8f, 7, tw + 0.55f, s);
    }
  }
}

static void pottedFir(MeshBuilder& m) {
  m.paint(redDark).cylinder(0, 0, 0, 0.2f, 0.27f, 0.32f, 9);
  m.paint(gold).cylinder(0, 0.24f, 0, 0.27f, 0.28f, 0.06f, 9);
  m.paint(woodDark).cylinder(0, 0.32f, 0, 0.05f, 0.05f, 0.12f, 6);
  firShape(m, 1.38f, 0.42f, 4, 0, 0.42f);
  for (int i = 0; i < 9; i++) {
    float a = i * 2.4f, k = float(i) / 9;
    m.paint(bulbColor(i)).glow(0.9f).box(std::cos(a) * 0.34f * (1 - k * 0.8f), 0.52f + k * 0.75f, std::sin(a) * 0.34f * (1 - k * 0.8f), 0.07f, 0.07f, 0.07f);
  }
  m.paint(gold).glow(0.8f).box(0, 1.38f, 0, 0.13f, 0.13f, 0.13f);
}

static void nutcracker(MeshBuilder& m) {
  m.paint(woodDark).box(0, 0, 0, 0.46f, 0.08f, 0.4f);
  for (float x : {-0.1f, 0.1f}) {
    m.paint(hex(0x25222f)).box(x, 0.08f, 0, 0.15f, 0.22f, 0.18f);
    m.paint(cream).box(x, 0.3f, 0, 0.14f, 0.26f, 0.16f);
  }
  m.paint(red).box(0, 0.56f, 0, 0.4f, 0.42f, 0.26f);
  m.paint(gold).box(0, 0.64f, 0.02f, 0.42f, 0.06f, 0.26f);
  for (float y : {0.75f, 0.86f}) for (float x : {-0.09f, 0.09f}) m.box(x, y, 0.13f, 0.05f, 0.05f, 0.03f);
  for (float x : {-0.26f, 0.26f}) {
    m.paint(red).box(x, 0.6f, 0, 0.12f, 0.36f, 0.16f);
    m.paint(gold).box(x, 0.94f, 0, 0.17f, 0.06f, 0.2f);
    m.paint(cream).box(x, 0.52f, 0, 0.1f, 0.08f, 0.12f);
  }
  m.paint(hex(0xf0c39c)).box(0, 0.99f, 0, 0.28f, 0.3f, 0.25f);
  m.paint(cream).box(0, 0.97f, 0.12f, 0.2f, 0.12f, 0.06f);
  m.paint(hex(0x25222f)).box(-0.07f, 1.17f, 0.125f, 0.05f, 0.05f, 0.02f);
  m.box(0.07f, 1.17f, 0.125f, 0.05f, 0.05f, 0.02f);
  m.cylinder(0, 1.28f, 0, 0.17f, 0.2f, 0.32f, 10);
  m.paint(gold).cylinder(0, 1.3f, 0, 0.18f, 0.185f, 0.05f, 10, false);
  m.box(0, 1.42f, 0.19f, 0.09f, 0.1f, 0.03f);
}

static void milkChurn(MeshBuilder& m) {
  Rgb tin = hex(0xa9b0c0);
  m.paint(tin).cylinder(0, 0, 0, 0.27f, 0.27f, 0.48f, 11);
  m.cylinder(0, 0.48f, 0, 0.27f, 0.15f, 0.14f, 11, false);
  m.cylinder(0, 0.62f, 0, 0.15f, 0.17f, 0.12f, 10);
  m.paint(hex(0x7d8496)).cylinder(0, 0.1f, 0, 0.28f, 0.28f, 0.04f, 11, false);
  m.cylinder(0, 0.4f, 0, 0.28f, 0.28f, 0.04f, 11, false);
  m.cylinder(0, 0.74f, 0, 0.2f, 0.2f, 0.05f, 10);
  m.box(0.26f, 0.44f, 0, 0.08f, 0.16f, 0.05f);
  m.box(-0.26f, 0.44f, 0, 0.08f, 0.16f, 0.05f);
  m.paint(snow).cylinder(0, 0.79f, 0, 0.17f, 0.12f, 0.05f, 9);
}

static void bucket(MeshBuilder& m) {
  for (int i = 0; i < 9; i++) {
    ScopedFrame f(m);
    m.turn(2 * kPi * i / 9);
    m.paint(woodPale, 0.12f).quad({-0.065f, 0, 0.18f}, {0.065f, 0, 0.18f}, {0.088f, 0.34f, 0.24f}, {-0.088f, 0.34f, 0.24f});
  }
  m.paint(iron).cylinder(0, 0.08f, 0, 0.205f, 0.21f, 0.04f, 9, false);
  m.cylinder(0, 0.27f, 0, 0.24f, 0.245f, 0.04f, 9, false);
  m.paint(ice).cylinder(0, 0.27f, 0, 0.215f, 0.215f, 0.02f, 9);
  m.paint(iron).beam({-0.24f, 0.34f, 0}, {-0.12f, 0.44f, 0}, 0.03f);
  m.beam({-0.12f, 0.44f, 0}, {0.12f, 0.44f, 0}, 0.03f);
  m.beam({0.12f, 0.44f, 0}, {0.24f, 0.34f, 0}, 0.03f);
}

static void hay(MeshBuilder& m) {
  Rgb straw = hex(0xdcb255);
  m.paint(straw).box(0, 0, 0, 1.0f, 0.62f, 0.68f);
  for (int i = 0; i < 26; i++) {
    float x = m.rng.range(-0.46f, 0.46f), y = m.rng.range(0.04f, 0.54f);
    m.paint(straw, 0.2f).box(x, y, m.rng.chance(0.5f) ? 0.34f : -0.34f, m.rng.range(0.1f, 0.24f), 0.035f, 0.04f);
  }
  for (float x : {-0.26f, 0.26f}) m.paint(redDark).box(x, -0.005f, 0, 0.05f, 0.635f, 0.7f);
  snowOn(m, 0.05f, 0.62f, 0, 0.8f, 0.52f, 0.055f);
}

static void mailbox(MeshBuilder& m) {
  m.paint(iron).box(0, 0, 0, 0.44f, 0.08f, 0.38f);
  m.paint(red).box(0, 0.08f, 0, 0.38f, 0.76f, 0.32f);
  m.cylinder(0, 0.84f, 0, 0.24f, 0.18f, 0.12f, 10);
  m.box(0, 0.84f, 0, 0.42f, 0.08f, 0.36f);
  m.paint(gold).box(0, 0.62f, 0.165f, 0.24f, 0.06f, 0.02f);
  m.paint(cream).box(0, 0.3f, 0.165f, 0.22f, 0.18f, 0.02f);
  m.paint(green).box(0, 0.36f, 0.18f, 0.1f, 0.06f, 0.01f);
  m.paint(snow).dome(0, 0.93f, 0, 0.24f, 0.2f, 10);
  m.paint(gold).sphere(0, 1.16f, 0, 0.07f, 6);
}

static void snowglobe(MeshBuilder& m) {
  m.paint(redDark).cylinder(0, 0, 0, 0.37f, 0.31f, 0.2f, 12);
  m.paint(gold).cylinder(0, 0.14f, 0, 0.34f, 0.33f, 0.05f, 12, false);
  m.paint(hex(0xa8d4ea)).glow(0.18f).sphere(0, 0.5f, 0, 0.34f, 14);
  m.paint(snow).cylinder(0, 0.22f, 0, 0.26f, 0.325f, 0.14f, 12);
  // The scene inside is drawn slightly proud of the glass so it reads at this size.
  m.paint(green).box(0.02f, 0.4f, 0.31f, 0.2f, 0.09f, 0.05f);
  m.box(0.02f, 0.49f, 0.31f, 0.12f, 0.09f, 0.05f);
  m.box(0.02f, 0.58f, 0.3f, 0.05f, 0.07f, 0.05f);
  m.paint(hex(0xffffff)).box(-0.15f, 0.66f, 0.2f, 0.08f, 0.1f, 0.06f);
}

static void bush(MeshBuilder& m) {
  struct Blob { float x, y, z, r; };
  static const Blob b[] = {{0, 0.34f, 0, 0.38f}, {0.24f, 0.26f, 0.12f, 0.27f}, {-0.25f, 0.26f, 0.05f, 0.27f}, {0.04f, 0.26f, -0.24f, 0.28f}, {-0.05f, 0.22f, 0.27f, 0.25f}};
  for (auto& q : b)
    for (int i = 0; i < 26; i++) {
      V3 d = normalize({m.rng.range(-1, 1), m.rng.range(-0.5f, 1), m.rng.range(-1, 1)});
      V3 p{q.x + d.x * q.r, q.y + d.y * q.r, q.z + d.z * q.r};
      bool top = d.y > 0.55f && m.rng.chance(0.75f);
      m.paint(top ? snow : mix(fir, firLight, clamp(d.y * 0.5f + 0.4f, 0, 1)), 0.08f).foliage().sway(0.15f);
      ScopedFrame f(m);
      m.move(p.x, std::max(p.y, 0.05f), p.z);
      m.turn(m.rng.range(0, 6));
      m.tiltX(m.rng.range(-0.7f, 0.7f));
      m.box(0, -0.04f, 0, 0.2f, 0.09f, 0.15f);
    }
  m.paint(fir).foliage().sphere(0, 0.28f, 0, 0.36f, 8, 0.8f);
  for (int i = 0; i < 9; i++) {
    float a = i * 0.7f + 0.2f;
    m.paint(red).box(std::cos(a) * 0.41f, 0.22f + 0.13f * (i % 3), std::sin(a) * 0.41f, 0.075f, 0.075f, 0.075f);
  }
}

static void gingerbread(MeshBuilder& m) {
  Rgb dough = hex(0xb06a38);
  m.paint(dough);
  m.beam({-0.05f, 0.42f, 0}, {-0.17f, 0.04f, 0}, 0.13f, 0.16f);
  m.beam({0.05f, 0.42f, 0}, {0.17f, 0.04f, 0}, 0.13f, 0.16f);
  m.box(0, 0.34f, 0, 0.32f, 0.4f, 0.13f);
  m.beam({-0.1f, 0.64f, 0}, {-0.34f, 0.5f, 0}, 0.13f, 0.14f);
  m.beam({0.1f, 0.64f, 0}, {0.34f, 0.5f, 0}, 0.13f, 0.14f);
  {
    ScopedFrame f(m);
    m.move(0, 0.9f, -0.065f);
    m.tiltX(kPi / 2);
    m.cylinder(0, 0, 0, 0.21f, 0.21f, 0.13f, 12);
  }
  m.paint(cream);
  for (float x : {-0.08f, 0.08f}) m.box(x, 0.92f, 0.07f, 0.045f, 0.055f, 0.02f);
  m.box(0, 0.81f, 0.07f, 0.13f, 0.03f, 0.02f);
  m.box(-0.3f, 0.5f, 0.07f, 0.03f, 0.12f, 0.02f);
  m.box(0.3f, 0.5f, 0.07f, 0.03f, 0.12f, 0.02f);
  m.box(-0.155f, 0.08f, 0.09f, 0.14f, 0.03f, 0.02f);
  m.box(0.155f, 0.08f, 0.09f, 0.14f, 0.03f, 0.02f);
  m.paint(red).box(0, 0.6f, 0.07f, 0.06f, 0.06f, 0.03f);
  m.paint(green).box(0, 0.46f, 0.07f, 0.06f, 0.06f, 0.03f);
}

void buildProp(MeshBuilder& m, const std::string& id) {
  if (id == "barrel") barrel(m);
  else if (id == "crate") crate(m);
  else if (id == "gift_small") gift(m, 0.42f, 0.42f, green, gold);
  else if (id == "gift_large") gift(m, 0.76f, 0.84f, red, cream);
  else if (id == "snowman") snowman(m);
  else if (id == "candy_cane") candyCane(m, 1.07f);
  else if (id == "lamppost") lamppost(m);
  else if (id == "lantern") lanternBody(m, 0, 0, 0, 0.92f);
  else if (id == "bench") bench(m);
  else if (id == "basket") basket(m);
  else if (id == "sack") sack(m);
  else if (id == "sled") sled(m);
  else if (id == "stump") stump(m);
  else if (id == "logs") logs(m);
  else if (id == "potted_fir") pottedFir(m);
  else if (id == "nutcracker") nutcracker(m);
  else if (id == "milk_churn") milkChurn(m);
  else if (id == "bucket") bucket(m);
  else if (id == "hay") hay(m);
  else if (id == "mailbox") mailbox(m);
  else if (id == "snowglobe") snowglobe(m);
  else if (id == "bush") bush(m);
  else if (id == "gingerbread") gingerbread(m);
}

void buildTree(MeshBuilder& m, int variant) {
  if (variant == 3) {  // bare birch with snow along its branches
    Rgb bark = hex(0xc9c0b8);
    m.paint(bark).cylinder(0, 0, 0, 0.17f, 0.1f, 2.6f, 7);
    for (int i = 0; i < 5; i++) m.paint(hex(0x5a5058)).box(m.rng.range(-0.06f, 0.06f), 0.4f + i * 0.45f, 0.13f - i * 0.012f, 0.13f, 0.05f, 0.03f);
    for (int i = 0; i < 9; i++) {
      float a = i * 2.4f, y = 1.4f + i * 0.17f, l = 1.35f - i * 0.08f;
      V3 p{0, y, 0}, q{std::cos(a) * l * 0.6f, y + 0.55f, std::sin(a) * l * 0.6f}, r{std::cos(a + 0.3f) * l, y + 1.0f, std::sin(a + 0.3f) * l};
      m.paint(bark, 0.05f).beam(p, q, 0.08f);
      m.beam(q, r, 0.055f);
      m.paint(snow).beam(q + V3{0, 0.04f, 0}, r + V3{0, 0.04f, 0}, 0.06f, 0.04f);
      for (int k = 0; k < 5; k++) {
        V3 t = lerp(q, r, m.rng.unit()) + V3{m.rng.range(-0.25f, 0.25f), m.rng.range(-0.25f, 0.2f), m.rng.range(-0.25f, 0.25f)};
        m.paint(hex(0xd98a45), 0.18f).foliage().sway(0.5f).box(t.x, t.y, t.z, 0.13f, 0.06f, 0.11f);
      }
    }
    return;
  }
  float h = variant == 2 ? 5.4f : variant == 1 ? 3.7f : 4.6f;
  float r = variant == 2 ? 1.15f : variant == 1 ? 1.5f : 1.55f;
  m.paint(woodDark).cylinder(0, 0, 0, 0.21f, 0.13f, 1.0f, 7);
  firShape(m, h, r, variant == 1 ? 5 : 6, variant == 1 ? 1.12f : 1.0f, 0.7f);
  m.paint(snow, 0.01f).cylinder(0, 0, 0, 0.6f, 0.2f, 0.12f, 9);
}

void buildGrassTuft(MeshBuilder& m, int variant) {
  int n = variant ? 7 : 11;
  for (int i = 0; i < n; i++) {
    float a = m.rng.range(0, 2 * kPi), r = m.rng.range(0.02f, 0.24f), h = variant ? m.rng.range(0.16f, 0.3f) : m.rng.range(0.35f, 0.7f);
    V3 b{std::cos(a) * r, 0, std::sin(a) * r}, t{std::cos(a) * r * 1.6f, h, std::sin(a) * r * 1.6f};
    float w = 0.028f;
    m.paint(variant ? hex(0x7c8a4a) : hex(0xcfae5c), 0.15f).foliage().sway(0.0f);
    m.tri({b.x - w, 0, b.z + w}, {b.x + w, 0, b.z - w}, t);
    if (!variant) m.paint(hex(0xecd79a), 0.08f).foliage().sway(0.5f).box(t.x, t.y - 0.06f, t.z, 0.055f, 0.14f, 0.055f);
  }
}

void buildPlayer(MeshBuilder& m) {
  // Pyramid body and sphere head, both painted with the player's colour.
  m.paint(cream).tint(1);
  float b = 0.36f, h = 0.98f;
  V3 top{0, h, 0};
  V3 c[4] = {{-b, 0.05f, b}, {b, 0.05f, b}, {b, 0.05f, -b}, {-b, 0.05f, -b}};
  for (int i = 0; i < 4; i++) m.tri(c[i], c[(i + 1) % 4], top);
  m.box(0, 0, 0, b * 2.06f, 0.07f, b * 2.06f);
  m.paint(cream).tint(0.72f).sphere(0, 1.08f, 0, 0.27f, 14);
  m.paint(hex(0x25222f));
  for (float x : {-0.09f, 0.09f}) m.box(x, 1.06f, 0.25f, 0.06f, 0.1f, 0.04f);
}

void buildSeekerHat(MeshBuilder& m) {
  m.paint(snow).cylinder(0, 1.2f, 0, 0.27f, 0.26f, 0.09f, 12);
  m.paint(red).cylinder(0, 1.28f, 0, 0.24f, 0.1f, 0.24f, 10);
  m.beam({0, 1.5f, 0}, {0.14f, 1.62f, -0.12f}, 0.13f);
  m.paint(snow).sphere(0.17f, 1.62f, -0.15f, 0.09f, 7);
}

void buildSnowball(MeshBuilder& m) { m.paint(snow).sphere(0, 0, 0, 1, 8); }
void buildSpark(MeshBuilder& m) { m.paint(snow).tint(1).glow(0).box(0, -0.5f, 0, 1, 1, 1); }

void buildStar(MeshBuilder& m) {
  m.paint(gold).glow(1);
  for (int i = 0; i < 5; i++) {
    float a = kPi / 2 + 2 * kPi * i / 5, w = 0.42f;
    V3 tip{std::cos(a), std::sin(a), 0}, l{std::cos(a + 0.63f) * w, std::sin(a + 0.63f) * w, 0}, r{std::cos(a - 0.63f) * w, std::sin(a - 0.63f) * w, 0};
    for (float z : {0.28f, -0.28f}) {
      m.tri({0, 0, z}, l, tip);
      m.tri({0, 0, z}, tip, r);
    }
  }
}

void buildNote(MeshBuilder& m) {
  m.paint(gold).tint(1).glow(0.8f);
  m.box(-0.12f, 0, 0, 0.28f, 0.2f, 0.12f);
  m.box(0.0f, 0.1f, 0, 0.08f, 0.62f, 0.1f);
  m.box(0.12f, 0.58f, 0, 0.24f, 0.14f, 0.1f);
}

void buildWindmillSails(MeshBuilder& m) {
  m.paint(iron).box(0, -0.25f, 0, 0.5f, 0.5f, 0.5f);
  for (int i = 0; i < 4; i++) {
    ScopedFrame f(m);
    m.tiltZ(i * kPi / 2);
    m.paint(beam).box(0, 0, 0.1f, 0.14f, 4.3f, 0.12f);
    for (int k = 0; k < 7; k++) m.paint(woodPale, 0.06f).box(0.42f, 0.95f + k * 0.5f, 0.1f, 0.84f, 0.06f, 0.06f);
    m.box(0.82f, 0.9f, 0.1f, 0.06f, 3.3f, 0.06f);
    m.paint(cream, 0.04f).box(0.45f, 1.0f, 0.06f, 0.7f, 2.9f, 0.03f);
  }
}

void buildPinwheel(MeshBuilder& m) {
  m.paint(iron).box(0, -0.07f, 0, 0.14f, 0.14f, 0.2f);
  for (int i = 0; i < 4; i++) {
    ScopedFrame f(m);
    m.tiltZ(i * kPi / 2);
    m.paint(cream).tri({0, 0, 0.05f}, {0.22f, 0.8f, 0.05f}, {-0.1f, 0.8f, 0.05f});
  }
}

void buildSnowBank(MeshBuilder& m, float w, float d, float h) {
  ScopedFrame f(m);
  m.paint(snow, 0.01f);
  m.scale(w, 1, d);
  m.dome(0, -0.02f, 0, 0.5f, h, 12);
}

void buildWell(MeshBuilder& m) {
  for (int row = 0; row < 3; row++)
    for (int i = 0; i < 12; i++) {
      ScopedFrame f(m);
      m.turn(2 * kPi * (i + row * 0.5f) / 12);
      m.paint(stone, 0.12f).box(0, row * 0.27f, 0.82f, 0.42f, 0.25f, 0.26f);
    }
  m.paint(hex(0x2b3c5a)).cylinder(0, 0.4f, 0, 0.72f, 0.72f, 0.02f, 12);
  for (int i = 0; i < 9; i++) {
    ScopedFrame f(m);
    m.turn(2 * kPi * i / 9 + 0.3f);
    m.paint(snow, 0.02f).box(0, 0.81f, 0.83f, 0.5f, 0.07f, 0.24f);
  }
  for (float x : {-0.8f, 0.8f}) m.paint(beam).box(x, 0, 0, 0.14f, 2.1f, 0.14f);
  m.beam({-0.95f, 1.75f, 0}, {0.95f, 1.75f, 0}, 0.12f);
  m.paint(woodDark).beam({0, 1.75f, 0}, {0, 1.1f, 0}, 0.04f);
  m.paint(wood).cylinder(0, 0.85f, 0, 0.13f, 0.17f, 0.26f, 8);
  for (float s : {-1.0f, 1.0f})
    for (int i = 0; i < 6; i++) {
      ScopedFrame f(m);
      m.move(-0.95f + i * 0.38f, 2.5f, 0);
      m.tiltX(s * 0.7f);
      m.paint(i % 3 ? hex(0x8a4f3c) : hex(0x9a5a44), 0.08f).box(0, -0.05f, s * 0.42f, 0.36f, 0.07f, 0.9f);
      m.paint(snow, 0.01f).box(0, 0.02f, s * 0.32f, 0.38f, 0.08f, 0.62f + 0.1f * (i % 3));
    }
}

void buildFence(MeshBuilder& m, const Fence& fence, uint32_t seed) {
  m.rng = Rng(seed);
  V3 a{fence.a.x, 0, fence.a.y}, b{fence.b.x, 0, fence.b.y};
  float len = length(b - a);
  int n = std::max(1, int(len / 1.7f));
  for (int i = 0; i <= n; i++) {
    V3 p = lerp(a, b, float(i) / n);
    m.paint(beam, 0.1f).box(p.x, 0, p.z, 0.15f, 1.0f, 0.15f);
    m.paint(snow).box(p.x, 1.0f, p.z, 0.19f, 0.07f, 0.19f);
  }
  for (int i = 0; i < n; i++) {
    V3 p = lerp(a, b, float(i) / n), q = lerp(a, b, float(i + 1) / n);
    for (float y : {0.42f, 0.78f}) {
      float j = m.rng.range(-0.05f, 0.05f);
      m.paint(wood, 0.1f).beam(p + V3{0, y + j, 0}, q + V3{0, y - j, 0}, 0.07f, 0.11f);
      if (y > 0.5f) m.paint(snow).beam(lerp(p, q, 0.1f) + V3{0, y + j + 0.07f, 0}, lerp(p, q, 0.85f) + V3{0, y - j + 0.07f, 0}, 0.09f, 0.05f);
    }
  }
}

void buildGarland(MeshBuilder& m, const Garland& g, uint32_t seed) {
  m.rng = Rng(seed);
  float len = length(g.b - g.a), sag = len * 0.09f;
  int n = std::max(4, int(len / (g.kind ? 0.5f : 0.55f)));
  auto at = [&](float t) { return lerp(g.a, g.b, t) - V3{0, sag * 4 * t * (1 - t), 0}; };
  V3 dir = normalize({g.b.x - g.a.x, 0, g.b.z - g.a.z});
  for (int i = 0; i < n; i++) {
    V3 p = at(float(i) / n), q = at(float(i + 1) / n);
    m.paint(g.kind ? cream : iron).beam(p, q, 0.04f);
    if (g.kind) {
      static const Rgb flags[] = {hex(0xc93a3c), hex(0x3f7a4a), hex(0xe0b45a), hex(0x7a5aa8)};
      V3 l = q - dir * 0.18f, r = q + dir * 0.18f;
      m.paint(flags[i % 4]).sway(0.12f).tri(l, r, q - V3{0, 0.42f, 0});
    } else {
      m.paint(bulbColor(i)).glow(1).box(q.x, q.y - 0.19f, q.z, 0.13f, 0.17f, 0.13f);
    }
  }
}

void buildStall(MeshBuilder& m, int color, uint32_t seed) {
  m.rng = Rng(seed);
  Rgb cloth = color ? blue : red;
  const float w = 1.55f, d = 1.1f;
  for (float x : {-w, w})
    for (float z : {-d, d}) m.paint(beam, 0.05f).box(x, 0, z, 0.12f, z > 0 ? 1.95f : 2.45f, 0.12f);
  m.paint(beam).beam({-w, 1.9f, d}, {w, 1.9f, d}, 0.09f);
  m.beam({-w, 2.4f, -d}, {w, 2.4f, -d}, 0.09f);
  for (float x : {-w, w}) m.beam({x, 2.4f, -d}, {x, 1.9f, d}, 0.09f);
  // Counter with goods.
  m.paint(woodDark).box(0, 0, 0, 2.7f, 0.74f, 1.0f);
  for (int i = 0; i < 9; i++) m.paint(wood, 0.12f).box(-1.2f + i * 0.3f, 0, 0.51f, 0.28f, 0.74f, 0.06f);
  m.paint(woodPale).box(0, 0.74f, 0, 2.86f, 0.09f, 1.16f);
  static const Rgb goods[] = {hex(0xd9483f), hex(0xf0b440), hex(0x6da858), hex(0xf7ead2), hex(0xb06a38), hex(0x7a5aa8)};
  for (int tray = 0; tray < 4; tray++) {
    float x = -1.02f + tray * 0.68f;
    m.paint(wood).box(x, 0.83f, 0.05f, 0.6f, 0.1f, 0.8f);
    Rgb g = goods[m.rng.below(6)];
    for (int i = 0; i < 3; i++)
      for (int k = 0; k < 4; k++) m.paint(g, 0.14f).box(x - 0.18f + i * 0.18f, 0.9f, -0.24f + k * 0.19f, 0.14f, 0.1f + 0.05f * m.rng.unit(), 0.14f);
  }
  // Striped awning, valance and back cloth.
  const int n = 9;
  for (int i = 0; i < n; i++) {
    float x0 = -1.8f + 3.6f * i / n, x1 = -1.8f + 3.6f * (i + 1) / n, xm = (x0 + x1) / 2;
    Rgb c = i % 2 ? cream : cloth;
    m.paint(c);
    m.beam({xm, 2.58f, -1.4f}, {xm, 1.98f, 1.45f}, x1 - x0, 0.08f);
    m.tri({x0, 1.98f, 1.46f}, {x1, 1.98f, 1.46f}, {xm, 1.66f, 1.46f});
    m.quad({x0, 2.0f, 1.455f}, {x1, 2.0f, 1.455f}, {x1, 1.82f, 1.455f}, {x0, 1.82f, 1.455f});
    if (i > 0 && i < n - 1) m.quad({x0, 0.6f, -d - 0.02f}, {x1, 0.6f, -d - 0.02f}, {x1, 2.45f, -d - 0.02f}, {x0, 2.45f, -d - 0.02f});
  }
  // Snow has slid down unevenly.
  for (int i = 0; i < 8; i++) {
    float x = -1.55f + i * 0.44f, l = 0.35f + 0.5f * m.rng.unit();
    float t0 = 0.02f, t1 = t0 + l * 0.42f;
    m.paint(snow, 0.01f).beam({x, lerp(2.65f, 2.05f, t0), lerp(-1.4f, 1.45f, t0)}, {x, lerp(2.65f, 2.05f, t1), lerp(-1.4f, 1.45f, t1)}, 0.46f, 0.1f);
  }
  m.paint(iron).beam({0, 1.95f, 1.0f}, {0, 1.75f, 1.0f}, 0.03f);
  lanternBody(m, 0, 1.45f, 1.0f, 0.6f);
}

void buildVillageTree(MeshBuilder& m) {
  const float H = 9.2f, base = 1.1f;
  // Stone planter.
  for (int row = 0; row < 2; row++)
    for (int i = 0; i < 16; i++) {
      ScopedFrame f(m);
      m.turn(2 * kPi * (i + row * 0.5f) / 16);
      m.paint(stone, 0.1f).box(0, row * 0.3f, 1.55f, 0.6f, 0.28f, 0.3f);
    }
  m.paint(snow).cylinder(0, 0.45f, 0, 1.6f, 1.45f, 0.2f, 16);
  m.paint(woodDark).cylinder(0, 0, 0, 0.4f, 0.25f, 2.2f, 9);
  const int tiers = 8;
  for (int t = 0; t < tiers; t++) {
    float k = float(t) / tiers, y = base + (H - base) * k * 0.93f, r = 3.1f * (1 - k * 0.9f), h = 1.95f - k * 0.5f;
    m.paint(mix(fir, firLight, k * 0.4f), 0.1f).foliage();
    boughs(m, y, r, h, 17, t * 0.5f, 0.06f + 0.1f * k);
    m.paint(mix(fir, firLight, 0.55f), 0.1f).foliage();
    boughs(m, y + 0.2f, r * 0.86f, h * 0.92f, 13, t * 0.5f + 0.2f, 0.06f + 0.1f * k);
    m.paint(snow, 0.02f).foliage();
    boughs(m, y + 0.42f, r * 0.62f, h * 0.7f, 9, t * 0.5f + 0.4f, 0.06f + 0.1f * k);
    int n = 13 - t;
    for (int i = 0; i < n; i++) {
      float a = 2 * kPi * i / n + t * 0.8f;
      float rr = r * 0.88f;
      m.paint(bulbColor(i * 3 + t)).glow(0.95f).sphere(std::cos(a) * rr, y + 0.1f, std::sin(a) * rr, 0.13f, 6);
    }
  }
  // Tinsel spiral.
  V3 prev{};
  for (int i = 0; i <= 96; i++) {
    float t = i / 96.0f, a = t * 2 * kPi * 5, y = base + 0.55f + (H - base - 1.0f) * t, r = 2.72f * (1 - t * 0.92f);
    V3 p{std::cos(a) * r, y, std::sin(a) * r};
    if (i) m.paint(gold).glow(0.55f).beam(prev, p, 0.07f);
    prev = p;
  }
}

}  // namespace mf

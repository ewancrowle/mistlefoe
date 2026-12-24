// Fills the registry with the village and draws the registry each frame.
#include "game/game.h"
#include "gfx/models.h"

namespace mf {

namespace {
const Rgb kLamp = hex(0xffc27a), kFire = hex(0xff9a55), kWindow = hex(0xffb860);

template <class F>
MeshId make(Renderer& r, F build, uint32_t seed = 1) {
  MeshBuilder m(seed);
  build(m);
  return r.addMesh(m);
}
}  // namespace

void Game::buildScene() {
  auto& data = gameData();
  for (size_t i = 0; i < data.props.size(); i++) propMesh_.push_back(make(renderer_, [&](MeshBuilder& m) { buildProp(m, data.props[i].id); }, uint32_t(i + 3)));
  player_ = make(renderer_, buildPlayer);
  hat_ = make(renderer_, buildSeekerHat);
  snowball_ = make(renderer_, buildSnowball);
  spark_ = make(renderer_, buildSpark);
  note_ = make(renderer_, buildNote);
  star_ = make(renderer_, buildStar);
  ring_ = make(renderer_, [](MeshBuilder& m) {
    m.paint(pal::gold).tint(1).glow(1);
    for (int i = 0; i < 20; i++) {
      float a = 2 * kPi * i / 20, b = 2 * kPi * (i + 0.6f) / 20;
      m.beam({std::cos(a), 0.05f, std::sin(a)}, {std::cos(b), 0.05f, std::sin(b)}, 0.09f);
    }
  });

  auto place = [&](MeshId mesh, V3 pos, float yaw, float scale, float seeThrough) {
    auto e = reg_.create();
    reg_.emplace<Transform>(e, pos, yaw, scale);
    reg_.emplace<Model>(e, mesh, seeThrough);
    return e;
  };
  auto lamp = [&](V3 pos, float yaw, V3 offset, float radius, Rgb c) {
    auto e = reg_.create();
    reg_.emplace<Transform>(e, pos, yaw);
    reg_.emplace<LightSource>(e, offset, radius, c);
  };

  renderer_.setGround(village_);

  for (auto& b : village_.buildings) {
    V3 at{b.x, 0, b.z};
    place(make(renderer_, [&](MeshBuilder& m) { buildBuilding(m, b); }), at, b.yaw, 1, 1);
    float front = b.d * 0.5f;
    lamp(at, b.yaw, {b.w * 0.2f, 2.3f, front + 1.6f}, 6.5f, kWindow);
    if (b.kind == "smithy") lamp(at, b.yaw, {b.w * 0.5f - 1.5f, 1.2f, front + 1.2f}, 6, kFire);
    if (b.kind == "tavern") lamp(at, b.yaw, {0, 4.3f, front + 1.4f}, 7.5f, kWindow);
    if (b.kind == "windmill") {
      auto e = reg_.create();
      reg_.emplace<Transform>(e, at + rotateY({0, 7.6f, 2.5f}, b.yaw), b.yaw);
      auto& spin = reg_.emplace<Spinner>(e, 0.45f);
      for (int i = 0; i < 16; i++)
        spin.frames.push_back(make(renderer_, [&](MeshBuilder& m) {
          m.tiltZ(i * kPi / 32);
          buildWindmillSails(m);
        }));
    } else if (b.kind != "chapel" && b.kind != "barn") {
      // Chimney smoke, from the same spot buildings.cpp puts the stack.
      float top = b.w - 0.3f + (b.floors - 1) * 0.42f, dep = b.d - 0.3f + (b.floors - 1) * 0.42f;
      float rise = top * (b.wall == "stone" ? 0.62f : 0.56f), y = b.floors * 2.45f + rise * 1.25f + 0.3f;
      auto e = reg_.create();
      reg_.emplace<Transform>(e, at + rotateY({top * 0.24f, y, -dep * 0.24f}, b.yaw));
      reg_.emplace<Smoke>(e, float(b.seed % 7) * 0.1f);
    }
    Rng rng(b.seed * 7);
    for (int i = 0; i < 7; i++) {  // drifts against the walls
      float w = rng.range(1.2f, 2.8f), h = rng.range(0.16f, 0.36f);
      bool side = rng.chance(0.5f);
      float s = rng.chance(0.5f) ? 1.0f : -1.0f;
      V3 p = side ? V3{s * (b.w * 0.5f + 0.12f), 0, rng.range(-0.45f, 0.45f) * b.d} : V3{rng.range(-0.45f, 0.45f) * b.w, 0, s * (b.d * 0.5f + 0.12f)};
      if (!side && s > 0 && std::fabs(p.x) < 2) continue;
      place(make(renderer_, [&](MeshBuilder& m) { buildSnowBank(m, side ? 1.0f : w, side ? w : 1.0f, h); }), at + rotateY(p, b.yaw), b.yaw, 1, 0);
    }
  }

  place(make(renderer_, buildVillageTree), {}, 0, 1, 1);
  place(star_, {0, 9.75f, 0}, kPi / 4, 0.62f, 1);
  lamp({}, 0, {0, 3.0f, 0}, 11, hex(0xffb070));
  lamp({}, 0, {2.6f, 6.0f, 2.6f}, 8, hex(0xffd08a));
  MeshId stall[2] = {make(renderer_, [](MeshBuilder& m) { buildStall(m, 0, 11); }), make(renderer_, [](MeshBuilder& m) { buildStall(m, 1, 23); })};
  for (auto& s : village_.stalls) {
    place(stall[s.color], {s.x, 0, s.z}, s.yaw, 1, 1);
    lamp({s.x, 0, s.z}, s.yaw, {0, 1.7f, 1.2f}, 4.5f, kLamp);
  }
  place(make(renderer_, buildWell), {village_.wellX, 0, village_.wellZ}, 0.4f, 1, 1);
  uint32_t seed = 40;
  for (auto& f : village_.fences) place(make(renderer_, [&](MeshBuilder& m) { buildFence(m, f, seed++); }), {}, 0, 1, 0);
  for (auto& g : village_.garlands) place(make(renderer_, [&](MeshBuilder& m) { buildGarland(m, g, seed++); }), {}, 0, 1, 1);

  MeshId tree[4];
  for (int i = 0; i < 4; i++) tree[i] = make(renderer_, [&](MeshBuilder& m) { buildTree(m, i); }, uint32_t(i + 9));
  for (auto& t : village_.trees) place(tree[t.variant], {t.x, 0, t.z}, t.yaw, t.scale, 1);

  const int lamppost = data.propId("lamppost"), lantern = data.propId("lantern");
  for (size_t i = 0; i < village_.props.size(); i++) {
    auto& p = village_.props[i];
    auto e = place(propMesh_[p.kind], {p.x, 0, p.z}, p.yaw, 1, 0);
    reg_.emplace<PropRef>(e, int(i));
    if (p.kind == lamppost) lamp({p.x, 0, p.z}, 0, {0, 2.75f, 0}, 7.0f, kLamp);
    if (p.kind == lantern) lamp({p.x, 0, p.z}, 0, {0, 0.45f, 0}, 3.6f, kLamp);
  }

  MeshId tuft[4];
  for (int i = 0; i < 4; i++) tuft[i] = make(renderer_, [&](MeshBuilder& m) { buildGrassTuft(m, i % 2); }, uint32_t(i + 31));
  Rng rng(99);
  for (int patch = 0; patch < 120; patch++) {
    float cx = rng.range(-46, 46), cz = rng.range(-46, 46);
    int kind = rng.below(4), n = 4 + rng.below(9);
    for (int i = 0; i < n; i++) {
      float x = cx + rng.range(-1.7f, 1.7f), z = cz + rng.range(-1.7f, 1.7f);
      if (x * x + z * z < 125 || village_.blocked(clamp(x, -35, 35), 0, clamp(z, -35, 35), 0.25f) || village_.onIce(x, z)) continue;
      bool road = false;
      for (auto& p : village_.paths)
        for (size_t k = 0; k + 1 < p.points.size(); k++) {
          V2 a = p.points[k], b = p.points[k + 1];
          float dx = b.x - a.x, dz = b.y - a.y, t = clamp(((x - a.x) * dx + (z - a.y) * dz) / (dx * dx + dz * dz), 0, 1);
          road |= std::hypot(x - a.x - dx * t, z - a.y - dz * t) < p.width * 0.5f + 0.1f;
        }
      if (!road) place(tuft[kind], {x, 0, z}, rng.range(0, 6), rng.range(0.8f, 1.3f), 0);
    }
  }
}

void Game::burst(V3 at, int n, Rgb c, float speed, float size, float ttl, float gravity, float glow) {
  static Rng rng(5);
  for (int i = 0; i < n; i++) {
    auto e = reg_.create();
    V3 d = normalize({rng.range(-1, 1), rng.range(-0.2f, 1.2f), rng.range(-1, 1)});
    reg_.emplace<Transform>(e, at, rng.range(0, 6));
    reg_.emplace<Velocity>(e, d * speed * rng.range(0.4f, 1.1f), gravity, 1.5f);
    reg_.emplace<Particle>(e, 0.0f, ttl * rng.range(0.6f, 1.2f), size * rng.range(0.6f, 1.3f), c, glow, rng.range(-6, 6));
  }
}

void Game::spawnText(V3 at, const std::string& s, Rgb c) {
  auto e = reg_.create();
  reg_.emplace<Transform>(e, at);
  reg_.emplace<FloatText>(e, s, c);
}

float Game::frostAt(V3 p) const {
  float k = 0;
  for (auto& f : frost_)
    if (std::hypot(p.x - f.at.x, p.z - f.at.z) < f.radius) k = std::max(k, clamp(f.left * 2, 0, 1));
  return k;
}

void Game::drawShape(int prop, V3 pos, float yaw, float stretch, float lean, float flash, float frost) {
  Instance i{pos, 1, yaw, stretch, lean};
  i.flash = flash, i.frost = frost;
  renderer_.draw(propMesh_[prop], i);
  auto& id = gameData().props[prop].id;
  if (id == "lamppost") renderer_.light({pos + V3{0, 2.75f, 0}, 7.0f, kLamp});
  if (id == "lantern") renderer_.light({pos + V3{0, 0.45f, 0}, 3.6f, kLamp});
}

void Game::drawBody(const NetBody& b, Avatar& a, V3 pos, float yaw, const PlayerInfo* who) {
  float step = std::sin(a.walk), air = std::fabs(step) * 0.08f * std::min(1.0f, a.speed / 3);
  float pop = a.pop > 0 ? std::sin(a.pop * kPi * 3) * a.pop * 0.35f : 0;
  float frost = std::max(frostAt(pos), b.flags & (Frozen | Chilled) ? 1.0f : 0.0f);
  float flash = a.hurt > 0 ? a.hurt : 0;
  // A still hider must look exactly like the real thing.
  bool seekerView = seeking() && net_.phase == Phase::Hunt;
  if (b.prop >= 0) {
    drawShape(b.prop, pos + V3{0, air, 0}, yaw, 1 + pop, step * 0.07f * std::min(1.0f, a.speed / 3), flash, seekerView ? frostAt(pos) : frost);
    return;
  }
  Instance i{pos + V3{0, air, 0}, 1, yaw, 1 + pop - air * 0.8f, std::min(a.speed, 6.0f) * 0.022f};
  i.tint = playerColor(who ? who->color : 0);
  i.frost = frost, i.flash = flash;
  renderer_.draw(player_, i);
  if (who && who->role == Role::Seeker) {
    renderer_.draw(hat_, i);
    renderer_.light({pos + V3{0, 1.6f, 0}, 5, hex(0xffd9a8)});
  }
  if (b.flags & Stunned)
    for (int k = 0; k < 4; k++) {
      float t = float(now_) * 4 + k * kPi / 2;
      Instance s{pos + V3{std::cos(t) * 0.42f, 1.65f, std::sin(t) * 0.42f}, 0.13f, t};
      renderer_.draw(star_, s);
    }
}

void Game::drawScene(float dt) {
  // --- the village itself
  // Instances only yaw, so the sails turn by stepping through prebuilt frames.
  // Four blades repeat every quarter turn.
  reg_.view<Transform, Spinner>().each([&](Transform& t, Spinner& s) {
    s.angle = std::fmod(s.angle + s.speed * dt, kPi / 2);
    size_t f = size_t(s.angle / (kPi / 2) * float(s.frames.size())) % s.frames.size();
    Instance i{t.pos, 1, t.yaw};
    i.seeThrough = 1;
    renderer_.draw(s.frames[f], i);
  });
  const float pulse = 0.5f + 0.5f * std::sin(float(now_) * 7);
  reg_.view<Transform, Model>().each([&](entt::entity e, Transform& t, Model& m) {
    Instance i{t.pos, t.scale, t.yaw};
    i.seeThrough = m.seeThrough;
    if (auto* p = reg_.try_get<PropRef>(e)) {
      if (target_.any && target_.prop == p->index) i.flash = 0.10f + 0.12f * pulse;
      i.frost = frostAt(t.pos);
    }
    renderer_.draw(m.mesh, i);
  });
  reg_.view<Transform, LightSource>().each([&](Transform& t, LightSource& l) {
    float flicker = 0.94f + 0.06f * std::sin(float(now_) * 9 + t.pos.x * 3 + t.pos.z);
    renderer_.light({t.pos + rotateY(l.offset, t.yaw), l.radius, l.color * flicker});
  });

  // --- players
  if (net_.inRoom()) {
    reg_.view<NetBody, Avatar, Transform>().each([&](NetBody& b, Avatar& a, Transform& t) {
      drawBody(b, a, t.pos, t.yaw, net_.find(b.id));
    });
    reg_.view<Decoy, Transform>().each([&](Decoy& d, Transform& t) { drawShape(d.prop, t.pos, t.yaw, 1 + d.pop * 0.2f, 0, 0, frostAt(t.pos)); });
  } else {
    // The menu's stand-in wears the chosen colour.
    float hop = std::max(0.0f, std::sin(float(now_) * 3.2f)) * 0.16f;
    Instance i{{4.9f, hop, -1.7f}, 1.2f, kPi / 4 + std::sin(float(now_) * 0.7f) * 0.5f, 1 + hop * 0.3f};
    i.tint = playerColor(color_);
    renderer_.draw(player_, i);
  }

  // --- short-lived things
  reg_.view<Transform, Particle>().each([&](Transform& t, Particle& p) {
    float k = p.life / p.ttl;
    Instance i{t.pos, p.size * (1 + p.grow * k), t.yaw};
    i.tint = p.color, i.glow = p.glow;
    i.opacity = p.grow > 0 ? (1 - k) * 0.7f : clamp((1 - k) * 3, 0, 1);
    renderer_.draw(spark_, i);
  });
  reg_.view<Projectile>().each([&](Projectile& p) {
    float k = clamp(p.t / p.dur, 0, 1);
    V3 at = lerp(p.from, p.to, k) + V3{0, std::sin(k * kPi) * 0.35f, 0};
    renderer_.draw(snowball_, {at, 0.13f});
  });
  reg_.view<Transform, Ping>().each([&](Transform& t, Ping& p) {
    float w = std::fmod(p.life * 1.2f, 1.0f);
    const float r = gameData().radarRing;
    for (float s : {r, r * w}) {
      Instance i{t.pos, s, p.life};
      i.tint = theme::gold.c;
      i.opacity = clamp((p.ttl - p.life) * 1.5f, 0, 1) * (s < r ? 1 - w * 0.6f : 1);
      renderer_.draw(ring_, i);
    }
  });

  // Snowfall wraps around the camera, so it never needs entities.
  V3 c = cam_.target;
  for (int i = 0; i < 330; i++) {
    float a = i * 12.9898f, b = i * 78.233f, s = i * 37.719f;
    a -= std::floor(a), b -= std::floor(b), s -= std::floor(s);
    float fx = i * 0.618034f - std::floor(i * 0.618034f), fz = i * 0.754877f - std::floor(i * 0.754877f);
    float fall = 0.9f + s * 0.8f, t = float(now_);
    float x = fx * 44 + std::sin(t * 0.7f + i) * 0.7f + t * 0.5f, z = fz * 44 + std::cos(t * 0.6f + i * 2) * 0.7f;
    float y = 11 - std::fmod(b * 11 + t * fall, 11.0f);
    x = c.x - 22 + std::fmod(std::fmod(x - c.x, 44.0f) + 44, 44.0f);
    z = c.z - 22 + std::fmod(std::fmod(z - c.z, 44.0f) + 44, 44.0f);
    Instance f{{x, y, z}, 0.045f + 0.03f * a, float(i)};
    f.tint = {1, 1, 1}, f.glow = 0.55f;
    renderer_.draw(spark_, f);
  }
}

}  // namespace mf

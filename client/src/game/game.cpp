// Rules on the client side: input, prediction, and reactions to the server.
#include "game/game.h"

#include "gfx/models.h"

namespace mf {

using nlohmann::json;

Rgb playerColor(int i) {
  static const Rgb c[kColors] = {hex(0xd8453f), hex(0x3f9a5c), hex(0x4f7fe0), hex(0xf0b440), hex(0xa75fd0),
                                 hex(0xf08a4a), hex(0x3fb8b0), hex(0xf07aa8), hex(0xe8e0d0), hex(0x6a5f86)};
  return c[((i % kColors) + kColors) % kColors];
}

Game::Game(Platform& p) : platform_(p), village_(Village::load()), net_(p) {}

bool Game::init() {
  int w, h;
  platform_.framebufferSize(w, h);
  if (!renderer_.init(platform_.windowHandle(), platform_.displayHandle(), platform_.contextHandle(), w, h)) return false;
  ui_.init(renderer_);
  ui_.onClick = [this] { audio_.play(Sfx::Click); };
  ui_.platform = &platform_;
  buildScene();

  auto number = [&](const char* key, int def, int lo, int hi) {
    std::string s = platform_.load(key);
    return s.empty() ? def : std::clamp(std::atoi(s.c_str()), lo, hi);
  };
  token_ = platform_.load("token");
  if (token_.size() < 16) platform_.save("token", token_ = platform_.randomToken());
  name_ = platform_.load("name");
  if (name_.empty()) name_ = "Guest" + std::to_string(100 + std::hash<std::string>()(token_) % 900);
  color_ = number("color", int(std::hash<std::string>()(token_) % kColors), 0, kColors - 1);
  volume_ = number("volume", 8, 0, 10);
  music_ = number("music", 5, 0, 10);
  pixel_ = number("pixel", 0, 0, 6);
  audio_.setVolume(volume_ / 10.0f, music_ / 10.0f);
  renderer_.setPixelSize(pixel_);
  invite_ = platform_.launchRoom();
  if (!invite_.empty()) screen_ = Screen::Join, codeField_ = invite_, ui_.focus("code");

  bindNetwork();
  net_.identify(token_, name_, color_);
  return true;
}

void Game::saveSettings() {
  platform_.save("name", name_);
  platform_.save("color", std::to_string(color_));
  platform_.save("volume", std::to_string(volume_));
  platform_.save("music", std::to_string(music_));
  platform_.save("pixel", std::to_string(pixel_));
  audio_.setVolume(volume_ / 10.0f, music_ / 10.0f);
  renderer_.setPixelSize(pixel_);
}

void Game::toast(const std::string& s, Color c) { toast_ = s, toastColor_ = c, toastAge_ = 0; }

void Game::feed(const std::string& s, Color c) {
  feed_.push_back({s, c});
  if (feed_.size() > 6) feed_.erase(feed_.begin());
}

int Game::ownProp() const {
  int p = -1;
  reg_.view<const NetBody>().each([&](const NetBody& b) {
    if (b.id == net_.selfId) p = b.prop;
  });
  return p;
}

V3 Game::bodyPosition(int id) const {
  V3 p = me_.pos;
  reg_.view<const NetBody, const Transform>().each([&](const NetBody& b, const Transform& t) {
    if (b.id == id) p = t.pos;
  });
  return p;
}

void Game::idle(float dt) {
  now_ = platform_.seconds();
  net_.update(dt);
}

void Game::invite(const std::string& code) {
  invite_ = codeField_ = code;
  if (net_.inRoom()) invited_ = true, leaveRoom();
  else screen_ = Screen::Join;
}

void Game::leaveRoom() {
  net_.send({{"t", "leave"}});
  paused_ = false;
}

// --- messages from the server --------------------------------------------------

void Game::bindNetwork() {
  net_.onJoined = [this] {
    reg_.view<NetBody>().each([this](entt::entity e, NetBody&) { reg_.destroy(e); });
    chat_.clear();
    feed_.clear();
    me_ = {};
    me_.pos = {4, 0, 1};
    paused_ = shopOpen_ = taunting_ = chatting_ = settingsOpen_ = howOpen_ = peopleOpen_ = false;
    lastPhase_ = Phase::Lobby;
    camYawTarget_ = kPi / 4;
    ui_.focus(nullptr);
    audio_.play(Sfx::Start);
  };
  net_.onLeft = [this] {
    std::vector<entt::entity> gone;
    for (auto e : reg_.view<NetBody>()) gone.push_back(e);
    for (auto e : reg_.view<Decoy>()) gone.push_back(e);
    for (auto e : reg_.view<Ping>()) gone.push_back(e);
    reg_.destroy(gone.begin(), gone.end());
    paused_ = shopOpen_ = taunting_ = chatting_ = settingsOpen_ = howOpen_ = peopleOpen_ = false;
    screen_ = invited_ ? Screen::Join : Screen::Title;
    invited_ = false;
    frost_.clear();
    camYawTarget_ = kPi / 4;
  };
  net_.onError = [this](const std::string& s) {
    toast(s, theme::cream);
    audio_.play(Sfx::Deny);
  };
  net_.onChat = [this](const std::string& from, int color, const std::string& text, bool team) {
    chat_.push_back({from, text, color, team});
    if (chat_.size() > 40) chat_.erase(chat_.begin());
  };
  net_.onFix = [this](V3 p, bool hard) {
    me_.pos = p;
    if (hard) me_.vy = 0, cam_.target = p;
  };
  net_.onSnapshot = [this](const std::vector<SnapRow>& r) { applySnapshot(r); };
  net_.onDecoys = [this](const std::vector<DecoyRow>& rows) {
    std::vector<entt::entity> gone;
    reg_.view<Decoy>().each([&](entt::entity e, Decoy& d) {
      for (auto& r : rows)
        if (r.id == d.id) return;
      gone.push_back(e);
    });
    reg_.destroy(gone.begin(), gone.end());
    for (auto& r : rows) {
      bool known = false;
      reg_.view<Decoy>().each([&](Decoy& d) { known |= d.id == r.id; });
      if (known) continue;
      auto e = reg_.create();
      reg_.emplace<Decoy>(e, r.id, r.prop);
      reg_.emplace<Transform>(e, r.pos, r.yaw);
    }
  };
  net_.onPhase = [this] {
    Phase p = net_.phase;
    if (p == lastPhase_) return;
    lastPhase_ = p;
    taunting_ = false;
    self_ = net_.self();
    switch (p) {
      case Phase::Lobby: frost_.clear(); break;
      case Phase::Countdown: audio_.play(Sfx::Start); break;
      case Phase::Hiding:
        shopOpen_ = false;
        audio_.play(Sfx::Bell, 0.7f);
        seekTab_ = seeking();
        if (hiding()) toast("Hide! Become a prop", {0x7fd08f});
        break;
      case Phase::Hunt:
        shopOpen_ = false;
        audio_.play(Sfx::Bell);
        toast(seeking() ? "Go find them!" : "The seekers are out", seeking() ? theme::gold : Color(0xff8a80));
        break;
      case Phase::Results: {
        toastAge_ = 9;  // the results panel says it all
        bool won = (net_.winner == "hiders") == hiding();
        audio_.play(won ? Sfx::Win : Sfx::Lose);
        break;
      }
    }
  };
  net_.onEvent = [this](const json& e) { handleEvent(e); };
}

void Game::applySnapshot(const std::vector<SnapRow>& rows) {
  std::vector<entt::entity> gone;
  reg_.view<NetBody>().each([&](entt::entity e, NetBody& b) {
    for (auto& r : rows)
      if (r.id == b.id) return;
    gone.push_back(e);
  });
  reg_.destroy(gone.begin(), gone.end());
  double at = platform_.seconds();
  for (auto& r : rows) {
    NetBody* body = nullptr;
    reg_.view<NetBody>().each([&](NetBody& b) {
      if (b.id == r.id) body = &b;
    });
    if (!body) {
      auto e = reg_.create();
      reg_.emplace<Transform>(e, r.pos, r.yaw);
      reg_.emplace<Avatar>(e, r.pos);
      body = &reg_.emplace<NetBody>(e, r.id);
    }
    // A jump further than anyone can run is a respawn: do not glide there.
    if (!body->samples.empty() && length(r.pos - body->samples.back().pos) > 3) body->samples.clear();
    body->samples.push_back({at, r.pos, r.yaw});
    if (body->samples.size() > 12) body->samples.pop_front();
    body->prop = r.prop;
    body->flags = r.flags;
  }
}

void Game::handleEvent(const json& e) {
  const std::string k = e["e"];
  // A tab in the background keeps receiving; skip the fireworks until it is back.
  const bool stale = platform_.seconds() - lastFrame_ > 1.0;
  auto at = [&] { return V3{e["x"], e["y"], e["z"]}; };
  auto avatar = [&](int id) -> Avatar* {
    Avatar* out = nullptr;
    reg_.view<NetBody, Avatar>().each([&](NetBody& b, Avatar& a) {
      if (b.id == id) out = &a;
    });
    return out;
  };

  if (k == "coins") {
    int n = e["n"];
    std::string why = e["why"];
    coinPulse_ = 1;
    if (stale) return;
    if (why.empty()) return;
    feed("+" + std::to_string(n) + "  " + why, theme::gold);
    spawnText(me_.pos + V3{0, 1.9f, 0}, "+" + std::to_string(n), theme::gold.c);
    audio_.play(Sfx::Coin, 0.8f);
    return;
  }
  if (stale) return;

  if (k == "shot") {
    int id = e["id"], hit = e["h"];
    V3 a{e["a"][0], e["a"][1], e["a"][2]}, b{e["b"][0], e["b"][1], e["b"][2]};
    auto s = reg_.create();
    reg_.emplace<Projectile>(s, a, b, 0.0f, std::max(0.05f, length(b - a) / 38), hit);
    audio_.playAt(Sfx::Throw, a, 14);
    if (auto* av = avatar(id)) av->pop = 0.5f;
  } else if (k == "taunt") {
    int i = e["k"];
    auto& t = gameData().taunts[size_t(clamp(float(i), 0, float(gameData().taunts.size() - 1)))];
    V3 p = at();
    audio_.taunt(i, p, t.loud);
    if (auto* av = avatar(e["id"])) av->pop = 1;
    reg_.view<Decoy, Transform>().each([&](Decoy& d, Transform& q) {
      if (length(q.pos - p) < 0.1f) d.pop = 1;
    });
    if (t.id == "cracker") {
      for (int c = 0; c < 5; c++) burst(p + V3{0, 0.8f, 0}, 9, bulbColor(c), 5.5f, 0.1f, 1.5f, 6, 0.5f);
    } else if (t.id == "sneeze") {
      burst(p + V3{0, 0.7f, 0}, 10, pal::snow, 3, 0.09f, 0.6f, 5);
    }
    // Notes float up only within earshot, like the sound itself.
    if (std::hypot(p.x - me_.pos.x, p.z - me_.pos.z) < t.loud)
      for (int n = 0; n < 3; n++) {
        auto s = reg_.create();
        reg_.emplace<Transform>(s, p + V3{0.25f * (n - 1), 1.0f + n * 0.25f, 0});
        reg_.emplace<FloatText>(s, n == 1 ? "!" : "~", bulbColor(n + i));
      }
  } else if (k == "morph") {
    V3 p = at();
    burst(p + V3{0, 0.4f, 0}, 14, pal::snow, 2.6f, 0.13f, 0.5f, 2);
    audio_.playAt(Sfx::Morph, p, 8);
    if (auto* av = avatar(e["id"])) av->pop = 1;
    if (e["id"] == net_.selfId && int(e["k"]) >= 0) feed("You are now: " + gameData().props[size_t(e["k"])].name, theme::cream);
  } else if (k == "caught") {
    V3 p = at();
    burst(p + V3{0, 0.5f, 0}, 30, pal::snow, 5, 0.15f, 0.9f, 8);
    audio_.playAt(Sfx::Pop, p, 30);
    feed(std::string(e["hunter"]) + " caught " + std::string(e["who"]), theme::cream);
    if (e["id"] == net_.selfId) toast("Caught! Help find the rest", {0xff8a80}), shake_ = 0.6f;
    else if (e["by"] == net_.selfId) toast("Got " + std::string(e["who"]) + "!", theme::gold);
  } else if (k == "pop") {
    burst(at() + V3{0, 0.4f, 0}, 22, theme::gold.c, 4, 0.11f, 0.8f, 7, 0.4f);
    audio_.playAt(Sfx::Pop, at(), 20);
  } else if (k == "chilled") {
    V3 p = bodyPosition(e["id"]);
    audio_.playAt(Sfx::Freeze, p, 14);
    burst(p + V3{0, 0.9f, 0}, 16, theme::frost.c, 2.5f, 0.1f, 0.8f, 3);
    if (e["id"] == net_.selfId) toast("Too cold! Thawing out", theme::frost);
  } else if (k == "bell") {
    audio_.play(Sfx::Bell, 0.8f);
    feed("The bell rings. Every hider jingles!", theme::gold);
  } else if (k == "radar") {
    for (auto& p : e["pings"]) {
      auto s = reg_.create();
      reg_.emplace<Transform>(s, V3{p[0], 0, p[1]});
      reg_.emplace<Ping>(s);
    }
    size_t n = e["pings"].size();
    toast(n == 0 ? "Radar: nobody close" : n == 1 ? "Radar: someone is close" : "Radar: " + std::to_string(n) + " close by", theme::gold);
  } else if (k == "tool") {
    const std::string tool = e["tool"];
    float v = e["v"];
    V3 p = at();
    auto ring = [&](float r, Rgb c) { pulse_ = {p, 0, 1, c}, pulseMax_ = r; };
    if (tool == "radar") ring(v, theme::gold.c), audio_.playAt(Sfx::Radar, p, 24);
    if (tool == "freeze") {
      // Frost covers everything in range, real props too, so it hints without telling.
      ring(gameData().freezeRadius, theme::frost.c);
      frost_.push_back({p, gameData().freezeRadius, v});
      burst(p + V3{0, 0.8f, 0}, 40, theme::frost.c, 7, 0.11f, 0.9f, 3, 0.4f);
      audio_.playAt(Sfx::Freeze, p, 24);
    }
    if (tool == "stun") {
      ring(gameData().stunRadius, {1, 1, 1});
      burst(p + V3{0, 0.5f, 0}, 60, pal::snow, 8, 0.17f, 1.0f, 4);
      audio_.playAt(Sfx::Stun, p, 26);
      if (seeking() && std::hypot(p.x - me_.pos.x, p.z - me_.pos.z) < gameData().stunRadius) wash_ = 1, washColor_ = {1, 1, 1}, shake_ = 0.5f;
    }
    if (tool == "dash") burst(p + V3{0, 0.2f, 0}, 18, theme::red.c, 3, 0.11f, 0.7f, 4), audio_.playAt(Sfx::Dash, p, 9);
    if (tool == "cocoa") burst(p + V3{0, 1.2f, 0}, 12, hex(0xc98a5a), 1.6f, 0.1f, 0.9f, -1), audio_.playAt(Sfx::Cocoa, p, 10);
    if (tool == "decoy") burst(p + V3{0, 0.3f, 0}, 12, pal::snow, 2, 0.12f, 0.6f, 2), audio_.playAt(Sfx::Morph, p, 6);
  }
}

// --- pointer ---------------------------------------------------------------------

Game::Target Game::pick() const {
  V3 o, d;
  renderer_.pickRay(pointer_.x, pointer_.y, o, d);
  Target t;
  float best = -o.y / d.y;
  t.point = o + d * best;
  auto test = [&](V3 base, float r, float h, int prop) {
    float k;
    // A small margin makes little things easier to point at.
    if (!rayCylinder(o, d, base, r + 0.06f, h + 0.05f, k) || k >= best) return;
    best = k;
    t.prop = prop;
    t.any = prop >= 0;
    t.point = {base.x, base.y + std::min(h * 0.5f, 0.6f), base.z};
  };
  // Buildings are ignored: they dissolve near the player, so what lies behind counts.
  auto& kinds = gameData().props;
  for (size_t i = 0; i < village_.props.size(); i++) {
    auto& p = village_.props[i];
    test({p.x, 0, p.z}, kinds[p.kind].r, kinds[p.kind].h, int(i));
  }
  reg_.view<const NetBody, const Transform>().each([&](const NetBody& b, const Transform& q) {
    if (b.id == net_.selfId) return;
    if (b.prop >= 0) test(q.pos, kinds[b.prop].r, kinds[b.prop].h, -1);
    else test(q.pos, gameData().radius, gameData().height, -1);
  });
  reg_.view<const Decoy, const Transform>().each([&](const Decoy& b, const Transform& q) { test(q.pos, kinds[b.prop].r, kinds[b.prop].h, -1); });
  return t;
}

// --- own player --------------------------------------------------------------------

void Game::controls(float dt) {
  if (!in_.touch) pointer_ = {in_.mouseX, in_.mouseY, !ui_.mouseOver(), in_.mouseDown, in_.mousePressed};
  target_ = {};
  fireLeft_ = std::max(0.0f, fireLeft_ - dt);
  if (!net_.inRoom()) return;

  if (in_.wasPressed(Key::Escape)) {
    if (chatting_) chatting_ = false, ui_.focus(nullptr);
    else if (taunting_) taunting_ = false;
    else if (settingsOpen_ || howOpen_ || peopleOpen_) settingsOpen_ = howOpen_ = peopleOpen_ = false;
    else if (shopOpen_) shopOpen_ = false;
    else paused_ = !paused_;
  }
  if (net_.chat && in_.wasPressed(Key::Enter) && !paused_ && !chatting_) {
    chatting_ = true;
    chatField_.clear();
    ui_.focus("chat");
    in_.pressed[size_t(Key::Enter)] = false;
    in_.text.clear();
    return;
  }
  bool busy = chatting_ || ui_.typing() || paused_;
  if (!busy) {
    if (in_.wasPressed(Key::Q)) camYawTarget_ -= kPi / 4;
    if (in_.wasPressed(Key::E)) camYawTarget_ += kPi / 4;
  }
  walk(busy ? -dt : dt);
  if (busy || net_.phase == Phase::Results || blindfolded()) return;

  const bool lobby = !playing();
  const bool overUi = !pointer_.here;
  if (!overUi) target_ = pick();
  const bool mayMorph = hiding() || lobby;

  // Nearest prop in reach, for the key; the pointer picks an exact one.
  auto reach = [&](int i) {
    auto& p = village_.props[size_t(i)];
    return std::hypot(p.x - me_.pos.x, p.z - me_.pos.z);
  };
  if (!mayMorph || (target_.any && reach(target_.prop) > gameData().morphRange)) {
    if (in_.touch && hiding() && pointer_.pressed && target_.any) toast("Get closer to that first", theme::cream);
    target_.any = false;
  }
  if (mayMorph) {
    int choice = target_.any ? target_.prop : -1;
    const bool pointed = choice >= 0;
    if (!pointed) {
      float best = 1.8f;
      for (size_t i = 0; i < village_.props.size(); i++)
        if (float d = reach(int(i)); d < best) best = d, choice = int(i);
    }
    target_.prop = choice;
    target_.any = choice >= 0;
    bool click = pointer_.pressed && pointed && !overUi && !lobby;
    if ((in_.wasPressed(Key::F) || click) && choice >= 0) {
      net_.send({{"t", "morph"}, {"i", choice}});
      me_.propYaw = village_.props[size_t(choice)].yaw;
    }
    if (in_.wasPressed(Key::R) && ownProp() >= 0) me_.propYaw += kPi / 4;
    if (in_.wheel != 0 && ownProp() >= 0) me_.propYaw += in_.wheel > 0 ? kPi / 12 : -kPi / 12;
    if (in_.wasPressed(Key::Shift) && ownProp() >= 0) net_.send({{"t", "morph"}, {"i", -1}});
  }

  const bool armed = (seeking() && net_.phase == Phase::Hunt) || lobby;
  if (armed && pointer_.down && !overUi && fireLeft_ <= 0 && net_.me.stunned <= 0 && net_.me.chilled <= 0 && !(lobby && !pointer_.pressed)) {
    threw_ = true;
    V3 a = target_.point;
    net_.send({{"t", "fire"}, {"a", {a.x, std::max(a.y, 0.15f), a.z}}});
    int lvl = net_.upgrade("mittens");
    float faster = 0;
    for (auto& u : gameData().upgrades)
      if (u.id == "mittens" && lvl > 0) faster = u.value[lvl - 1];
    fireLeft_ = gameData().shotCooldown / (1 + faster / 100) + 0.02f;
  }

  static const Key digits[] = {Key::N1, Key::N2, Key::N3, Key::N4, Key::N5, Key::N6};
  if (in_.wasPressed(Key::T)) taunting_ = !taunting_;
  for (int i = 0; i < 6; i++) {
    if (!in_.wasPressed(digits[i])) continue;
    if (taunting_) {
      if (net_.me.taunt <= 0) net_.send({{"t", "taunt"}, {"k", i}});
      else audio_.play(Sfx::Deny);
      taunting_ = false;
    } else if (i < 3 && net_.phase == Phase::Hunt) {
      auto* u = gameData().tool(seeking(), i + 1);
      if (u && net_.upgrade(u->id) > 0 && net_.me.cooldown[i] <= 0) net_.send({{"t", "tool"}, {"s", i + 1}});
      else audio_.play(Sfx::Deny);
    }
  }
}

// A negative dt means physics only: no input while a menu is open.
void Game::walk(float dt) {
  bool input = dt > 0;
  dt = std::fabs(dt);
  auto& g = gameData();
  float speed = hiding() ? g.hiderSpeed : seeking() ? g.seekerSpeed : g.lobbySpeed;
  if (net_.me.boost > 0) speed *= g.boost;
  if (net_.me.frozen > 0 || net_.me.stunned > 0 || net_.me.chilled > 0 || blindfolded()) speed = 0;

  float x = 0, y = 0;
  if (input) {
    x = float(in_.isDown(Key::D) || in_.isDown(Key::Right)) - float(in_.isDown(Key::A) || in_.isDown(Key::Left));
    y = float(in_.isDown(Key::W) || in_.isDown(Key::Up)) - float(in_.isDown(Key::S) || in_.isDown(Key::Down));
  }
  if (input && stick_.on) {
    x = stick_.x, y = stick_.y;
    speed *= clamp(std::hypot(x, y), 0, 1);
    walked_ |= speed > 0;
  }
  V3 f = cam_.forward(), r = cam_.right();
  V3 dir = normalize({f.x, 0, f.z}) * y + r * x;
  float len = std::hypot(dir.x, dir.z);
  if (len > 0.01f && speed > 0) {
    dir = dir * (1 / len);
    me_.pos = village_.slide(me_.pos, dir.x * speed * dt, dir.z * speed * dt, g.radius);
    float want = std::atan2(dir.x, dir.z);
    me_.yaw += wrapAngle(want - me_.yaw) * (1 - std::exp(-14 * dt));
  }
  if (seeking() && net_.phase == Phase::Hunt && pointer_.here) {
    float want = std::atan2(target_.point.x - me_.pos.x, target_.point.z - me_.pos.z);
    if (target_.point.x != 0 || target_.point.z != 0) me_.yaw += wrapAngle(want - me_.yaw) * (1 - std::exp(-20 * dt));
  }

  if (input && me_.grounded && speed > 0 && in_.wasPressed(Key::Space)) me_.vy = g.jump, me_.grounded = false;
  me_.vy -= g.gravity * dt;
  me_.pos.y += me_.vy * dt;
  float floor = village_.support(me_.pos.x, me_.pos.z, g.radius * 0.8f, me_.pos.y - me_.vy * dt + 0.08f);
  if (me_.pos.y <= floor) me_.pos.y = floor, me_.vy = 0, me_.grounded = true;
  else if (me_.pos.y > floor + 0.05f) me_.grounded = false;

  me_.sinceSend += dt;
  if (me_.sinceSend >= 0.05f) {
    me_.sinceSend = std::fmod(me_.sinceSend, 0.05f);
    auto cut = [](float v) { return std::round(v * 1000) / 1000; };
    net_.send({{"t", "m"}, {"p", {cut(me_.pos.x), cut(me_.pos.y), cut(me_.pos.z), cut(ownProp() >= 0 ? me_.propYaw : me_.yaw)}}});
  }
}

void Game::updateCamera(float dt) {
  if (net_.inRoom()) {
    V3 want = me_.pos;
    // Lean towards the pointer a little, more so for seekers looking for shapes.
    if (in_.touch) {
      // No pointer to lean towards, so look a little ahead of the walk.
      V3 f = cam_.forward();
      if (stick_.on) want += cam_.right() * (stick_.x * 1.2f) + normalize({f.x, 0, f.z}) * (stick_.y * 1.2f);
    } else if (!paused_ && !ui_.mouseOver() && !blindfolded()) {
      float lead = seeking() ? 2.6f : 1.4f;
      float mx = in_.mouseX / std::max(1, renderer_.width()) - 0.5f, my = 0.5f - in_.mouseY / std::max(1, renderer_.height());
      V3 f = cam_.forward();
      want += cam_.right() * (mx * lead) + normalize({f.x, 0, f.z}) * (my * lead);
    }
    want.y = me_.pos.y * 0.5f + 0.6f;
    cam_.target = {approach(cam_.target.x, want.x, 9, dt), approach(cam_.target.y, want.y, 6, dt), approach(cam_.target.z, want.z, 9, dt)};
    cam_.height = approach(cam_.height, viewMetres(15.5f), 4, dt);
  } else {
    // The menu drifts gently around the plaza.
    float t = float(now_);
    V3 want{3.4f + std::sin(t * 0.09f) * 0.9f, 2.0f, 2.2f + std::cos(t * 0.07f) * 0.7f};
    cam_.target = lerp(want, cam_.target, std::exp(-2 * dt));
    cam_.height = approach(cam_.height, viewMetres(16.5f), in_.touch ? 9.0f : 2.0f, dt);
  }
  cam_.yaw += wrapAngle(camYawTarget_ - cam_.yaw) * (1 - std::exp(-9 * dt));

  float progress = net_.phaseTotal > 0 ? 1 - net_.phaseLeft / net_.phaseTotal : 0;
  float night = !net_.inRoom() ? 0.42f : net_.phase == Phase::Hiding ? 0.2f + 0.15f * progress : net_.phase == Phase::Hunt ? 0.35f + 0.6f * progress
                : net_.phase == Phase::Results ? 0.95f : 0.12f;
  night_ = approach(night_, night, 1.2f, dt);
}

void Game::updateEffects(float dt) {
  // Others are drawn a moment in the past, between two known positions.
  const double at = now_ - 0.11;
  reg_.view<NetBody, Avatar, Transform>().each([&](NetBody& b, Avatar& a, Transform& t) {
    if (b.id == net_.selfId) {
      t.pos = me_.pos;
      t.yaw = b.prop >= 0 ? me_.propYaw : me_.yaw;
    } else if (!b.samples.empty()) {
      auto& s = b.samples;
      while (s.size() > 2 && s[1].at <= at) s.pop_front();
      if (s.size() > 1 && s[0].at <= at) {
        float k = clamp(float((at - s[0].at) / std::max(0.001, s[1].at - s[0].at)), 0, 1);
        t.pos = lerp(s[0].pos, s[1].pos, k);
        t.yaw = s[0].yaw + wrapAngle(s[1].yaw - s[0].yaw) * k;
      } else {
        t.pos = s[0].pos, t.yaw = s[0].yaw;
      }
    }
    float v = std::hypot(t.pos.x - a.last.x, t.pos.z - a.last.z) / std::max(dt, 0.001f);
    a.last = t.pos;
    a.speed = approach(a.speed, std::min(v, 9.0f), 14, dt);
    if (a.speed < 0.05f) a.speed = 0;
    float before = a.walk;
    a.walk = a.speed > 0.2f ? a.walk + a.speed * dt * 2.6f : 0;
    if (int(before / kPi) != int(a.walk / kPi)) {
      audio_.playAt(Sfx::Step, t.pos, 7);
      if (t.pos.y < 0.05f && b.prop < 0) burst(t.pos + V3{0, 0.05f, 0}, 2, pal::snow, 1, 0.07f, 0.35f, 4);
    }
    if (b.flags & Boosted) burst(t.pos + V3{0, 0.25f, 0}, 1, bulbColor(int(now_ * 20)), 0.8f, 0.1f, 0.5f, 1, 0.5f);
    a.pop = std::max(0.0f, a.pop - dt * 2);
    a.hurt = std::max(0.0f, a.hurt - dt * 4);
  });

  std::vector<entt::entity> gone;
  reg_.view<Transform, Velocity>().each([&](Transform& t, Velocity& v) {
    v.v.y -= v.gravity * dt;
    v.v = v.v * std::exp(-v.drag * dt);
    t.pos += v.v * dt;
    if (t.pos.y < 0.03f && v.v.y < 0) t.pos.y = 0.03f, v.v = {};
  });
  reg_.view<Transform, Particle>().each([&](entt::entity e, Transform& t, Particle& p) {
    p.life += dt;
    t.yaw += p.spin * dt;
    if (p.life >= p.ttl) gone.push_back(e);
  });
  std::vector<Projectile> landed;
  reg_.view<Projectile>().each([&](entt::entity e, Projectile& p) {
    p.t += dt;
    if (p.t >= p.dur) landed.push_back(p), gone.push_back(e);
  });
  reg_.view<Transform, FloatText>().each([&](entt::entity e, Transform& t, FloatText& f) {
    f.life += dt;
    t.pos.y += dt * 0.9f;
    if (f.life >= f.ttl) gone.push_back(e);
  });
  reg_.view<Ping>().each([&](entt::entity e, Ping& p) {
    p.life += dt;
    if (p.life >= p.ttl) gone.push_back(e);
  });
  reg_.view<Decoy>().each([&](Decoy& d) { d.pop = std::max(0.0f, d.pop - dt * 2); });
  std::vector<V3> puffs;
  reg_.view<Transform, Smoke>().each([&](Transform& t, Smoke& s) {
    s.next -= dt;
    if (s.next <= 0) s.next = 0.42f, puffs.push_back(t.pos);
  });
  reg_.destroy(gone.begin(), gone.end());
  for (V3 p : puffs) {
    if (std::hypot(p.x - cam_.target.x, p.z - cam_.target.z) > 24) continue;
    auto e = reg_.create();
    reg_.emplace<Transform>(e, p, float(now_));
    reg_.emplace<Velocity>(e, V3{0.35f, 0.75f, 0.1f});
    reg_.emplace<Particle>(e, 0.0f, 3.4f, 0.26f, mix(hex(0xd9d4e4), hex(0x9a94b8), night_), 0.0f, 0.4f, 2.2f);
  }
  for (auto& p : landed) {
    burst(p.to, 10, pal::snow, 2.6f, 0.1f, 0.5f, 7);
    audio_.playAt(Sfx::Splat, p.to, 15);
    if (p.hit == 2) {
      // Only a real hit draws sparks: the seeker's one honest clue.
      burst(p.to, 12, theme::red.c, 3.4f, 0.09f, 0.6f, 7, 0.4f);
      audio_.playAt(Sfx::Hurt, p.to, 18);
      reg_.view<NetBody, Avatar, Transform>().each([&](NetBody& b, Avatar& a, Transform& t) {
        if (length(t.pos - p.to) > 1.8f) return;
        a.hurt = 0.7f;
        if (b.id == net_.selfId) shake_ = 0.35f;
      });
    }
  }

  for (auto& f : frost_) f.left -= dt;
  std::erase_if(frost_, [](const FrostField& f) { return f.left <= 0; });
  if (pulse_.strength > 0) {
    pulse_.radius += dt * pulseMax_ * 1.7f;
    if (pulse_.radius > pulseMax_) pulse_.strength = std::max(0.0f, pulse_.strength - dt * 3), pulse_.radius = pulseMax_;
  }
  shake_ = std::max(0.0f, shake_ - dt * 1.6f);
  if (net_.me.stunned <= 0) wash_ = std::max(0.0f, wash_ - dt * 1.2f);
  coinPulse_ = std::max(0.0f, coinPulse_ - dt * 2);
  toastAge_ += dt;
  copied_ = std::max(0.0f, copied_ - dt);
  for (auto& f : feed_) f.age += dt;
  std::erase_if(feed_, [](const FeedLine& f) { return f.age > 6; });
  for (auto& c : chat_) c.age += dt;

  // Ticking clock for the last seconds of a phase.
  int left = int(std::ceil(net_.phaseLeft));
  if (net_.inRoom() && left != lastTick_ && left > 0 && left <= (net_.phase == Phase::Hunt ? 10 : 5) && net_.phase != Phase::Lobby && net_.phase != Phase::Results)
    audio_.play(Sfx::Tick);
  lastTick_ = left;
}

void Game::frame(float dt, const Input& in) {
  dt = clamp(dt, 0.0001f, 0.1f);
  now_ = lastFrame_ = platform_.seconds();
  in_ = in;
  int w, h;
  platform_.framebufferSize(w, h);
  if (w < 16 || h < 16) return;
  if (in_.touch) renderer_.setRows(viewMetres(360));
  renderer_.resize(platform_.windowHandle(), w, h);
  if (platform_.audioAllowed()) audio_.start();

  net_.update(dt);
  self_ = net_.self();

  if (in_.touch) {
    readTouch();
    readPad(dt);
    if (awake_ != net_.inRoom()) platform_.keepAwake(awake_ = net_.inRoom());
  }
  // The interface is laid out first so the world knows when the pointer is taken.
  ui_.begin(in_, w, h, dt);
  drawUi(dt);
  if (in_.touch) platform_.finishFields(!ui_.typing());
  controls(dt);
  updateEffects(dt);
  updateCamera(dt);
  audio_.setListener(net_.inRoom() ? me_.pos : V3{3, 0, 3}, cam_.right());
  audio_.setMusic(!net_.inRoom() || net_.phase == Phase::Lobby || net_.phase == Phase::Results);

  FrameParams f;
  f.camera = cam_;
  if (shake_ > 0) {
    float t = float(now_) * 60;
    f.camera.target += cam_.right() * (std::sin(t) * shake_ * 0.18f) + cam_.up() * (std::cos(t * 1.3f) * shake_ * 0.14f);
  }
  f.time = float(std::fmod(now_, 3600.0));
  f.night = night_;
  f.focus = net_.inRoom() ? me_.pos : V3{4.9f, 0, -1.7f};
  f.focusRadius = net_.inRoom() ? 2.3f : 0;
  f.pulse = pulse_;
  if (blindfolded()) {
    f.wash = theme::ink.c, f.washAmount = 0.9f;
  } else if (wash_ > 0) {
    f.wash = washColor_, f.washAmount = clamp(wash_, 0, 1) * 0.94f;
  } else if (net_.inRoom() && (net_.me.frozen > 0 || net_.me.chilled > 0)) {
    f.wash = theme::frost.c, f.washAmount = 0.22f;
  }
  if (net_.inRoom() && net_.phase == Phase::Results) f.saturation = 0.85f;
  renderer_.begin(f);
  drawScene(dt);
  renderer_.end(ui_.vertices(), ui_.indices());
}

}  // namespace mf

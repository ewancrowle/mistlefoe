// Menus and the in-game display.
#include "game/game.h"

namespace mf {

using namespace theme;

namespace {
std::string clockText(float s) {
  int t = std::max(0, int(std::ceil(s)));
  std::string sec = std::to_string(t % 60);
  return std::to_string(t / 60) + ":" + (sec.size() < 2 ? "0" + sec : sec);
}
std::string phaseName(const std::string& p) {
  if (p == "hiding" || p == "hunt") return "Mid-round";
  if (p == "results") return "Finishing";
  return "In the lobby";
}
}  // namespace

void Game::drawUi(float dt) {
  if (shownCoins_ < 0 || std::abs(shownCoins_ - net_.coins) > 200) shownCoins_ = net_.coins;
  if (shownCoins_ != net_.coins) shownCoins_ += net_.coins > shownCoins_ ? 1 : -std::min(3, shownCoins_ - net_.coins);

  if (ui_.touch()) {
    net_.inRoom() ? touchHud(dt) : touchMenus();
  } else if (net_.inRoom()) {
    hud(dt);
  } else {
    switch (screen_) {
      case Screen::Title: titleScreen(); break;
      case Screen::Browse: browseScreen(); break;
      case Screen::Create: createScreen(); break;
      case Screen::Join: joinScreen(); break;
      case Screen::HowTo: howToScreen(); break;
      case Screen::Settings: settingsScreen(); break;
      case Screen::Shop: {
        float x = std::floor((ui_.width() - 600) * 0.5f), y = std::max(56.0f, std::floor((ui_.height() - 380) * 0.5f));
        shopPanel(x, y);
        if (backButton(x, y + 350)) screen_ = Screen::Title;
        break;
      }
    }
    coinCounter(float(ui_.width() - 16), 16);
    if (screen_ != Screen::Title && in_.wasPressed(Key::Escape)) screen_ = Screen::Title, ui_.focus(nullptr);
    if (!net_.online()) {
      float w = 236, x = std::floor((ui_.width() - w) * 0.5f);
      ui_.panel(x, 12, w, 26);
      ui_.text(x + w * 0.5f, 20, "Reaching the village...", soft, 1, Align::Center);
    }
  }

  if (ui_.touch() && pad_.leads) ui_.drawChoice();
  if (toastAge_ < 2.6f) {
    float a = clamp((2.6f - toastAge_) * 2, 0, 1), drop = clamp(toastAge_ * 6, 0, 1);
    int size = ui_.textWidth(toast_, 2) < ui_.width() - 40 ? 2 : 1;
    float y = (net_.inRoom() ? ui_.touch() ? 114.0f : 96.0f : 60.0f) + ui_.top();
    y -= std::floor((1 - drop) * 12);
    float w = ui_.textWidth(toast_, size) + 40;
    ui_.rect(std::floor(ui_.width() * 0.5f - w * 0.5f), y - 9, w, size * 10 + 18.0f, {ink.c, a * 0.78f});
    ui_.shadowText(ui_.width() * 0.5f, y, toast_, {toastColor_.c, a}, size, Align::Center);
  }
}

void Game::coinCounter(float right, float y) {
  std::string n = std::to_string(shownCoins_);
  float w = ui_.textWidth(n) + 36, x = right - w, lift = coinPulse_ > 0 ? std::sin(coinPulse_ * kPi) * 3 : 0;
  ui_.panel(x, y, w, 26);
  ui_.icon(Icon::Coin, x + 8, y + 8 - lift, gold);
  ui_.text(x + 25, y + 8, n, cream);
}

bool Game::backButton(float x, float y) { return ui_.button(x, y, 84, 26, "Back", panelLight, ink); }

// Panel with a stall awning over it. Returns the y where content starts.
float Game::modal(const std::string& title, float w, float h, Color cloth, float& x) {
  x = std::floor((ui_.width() - w) * 0.5f);
  float y = std::floor(std::max(20.0f, (ui_.height() - h) * 0.5f));
  ui_.panel(x, y, w, h);
  ui_.awning(x - 6, y - 6, w + 12, cloth);
  ui_.text(x + w * 0.5f, y + 24, title, cream, 2, Align::Center);
  return y + 56;
}

void Game::titleScreen() {
  const float x = 44;
  float y = std::floor(std::max(20.0f, ui_.height() * 0.5f - 232));
  // Shade behind the column keeps the text readable over bright snow.
  for (int i = 0; i < 14; i++) ui_.rect(0, 0, 330.0f - i * 14, float(ui_.height()), {ink.c, 0.052f});

  ui_.snowText(x, y + 10, "Mistlefoe", cream, red, 5, Align::Left);
  ui_.shadowText(x + 2, y + 80, "Hide as a barrel. Honk like a goose.", cream);
  y += 108;

  ui_.text(x, y, "Your name", cream);
  std::string before = name_;
  ui_.textField("name", x + 1, y + 15, 232, name_, 14, "Your name");
  y += 48;
  int old = color_;
  for (int i = 0; i < kColors; i++) {
    float sx = x + 1 + i * 23.4f;
    bool on = i == color_;
    ui_.rect(sx - 1, y - 1, 21, 20, on ? cream : ink);
    ui_.rect(sx + 1, y + 1, 17, 16, playerColor(i));
    if (ui_.clicked(sx - 1, y - 1, 21, 20)) color_ = i;
  }
  if (before != name_ || old != color_) {
    saveSettings();
    net_.identify(token_, name_, color_);
  }
  y += 34;

  const bool on = net_.online();
  if (ui_.button(x, y, 234, 34, "Quick play", red, redDark, on)) net_.send({{"t", "quick"}});
  y += 42;
  if (ui_.button(x, y, 113, 28, "Create room", green, greenDark, on)) screen_ = Screen::Create, roomField_ = name_ + "'s village";
  if (ui_.button(x + 121, y, 113, 28, "Join by code", green, greenDark, on)) screen_ = Screen::Join, codeField_.clear(), ui_.focus("code");
  y += 36;
  if (ui_.button(x, y, 234, 28, "Browse public rooms", blue, blueDark, on)) screen_ = Screen::Browse, refresh_ = 0;
  y += 36;
  if (ui_.button(x, y, 234, 28, "Upgrades", goldDark, {0x6d4318}, on)) screen_ = Screen::Shop;
  y += 36;
  if (ui_.button(x, y, 113, 26, "How to play", panelLight, ink)) screen_ = Screen::HowTo;
  if (ui_.button(x + 121, y, 113, 26, "Settings", panelLight, ink)) screen_ = Screen::Settings;
}

void Game::browseScreen() {
  refresh_ -= 1 / 60.0f;
  if (refresh_ <= 0) refresh_ = 2, net_.send({{"t", "rooms"}});
  float x, w = 520, h = 372, y = modal("Public rooms", w, h, blue, x);
  if (net_.rooms.empty()) {
    ui_.text(x + w * 0.5f, y + 80, "No public rooms right now.", cream, 1, Align::Center);
    ui_.text(x + w * 0.5f, y + 98, "Start one and others can join it.", soft, 1, Align::Center);
    if (ui_.button(x + w * 0.5f - 80, y + 124, 160, 28, "Create room", green, greenDark)) screen_ = Screen::Create, createPublic_ = true, roomField_ = name_ + "'s village";
  }
  for (size_t i = 0; i < net_.rooms.size() && i < 7; i++) {
    auto& r = net_.rooms[i];
    float ry = y + float(i) * 36;
    bool hot = ui_.hit(x + 14, ry, w - 28, 32);
    ui_.rect(x + 14, ry, w - 28, 32, hot ? line : panelLight);
    ui_.text(x + 26, ry + 11, r.name, cream);
    ui_.text(x + 250, ry + 11, phaseName(r.phase), r.phase == "lobby" || r.phase == "countdown" ? frost : soft);
    ui_.text(x + 414, ry + 11, std::to_string(r.players) + " of " + std::to_string(r.max), gold, 1, Align::Right);
    if (ui_.button(x + w - 86, ry + 4, 64, 24, "Join", green, greenDark)) net_.send({{"t", "join"}, {"code", r.code}});
  }
  if (backButton(x + 14, y + h - 56 - 38)) screen_ = Screen::Title;
}

void Game::createScreen() {
  float x, w = 360, h = 304, y = modal("Create a room", w, h, green, x);
  ui_.text(x + 20, y, "Name", soft);
  ui_.textField("room", x + 20, y + 15, w - 40, roomField_, 22, "Room name");
  y += 52;
  ui_.toggle(x + 20, y, w - 40, "Public, listed for everyone", createPublic_);
  y += 30;
  ui_.stepper(x + 20, y, w - 40, "Players at most", createMax_, 2, 16, std::to_string(createMax_));
  y += 30;
  ui_.stepper(x + 20, y, w - 40, "Bots fill up to", createBots_, 0, 9, createBots_ ? std::to_string(createBots_) : "None");
  y += 34;
  ui_.paragraph(x + 20, y, w - 40, createPublic_ ? "Bots give up their seats as people join." : "Only people with the code can join.", dim);
  y += 30;
  if (backButton(x + 20, y + 8)) screen_ = Screen::Title;
  if (ui_.button(x + w - 180, y + 4, 160, 32, "Create room", red, redDark, net_.online()))
    net_.send({{"t", "create"}, {"public", createPublic_}, {"name", roomField_}, {"max", createMax_}, {"bots", createBots_}});
}

void Game::joinScreen() {
  float x, w = 320, h = 196, y = modal("Join by code", w, h, red, x);
  ui_.text(x + w * 0.5f, y, "Ask the host for their four letters.", soft, 1, Align::Center);
  bool enter = ui_.textField("code", x + 100, y + 24, 120, codeField_, 4, "ABCD", true);
  bool ready = codeField_.size() == 4 && net_.online();
  if (backButton(x + 20, y + 92)) screen_ = Screen::Title;
  if (ui_.button(x + w - 160, y + 88, 140, 32, "Join", green, greenDark, ready) || ((enter || in_.wasPressed(Key::Enter)) && ready)) net_.send({{"t", "join"}, {"code", codeField_}});
}

std::string Game::statText(const Upgrade& u, int l) {
  std::string v = std::to_string(u.value[l]);
  v = v.substr(0, v.find('.') + (std::fmod(u.value[l], 1.0f) > 0.01f ? 2 : 0));
  return v + (u.unit[0] == '%' ? "" : " ") + u.unit + (u.cooldown[l] ? ", every " + std::to_string(u.cooldown[l]) + " s" : "");
}

bool Game::buyButton(const Upgrade& u, float x, float y, float w, float h) {
  const int lvl = net_.upgrade(u.id);
  const float mid = x + w * 0.5f, ty = y + std::floor((h - 14) * 0.5f);
  if (lvl >= 3) {
    ui_.text(mid, ty + 2, "Complete", gold, 1, Align::Center);
    return false;
  }
  const bool can = net_.coins >= u.cost[lvl];
  const bool bought = ui_.button(x, y, w, h, "", can ? goldDark : panelLight, can ? Color(0x6d4318) : ink, can);
  const std::string cost = std::to_string(u.cost[lvl]);
  const float tw = ui_.textWidth(cost) + 16;
  ui_.icon(Icon::Coin, mid - tw * 0.5f, ty, can ? gold : dim);
  ui_.text(mid - tw * 0.5f + 16, ty, cost, can ? white : dim);
  return bought;
}

void Game::shopPanel(float x, float y) {
  const float w = 600, h = 338;
  ui_.panel(x, y, w, h);
  ui_.awning(x - 6, y - 6, w + 12, seekTab_ ? red : green);
  ui_.text(x + 20, y + 26, "Upgrades", cream, 2);
  if (ui_.button(x + w - 236, y + 24, 106, 24, "Seeker", seekTab_ ? red : panelLight, seekTab_ ? redDark : ink)) seekTab_ = true;
  if (ui_.button(x + w - 122, y + 24, 106, 24, "Hider", seekTab_ ? panelLight : green, seekTab_ ? ink : greenDark)) seekTab_ = false;
  float ry = y + 58;
  for (auto& u : gameData().upgrades) {
    if (u.seeker != seekTab_) continue;
    int lvl = net_.upgrade(u.id);
    ui_.rect(x + 14, ry, w - 28, 62, panelLight);
    ui_.rect(x + 24, ry + 9, 44, 44, ink);
    ui_.icon(iconFor(u.id), x + 24 + 11, ry + 9 + 11, lvl ? gold : dim, 2);
    ui_.text(x + 82, ry + 9, u.name, cream);
    for (int i = 0; i < 3; i++) ui_.rect(x + 92 + ui_.textWidth(u.name) + i * 12, ry + 11, 9, 7, i < lvl ? gold : ink);
    ui_.text(x + 82, ry + 26, u.desc, soft);
    auto stat = [&](int l) { return statText(u, l); };
    ui_.text(x + 82, ry + 43, lvl ? stat(lvl - 1) : "Not owned yet", lvl ? frost : dim);
    if (lvl > 0 && lvl < 3) ui_.text(x + 92 + ui_.textWidth(stat(lvl - 1)), ry + 43, "> " + stat(lvl), dim);
    if (buyButton(u, x + w - 128, ry + 16, 100, 30)) net_.send({{"t", "buy"}, {"id", u.id}});
    ry += 68;
  }
}

void Game::howToScreen() {
  float x, w = 620, h = 408, y = modal("How to play", w, h, gold, x);
  struct Row { const char *key, *what; };
  std::vector<Row> move = {{"WASD", "Walk"}, {"Space", "Hop, also onto props"}, {"Q  E", "Turn the camera"}, {"T", "Taunts"}, {"1  2  3", "Tools"}, {"Enter", "Chat"}, {"Tab", "Who is here"}};
  if (!net_.chat) std::erase_if(move, [](const Row& r) { return std::string_view(r.key) == "Enter"; });
  const Row hide[] = {{"F or click", "Become the prop you point at"}, {"Wheel or R", "Turn your prop"}, {"Shift", "Turn back into yourself"}};
  const Row seek[] = {{"Hold click", "Throw snowballs"}};
  auto rows = [&](float cx, float cy, const char* head, Color c, const Row* r, int n) {
    ui_.text(cx, cy, head, c);
    cy += 20;
    for (int i = 0; i < n; i++) {
      float kw = ui_.textWidth(r[i].key) + 12;
      ui_.rect(cx, cy - 4, kw, 18, ink);
      ui_.rect(cx, cy + 13, kw, 1, line);
      ui_.text(cx + 6, cy, r[i].key, gold);
      ui_.text(cx + 94, cy, r[i].what, cream);
      cy += 22;
    }
    return cy + 10;
  };
  rows(x + 22, y, "Everyone", frost, move.data(), int(move.size()));
  float by = rows(x + 312, y, "Hiders", {0x7fd08f}, hide, 3);
  rows(x + 312, by, "Seekers", {0xff8a80}, seek, 1);
  y += 190;
  const char* notes[] = {
      "Hiders turn into props before the seekers open their eyes. Stay hidden until the clock runs out to win.",
      "Every taunt earns coins, and more when a seeker is close. Louder taunts pay better and carry further.",
      "Wasted snowballs cost a seeker warmth. At zero they stop to thaw. Hiders who are caught join the hunt.",
  };
  for (auto* n : notes) y += ui_.paragraph(x + 22, y, w - 44, n, cream) + 7;
  if (backButton(x + 22, y + 4)) net_.inRoom() ? void(howOpen_ = false) : void(screen_ = Screen::Title);
}

void Game::settingsScreen() {
  float x, w = 340, h = 222, y = modal("Settings", w, h, blue, x);
  bool ch = ui_.stepper(x + 20, y, w - 40, "Sound", volume_, 0, 10, volume_ ? std::to_string(volume_) : "Off");
  ch |= ui_.stepper(x + 20, y + 32, w - 40, "Music", music_, 0, 10, music_ ? std::to_string(music_) : "Off");
  ch |= ui_.stepper(x + 20, y + 64, w - 40, "Pixel size", pixel_, 0, 6, pixel_ ? std::to_string(pixel_) : "Auto");
  if (ch) saveSettings();
  if (backButton(x + 20, y + 116)) net_.inRoom() ? void(settingsOpen_ = false) : void(screen_ = Screen::Title);
}

// --- in a room --------------------------------------------------------------------

void Game::hud(float dt) {
  const bool overlay = paused_ || shopOpen_ || settingsOpen_ || howOpen_ || net_.phase == Phase::Results;
  worldLabels();
  const float mid = std::floor(ui_.width() * 0.5f);

  // Clock under a scrap of awning.
  Color cloth = seeking() ? red : hiding() ? green : blue;
  if (net_.phase != Phase::Lobby) {
    int hidden = 0;
    for (auto& [id, p] : net_.players) hidden += p.role == Role::Hider;
    std::string label = net_.phase == Phase::Countdown ? "Starting" : net_.phase == Phase::Hiding ? "Hiding time" : net_.phase == Phase::Results ? "Next round"
                                                                                                   : std::to_string(hidden) + " still hidden";
    float w = std::max(118.0f, ui_.textWidth(label) + 28);
    ui_.panel(mid - w * 0.5f, 8, w, 62);
    ui_.awning(mid - w * 0.5f - 4, 4, w + 8, cloth);
    bool late = net_.phaseLeft < 11 && net_.phase == Phase::Hunt && std::fmod(net_.phaseLeft, 1.0f) > 0.5f;
    ui_.text(mid, 25, clockText(net_.phaseLeft), late ? Color(0xff8a80) : cream, 2, Align::Center);
    ui_.text(mid, 52, label, soft, 1, Align::Center);
  } else {
    lobbyPanel();
  }

  coinCounter(float(ui_.width() - 12), 12);
  float fy = 48;
  for (auto& f : feed_) {
    float a = clamp((6 - f.age) * 1.5f, 0, 1);
    ui_.shadowText(float(ui_.width() - 14), fy, f.text, {f.color.c, a}, 1, Align::Right);
    fy += 16;
  }

  if (!overlay && !blindfolded()) {
    if (playing()) toolBar(), statusBox();
    if (taunting_) {
      auto& ts = gameData().taunts;
      float w = 272, h = 34 + float(ts.size()) * 26, x = std::floor(ui_.width() - w - 14), y = std::floor(ui_.height() - h - 16);
      ui_.panel(x, y, w, h);
      bool ready = net_.me.taunt <= 0;
      ui_.text(x + 14, y + 12, ready ? "Taunt" : "Taunt in " + std::to_string(int(std::ceil(net_.me.taunt))) + " s", ready ? cream : dim);
      if (hiding()) ui_.text(x + w - 14, y + 12, "x2 near a seeker", dim, 1, Align::Right);
      for (size_t i = 0; i < ts.size(); i++) {
        float ry = y + 30 + float(i) * 26;
        bool hot = ui_.hit(x + 8, ry, w - 16, 24);
        ui_.rect(x + 8, ry, w - 16, 24, hot && ready ? line : panelLight);
        ui_.text(x + 18, ry + 7, std::to_string(i + 1), gold);
        ui_.text(x + 38, ry + 7, ts[i].name, ready ? cream : dim);
        for (int k = 0; k < 5; k++) ui_.rect(x + 152 + k * 5, ry + 16 - k * 2, 3, 3 + k * 2.0f, ts[i].loud / 34 * 5 > k + 0.3f ? frost : ink);
        ui_.icon(Icon::Coin, x + w - 56, ry + 6, gold);
        ui_.text(x + w - 18, ry + 7, std::to_string(ts[i].coins), cream, 1, Align::Right);
        if (ready && ui_.clicked(x + 8, ry, w - 16, 24)) net_.send({{"t", "taunt"}, {"k", i}}), taunting_ = false;
      }
    }
  }
  if (blindfolded()) {
    ui_.text(mid, 80, "Eyes closed! The others are hiding.", cream, 1, Align::Center);
    shopPanel(mid - 300, 104);
  } else if (net_.phase == Phase::Results) {
    resultsPanel();
  }
  if (!paused_ && !shopOpen_) chatBox(dt);
  if (in_.isDown(Key::Tab) && !paused_) scoreboard();
  if (settingsOpen_) settingsScreen();
  else if (howOpen_) howToScreen();
  else if (shopOpen_) {
    float x = std::floor((ui_.width() - 600) * 0.5f), y = std::max(46.0f, std::floor((ui_.height() - 380) * 0.5f));
    shopPanel(x, y);
    if (backButton(x, y + 350)) shopOpen_ = false;
  } else if (paused_) {
    pauseMenu();
  }
}

void Game::worldLabels() {
  const float s = float(ui_.scale());
  auto at = [&](V3 p, float& x, float& y) {
    bool in = renderer_.project(p, x, y);
    x /= s, y /= s;
    return in;
  };
  float x, y;
  const bool hunting = seeking() && net_.phase == Phase::Hunt;
  reg_.view<NetBody, Transform>().each([&](NetBody& b, Transform& t) {
    auto* p = net_.find(b.id);
    if (!p) return;
    const float h = b.prop >= 0 ? gameData().props[b.prop].h : gameData().height + 0.25f;
    if (!at(t.pos + V3{0, h + 0.25f, 0}, x, y)) return;
    // Seekers never get a label on a hider; that would spoil the whole game.
    if (hunting && p->role == Role::Hider) return;
    const bool me = b.id == net_.selfId;
    if (me && b.prop < 0) return;
    if (me) {
      float bob = std::floor(std::sin(float(now_) * 4) * 2);
      for (int i = 0; i < 4; i++) ui_.rect(x - 4 + i, y - 10 + bob + i * 2, 8.0f - i * 2, 2, gold);
      return;
    }
    Color c = p->role == Role::Seeker ? Color(0xff8a80) : Color(cream);
    ui_.shadowText(x, y - 12, p->name, c, 1, Align::Center);
  });
  reg_.view<FloatText, Transform>().each([&](FloatText& f, Transform& t) {
    if (at(t.pos, x, y)) ui_.shadowText(x, y, f.text, {f.color, clamp((f.ttl - f.life) * 3, 0, 1)}, f.text.size() == 1 ? 2 : 1, Align::Center);
  });
  // Radar rings off screen get an arrow on the border.
  reg_.view<Ping, Transform>().each([&](Ping& p, Transform& t) {
    if (at(t.pos, x, y)) return;
    float cx = ui_.width() * 0.5f, cy = ui_.height() * 0.5f, dx = x - cx, dy = y - cy;
    float k = std::min((cx - 26) / std::max(1.0f, std::fabs(dx)), (cy - 26) / std::max(1.0f, std::fabs(dy)));
    if (std::fmod(p.life, 0.6f) < 0.4f) ui_.icon(Icon::Radar, cx + dx * k - 11, cy + dy * k - 11, gold, 2);
  });
  if (target_.any && target_.prop >= 0 && !paused_) {
    auto& p = village_.props[size_t(target_.prop)];
    auto& kind = gameData().props[p.kind];
    if (p.kind != ownProp() && at({p.x, kind.h + 0.35f, p.z}, x, y)) {
      std::string label = kind.name;
      const bool key = !ui_.touch();
      float w = ui_.textWidth(label) + (key ? 34 : 16);
      x = std::floor(x - w * 0.5f), y = std::floor(y - 24);
      ui_.rect(x, y, w, 20, {ink.c, 0.88f});
      if (key) ui_.rect(x + 4, y + 3, 15, 14, gold), ui_.text(x + 8, y + 5, "F", ink);
      ui_.text(x + (key ? 26 : 8), y + 5, label, cream);
    }
  }
}

void Game::toolBar() {
  const float size = 46, gap = 8, w = size * 4 + gap * 3;
  float x = std::floor((ui_.width() - w) * 0.5f), y = float(ui_.height() - size - 24);
  auto slot = [&](Icon ic, const std::string& key, const std::string& label, bool owned, float left, float total) {
    bool ready = owned && left <= 0;
    ui_.rect(x - 1, y + 1, size + 2, size - 2, ink);
    ui_.rect(x + 1, y - 1, size - 2, size + 2, ink);
    ui_.rect(x, y, size, size, ready ? (seeking() ? redDark : greenDark) : panel);
    ui_.rect(x + 1, y, size - 2, 1, ready ? cream : line);
    ui_.icon(owned ? ic : Icon::Lock, x + 12, y + 12, ready ? cream : dim, 2);
    if (owned && left > 0) {
      float k = clamp(left / std::max(0.1f, total), 0, 1);
      ui_.rect(x, y, size, std::floor(size * k), {ink.c, 0.6f});
      ui_.shadowText(x + size * 0.5f, y + 18, std::to_string(int(std::ceil(left))), gold, 1, Align::Center);
    }
    ui_.rect(x + 2, y + size - 14, 13, 12, ink);
    ui_.text(x + 5, y + size - 13, key, gold);
    ui_.shadowText(x + size * 0.5f, y + size + 6, label, ready ? cream : dim, 1, Align::Center);
    bool click = ui_.clicked(x, y, size, size);
    x += size + gap;
    return click;
  };
  static const char* const shortName[][3] = {{"Blind", "Decoy", "Dash"}, {"Radar", "Freeze", "Cocoa"}};
  for (int i = 0; i < 3; i++) {
    auto* u = gameData().tool(seeking(), i + 1);
    int lvl = net_.upgrade(u->id);
    bool hunt = net_.phase == Phase::Hunt;
    if (slot(iconFor(u->id), std::to_string(i + 1), shortName[seeking()][i], lvl > 0, net_.me.cooldown[i], lvl ? float(u->cooldown[lvl - 1]) : 1) && lvl && hunt && net_.me.cooldown[i] <= 0)
      net_.send({{"t", "tool"}, {"s", i + 1}});
  }
  if (slot(Icon::Note, "T", "Taunt", true, net_.me.taunt, 7)) taunting_ = !taunting_;
}

void Game::statusBox() {
  const float w = 196, h = 50, x = 12, y = float(ui_.height() - h - 12);
  ui_.panel(x, y, w, h);
  if (seeking()) {
    bool cold = net_.me.chilled > 0;
    ui_.text(x + 12, y + 10, cold ? "Thawing: " + std::to_string(int(std::ceil(net_.me.chilled))) + " s" : "Warmth", cold ? frost : cream);
    ui_.icon(Icon::Snowball, x + w - 23, y + 9, fireLeft_ > 0 ? dim : white);
    ui_.bar(x + 13, y + 30, w - 26, 9, net_.me.warmth / 100, net_.me.warmth > 35 ? Color(0xf08a3c) : blue);
  } else {
    int p = ownProp();
    ui_.text(x + 12, y + 10, p >= 0 ? gameData().props[p].name : "Not hidden yet", p >= 0 ? cream : Color(0xff8a80));
    float k = net_.me.hp / std::max(1.0f, net_.me.hpMax);
    ui_.bar(x + 13, y + 30, w - 26, 9, k, k > 0.35f ? green : red);
  }
  if (net_.me.frozen > 0) ui_.shadowText(ui_.width() * 0.5f, ui_.height() - 116.0f, "Frozen for " + std::to_string(int(std::ceil(net_.me.frozen))) + " s", frost, 1, Align::Center);
  if (net_.me.stunned > 0) ui_.shadowText(ui_.width() * 0.5f, ui_.height() - 116.0f, "Snowblind!", white, 2, Align::Center);
}

void Game::lobbyPanel() {
  const float w = 222, x = 12, y = 14;
  float h = 122 + float(std::min<size_t>(net_.players.size(), 10)) * 16;
  ui_.panel(x, y, w, h);
  ui_.awning(x - 4, y - 5, w + 8, net_.isPublic ? blue : gold);
  ui_.text(x + 14, y + 22, net_.roomName, cream);
  ui_.text(x + 14, y + 40, net_.isPublic ? "Public room" : "Private room", soft);
  if (ui_.button(x + w - 86, y + 36, 74, 24, copied_ > 0 ? "Copied" : net_.code, panelLight, ink)) platform_.copyText(platform_.inviteText(net_.code)), copied_ = 1.5f;
  ui_.text(x + w - 49, y + 21, "Invite", dim, 1, Align::Center);
  float ry = y + 68;
  int shown = 0;
  for (auto& [id, p] : net_.players) {
    if (shown++ >= 10) break;
    ui_.rect(x + 14, ry + 1, 8, 8, playerColor(p.color));
    ui_.text(x + 28, ry, p.name, id == net_.selfId ? gold : cream);
    if (p.host) ui_.icon(Icon::Crown, x + w - 26, ry, gold);
    if (p.bot) ui_.text(x + w - 14, ry, "bot", dim, 1, Align::Right);
    ry += 16;
  }
  ry += 8;
  const bool host = self_ && self_->host;
  if (host) {
    if (ui_.button(x + 12, ry, w - 24, 32, "Start the round", red, redDark, net_.players.size() >= 2)) net_.send({{"t", "start"}});
  } else {
    ui_.text(x + w * 0.5f, ry + 10, net_.isPublic ? "Starting soon..." : "Waiting for the host...", soft, 1, Align::Center);
  }
  // What to do while waiting.
  std::string tip = net_.players.size() < 2 ? "Share the code to bring in friends" : "Click to throw snowballs, F to try on a prop, Esc for the menu";
  ui_.shadowText(ui_.width() * 0.5f, ui_.height() - 28.0f, tip, cream, 1, Align::Center);
}

void Game::resultsPanel() {
  const bool hidersWon = net_.winner == "hiders";
  float x, w = 420, h = 92 + float(std::min<size_t>(net_.players.size(), 10)) * 18;
  float y = modal(hidersWon ? "The hiders win!" : "Everyone was found!", w, h, hidersWon ? green : red, x);
  ui_.text(x + w * 0.5f, y - 4, "You earned " + std::to_string(self_ ? self_->earned : 0) + " coins this round", gold, 1, Align::Center);
  y += 22;
  std::vector<const PlayerInfo*> order;
  for (auto& [id, p] : net_.players) order.push_back(&p);
  std::sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->earned > b->earned; });
  for (size_t i = 0; i < order.size() && i < 10; i++) {
    auto& p = *order[i];
    if (p.id == net_.selfId) ui_.rect(x + 12, y - 4, w - 24, 18, panelLight);
    ui_.rect(x + 22, y + 1, 8, 8, playerColor(p.color));
    ui_.text(x + 38, y, p.name, cream);
    ui_.text(x + 190, y, p.role == Role::Hider ? "Stayed hidden" : p.late ? "Joined late" : p.earned >= 0 && p.role == Role::Seeker ? "Seeking" : "", p.role == Role::Hider ? Color(0x7fd08f) : soft);
    ui_.icon(Icon::Coin, x + w - 72, y, gold);
    ui_.text(x + w - 24, y, std::to_string(p.earned), cream, 1, Align::Right);
    y += 18;
  }
}

void Game::pauseMenu() {
  float x, w = 260, h = 250, y = modal("Menu", w, h, red, x);
  if (ui_.button(x + 24, y, w - 48, 28, "Keep playing", green, greenDark)) paused_ = false;
  if (ui_.button(x + 24, y + 36, w - 48, 28, "Upgrades", goldDark, {0x6d4318})) paused_ = false, shopOpen_ = true, seekTab_ = !hiding();
  if (ui_.button(x + 24, y + 72, w - 48, 28, "How to play", panelLight, ink)) paused_ = false, howOpen_ = true;
  if (ui_.button(x + 24, y + 108, w - 48, 28, "Settings", panelLight, ink)) paused_ = false, settingsOpen_ = true;
  if (ui_.button(x + 24, y + 150, w - 48, 28, "Leave room", red, redDark)) leaveRoom();
}

void Game::scoreboard() {
  float x, w = 380, h = 74 + float(net_.players.size()) * 18, y = modal(net_.roomName, w, h, blue, x);
  for (auto& [id, p] : net_.players) {
    ui_.rect(x + 22, y + 1, 8, 8, playerColor(p.color));
    ui_.text(x + 38, y, p.name, id == net_.selfId ? gold : cream);
    ui_.text(x + w - 22, y, p.role == Role::Hider ? "Hiding" : p.role == Role::Seeker ? "Seeking" : p.bot ? "Bot" : "Ready", p.role == Role::Seeker ? Color(0xff8a80) : soft, 1, Align::Right);
    y += 18;
  }
}

void Game::chatBox(float) {
  float base = float(ui_.height()) - (playing() ? 74 : 50);
  int shown = 0;
  float y = base - (chatting_ ? 30 : 0);
  for (auto it = chat_.rbegin(); it != chat_.rend() && shown < 6; ++it) {
    if (!chatting_ && it->age > 7) break;
    float a = chatting_ ? 1 : clamp((7 - it->age) * 1.5f, 0, 1);
    float x = 14;
    y -= 16;
    if (!it->from.empty()) {
      ui_.shadowText(x, y, it->from, {mix(playerColor(it->color), {1, 1, 1}, 0.35f), a});
      x += ui_.textWidth(it->from) + 8;
    }
    ui_.shadowText(x, y, it->text, {it->from.empty() ? soft.c : cream.c, a});
    shown++;
  }
  if (!chatting_) return;
  if (ui_.textField("chat", 13, base - 26, 330, chatField_, 60, "Say something")) {
    if (!chatField_.empty()) net_.send({{"t", "chat"}, {"m", chatField_}});
    chatting_ = false;
    ui_.focus(nullptr);
    in_.pressed[size_t(Key::Enter)] = false;
  } else if (!ui_.typing()) {
    chatting_ = false;
  }
}

}  // namespace mf

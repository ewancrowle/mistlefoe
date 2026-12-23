// Phones and tablets: what each finger does, and menus and controls laid out
// for them. Pads press the same keys a keyboard would, so the rules stay in
// controls(). Nothing here runs on a computer.
#include <algorithm>
#include <cmath>

#include "game/game.h"

namespace mf {

using namespace theme;

namespace {
constexpr float kStick = 46;    // how far the joystick travels, in UI units
constexpr float kDrag = 10;     // more than this is a drag, not a tap
constexpr double kTap = 0.22;   // seconds
constexpr Color kPad{0x4a3d68}, kHider{0x7fd08f}, kSeeker{0xff8a80}, kGoldLip{0x6d4318};

std::string clockText(float s) {
  int t = std::max(0, int(std::ceil(s)));
  std::string sec = std::to_string(t % 60);
  return std::to_string(t / 60) + ":" + (sec.size() < 2 ? "0" + sec : sec);
}
std::string seconds(float s) { return std::to_string(int(std::ceil(s))) + " s"; }
}  // namespace

// Gives every finger one job for as long as it stays down.
void Game::readTouch() {
  const float s = float(ui_.scale()), w = float(ui_.width()), h = float(ui_.height());
  const bool tall = h > w;
  const bool menus = !net_.inRoom() || covered() || blindfolded();
  pointer_ = {};
  in_.mouseX = in_.mouseY = -1e5f;  // no finger, nothing to point at
  in_.mouseDown = in_.mousePressed = false;
  if (menus) stick_ = {};

  std::map<long, Job> jobs;
  for (auto& f : in_.fingers) {
    const float x = f.x / s, y = f.y / s, x0 = f.startX / s, y0 = f.startY / s;
    const bool still = std::hypot(x - x0, y - y0) < kDrag;
    Job job = f.pressed || !jobs_.count(f.id) ? Job::None : jobs_[f.id];
    if (f.pressed) {
      const bool zone = tall ? x0 < w * 0.5f && y0 > h * 0.5f : x0 < w * 0.45f && y0 > h * 0.3f;
      if (menus || ui_.covers(x0, y0)) {
        job = Job::Ui;
      } else if (taunting_ || chatting_) {
        taunting_ = false;  // a tap outside closes the list
      } else if (zone && !stick_.on) {
        job = Job::Stick;
        stick_ = {true, {x0, y0}, {x0, y0}};
      } else {
        job = Job::World;
      }
    }
    if (menus && job != Job::Ui) job = Job::None;

    if (job == Job::Ui && !ui_.consumed(f.id)) {
      in_.mouseX = f.x, in_.mouseY = f.y;
      in_.mouseDown = f.down;
      in_.mousePressed = !f.down && !f.cancelled && still;  // taps count when the finger lifts
    } else if (job == Job::Stick) {
      V2 d{x - stick_.base.x, y - stick_.base.y};
      const float len = std::hypot(d.x, d.y);
      if (len > kStick) {  // the base trails a thumb that wanders off
        const float k = (len - kStick) / len;
        stick_.base = {stick_.base.x + d.x * k, stick_.base.y + d.y * k};
        d = {x - stick_.base.x, y - stick_.base.y};
      }
      stick_.tip = {x, y};
      const float push = clamp((std::hypot(d.x, d.y) / kStick - 0.15f) / 0.6f, 0, 1), n = std::max(0.001f, std::hypot(d.x, d.y));
      stick_.x = d.x / n * push, stick_.y = -d.y / n * push;
      if (!f.down) {
        stick_ = {};
        // A quick tap on this side means the world under it.
        if (still && !f.cancelled && now_ - f.since < kTap && !pointer_.here) pointer_ = {f.x, f.y, true, true, true};
      }
    } else if (job == Job::World && (f.down || f.pressed)) {
      pointer_ = {f.x, f.y, true, true, f.pressed};
    }
    if (f.down) jobs[f.id] = job;
  }
  jobs_.swap(jobs);
  if (std::none_of(jobs_.begin(), jobs_.end(), [](auto& j) { return j.second == Job::Stick; })) stick_ = {};
}

// A controller presses the same keys as the pads on the screen, and in menus the
// button it has selected.
void Game::readPad(float dt) {
  const Gamepad& g = in_.pad;
  if (g.on != pad_.here) {
    pad_ = {};
    pad_.here = pad_.leads = g.on;
    toast(g.on ? "Controller connected" : "Controller disconnected", cream);
  }
  if (!g.on) return;
  auto was = [&](Button b) { return g.wasPressed(b); };
  const float walk = std::hypot(g.lx, g.ly), look = std::hypot(g.rx, g.ry);
  if (std::any_of(in_.fingers.begin(), in_.fingers.end(), [](const Finger& f) { return f.pressed; })) pad_.leads = false;
  else if (walk > 0 || look > 0 || std::any_of(std::begin(g.pressed), std::end(g.pressed), [](bool p) { return p; })) pad_.leads = true;
  if (!pad_.leads) return;
  auto press = [&](Key k) { in_.pressed[size_t(k)] = true; };

  const bool menu = !net_.inRoom() || covered() || blindfolded(), lobby = !playing();
  if (menu || !lobby || walk > 0 || taunting_) pad_.choosing = false;
  else if (was(Button::Up) || was(Button::Left) || was(Button::Right)) pad_.choosing = true;
  if (was(Button::Start) && net_.inRoom()) return press(Key::Escape);

  if (menu || taunting_ || pad_.choosing) {
    int dx = int(g.isDown(Button::Right)) - int(g.isDown(Button::Left)), dy = int(g.isDown(Button::Down)) - int(g.isDown(Button::Up));
    if (menu && !dx && !dy && walk > 0.5f) std::fabs(g.lx) > std::fabs(g.ly) ? dx = g.lx > 0 ? 1 : -1 : dy = g.ly > 0 ? -1 : 1;
    if (dx) dy = 0;
    // Held down, it keeps going after a moment.
    pad_.repeat -= dt;
    const bool turned = dx != pad_.dx || dy != pad_.dy, go = (dx || dy) && (turned || pad_.repeat <= 0);
    if (go) pad_.repeat = turned ? 0.38f : 0.11f;
    pad_.dx = dx, pad_.dy = dy;
    const int screen = !net_.inRoom() ? int(screen_) : 10 + (paused_ ? 1 : settingsOpen_ ? 2 : howOpen_ ? 3 : peopleOpen_ ? 4 : shopOpen_ ? 5 : taunting_ ? 6 : pad_.choosing ? 7 : 0);
    ui_.navigate(screen, go ? dx : 0, go ? dy : 0, was(Button::A), -g.ry * 420 * dt);
    const bool shop = net_.inRoom() ? shopOpen_ || (blindfolded() && !covered()) : screen_ == Screen::Shop;
    if (shop && (was(Button::LB) || was(Button::RB))) seekTab_ = was(Button::LB);
    if (was(Button::B)) {
      // Back, where there is something to go back from.
      if (pad_.choosing) pad_.choosing = false;
      else if (!net_.inRoom() ? screen_ != Screen::Title : taunting_ || paused_ || shopOpen_ || settingsOpen_ || howOpen_ || peopleOpen_) press(Key::Escape);
    }
    if (menu) return;
  }

  if (walk > 0) stick_ = {true, {}, {}, g.lx, g.ly}, walked_ = true;
  if (was(Button::LB)) press(Key::Q);
  if (was(Button::RB)) press(Key::E);
  if (!taunting_ && !pad_.choosing) {
    if (was(Button::A)) press(Key::Space);
    if (was(Button::X)) press(Key::F);
    if (was(Button::B)) press(Key::Shift);
    if (was(Button::Down)) press(Key::R);
    if (was(Button::Select)) peopleOpen_ = true;
    if (!lobby) {
      if (was(Button::Left)) press(Key::N1);
      if (was(Button::Up)) press(Key::N2);
      if (was(Button::Right)) press(Key::N3);
    }
  }
  if (was(Button::Y) && !lobby) press(Key::T);

  // The aim is straight ahead until the right stick moves it, and goes back
  // there after a while.
  const float s = float(ui_.scale()), reach = float(std::min(ui_.width(), ui_.height())) * 0.62f * s;
  V2 self, ahead;
  renderer_.project(me_.pos + V3{0, 0.5f, 0}, self.x, self.y);
  renderer_.project(me_.pos + V3{std::sin(me_.yaw) * 4, 0.3f, std::cos(me_.yaw) * 4}, ahead.x, ahead.y);
  if (look > 0) {
    if (!pad_.aiming) pad_.aiming = true, pad_.aim = {ahead.x - self.x, ahead.y - self.y};
    const float speed = reach * 1.5f * look * dt;  // slow for a light push
    pad_.aim = {pad_.aim.x + g.rx * speed, pad_.aim.y - g.ry * speed};
    if (const float far = std::hypot(pad_.aim.x, pad_.aim.y); far > reach) pad_.aim = {pad_.aim.x * reach / far, pad_.aim.y * reach / far};
  }
  pad_.idle = look > 0 || g.isDown(Button::RT) ? 0 : pad_.idle + dt;
  if (pad_.idle > 4) pad_.aiming = false;
  const V2 at = pad_.aiming ? V2{self.x + pad_.aim.x, self.y + pad_.aim.y} : ahead;
  const bool fire = g.isDown(Button::RT);
  pointer_ = {at.x, at.y, pad_.aiming || (seeking() && net_.phase == Phase::Hunt) || (fire && !hiding()), fire, was(Button::RT)};
}

// Phones get closer to the action, and see the same distance across the short
// side whichever way they are held.
float Game::viewMetres(float desktop) const {
  if (!in_.touch) return desktop;
  int w, h;
  platform_.framebufferSize(w, h);
  const float shorter = float(std::min(w, h));
  return desktop * (shorter / in_.density < 600 ? 0.8f : 1.0f) * float(h) / shorter;
}

// --- menus ------------------------------------------------------------------------

// A panel as tall as its content, or as the screen, in which case it scrolls.
// Returns the y where content starts. Finish with ui_.endScroll.
float Game::sheet(const char* id, const std::string& title, float w, Color cloth, float& x, bool* back, float top) {
  const float head = 58, y0 = ui_.top() + 12 + top, room = ui_.bottom() - 10 - y0;
  w = std::min(w, ui_.right() - ui_.left() - 20);
  const float h = std::min(room, ui_.scrolled(id, room) + head + 6);
  x = std::floor((ui_.left() + ui_.right() - w) * 0.5f);
  const float y = std::floor(y0 + (room - h) * 0.5f);
  ui_.panel(x, y, w, h);
  ui_.awning(x - 6, y - 6, w + 12, cloth);
  ui_.text(x + w * 0.5f + (back ? 20 : 0), y + 26, title, cream, 2, Align::Center);
  if (back && ui_.button(x + 12, y + 17, 58, 34, "Back", panelLight, ink)) *back = true;
  return ui_.beginScroll(id, x + 2, y + head, w - 4, h - head - 4);
}

void Game::touchMenus() {
  bool open = true;
  switch (screen_) {
    case Screen::Title: touchTitle(); break;
    case Screen::Browse: touchBrowse(); break;
    case Screen::Create: touchCreate(); break;
    case Screen::Join: touchJoin(); break;
    case Screen::HowTo: touchHowTo(open); break;
    case Screen::Settings: touchSettings(open); break;
    case Screen::Shop: {
      bool back = false;
      touchShop(&back, 30);
      open = !back;
      break;
    }
  }
  if (!open || in_.wasPressed(Key::Escape)) screen_ = Screen::Title;
  if (screen_ == Screen::Title || screen_ == Screen::Shop) coinCounter(ui_.right() - 10, ui_.top() + 8);
  if (!net_.online()) {
    const float w = 190, x = std::floor((ui_.left() + ui_.right() - w) * 0.5f), y = ui_.bottom() - 30;
    ui_.panel(x, y, w, 24);
    ui_.text(x + w * 0.5f, y + 7, "Reaching the village...", soft, 1, Align::Center);
  }
}

void Game::touchTitle() {
  const float W = float(ui_.width()), H = float(ui_.height());
  const bool tall = H > W;
  const float w = std::min(tall ? 300.0f : 256.0f, ui_.right() - ui_.left() - 40);
  const float usable = ui_.bottom() - ui_.top();
  float x, y;
  if (tall) {
    for (int i = 0; i < 6; i++) ui_.rect(0, 0, W, H, {ink.c, 0.07f});
    x = std::floor((ui_.left() + ui_.right() - w) * 0.5f);
    y = ui_.top() + std::floor(std::max(38.0f, (usable - 510) * 0.42f));
  } else {
    for (int i = 0; i < 2; i++) ui_.rect(0, 0, W, H, {ink.c, 0.14f});
    const float gap = std::max(20.0f, std::floor((ui_.right() - ui_.left() - w * 2) / 3));
    x = ui_.left() + gap;
    y = ui_.top() + std::floor(std::max(4.0f, (usable - 262) * 0.5f));
  }

  const int size = ui_.textWidth("Mistlefoe", 5) <= w + 8 ? 5 : 4;
  ui_.snowText(x + w * 0.5f, y + 10, "Mistlefoe", cream, red, size, Align::Center);
  ui_.shadowText(x + w * 0.5f, y + 78, "Hide as a barrel. Honk like a goose.", cream, 1, Align::Center);
  y += 102;
  const std::string before = name_;
  const int old = color_;
  ui_.shadowText(x, y, "Your name", cream);
  ui_.textField("name", x, y + 16, w, name_, 14, "Your name");
  y += 64;
  const float cell = std::floor((w - 4 * 6) / 5);
  for (int i = 0; i < kColors; i++) {
    const float sx = x + float(i % 5) * (cell + 6), sy = y + float(i / 5) * 36;
    ui_.rect(sx, sy, cell, 31, i == color_ ? cream : ink);
    ui_.rect(sx + 3, sy + 3, cell - 6, 25, playerColor(i));
    if (ui_.clicked(sx, sy, cell, 34)) color_ = i;
  }
  if (before != name_ || old != color_) {
    saveSettings();
    net_.identify(token_, name_, color_);
  }

  if (tall) {
    y += 86;
  } else {
    x = ui_.right() - (x - ui_.left()) - w;
    y = ui_.top() + std::floor(std::max(40.0f, (usable - 226) * 0.5f));
  }
  const bool on = net_.online();
  const float half = std::floor((w - 8) * 0.5f);
  if (ui_.button(x, y, w, 46, "Quick play", red, redDark, on)) net_.send({{"t", "quick"}});
  y += 54;
  if (ui_.button(x, y, half, 38, "Create room", green, greenDark, on)) screen_ = Screen::Create, roomField_ = name_ + "'s village";
  if (ui_.button(x + half + 8, y, half, 38, "Join by code", green, greenDark, on)) screen_ = Screen::Join, codeField_.clear();
  y += 46;
  if (ui_.button(x, y, half, 38, "Public rooms", blue, blueDark, on)) screen_ = Screen::Browse, refresh_ = 0;
  if (ui_.button(x + half + 8, y, half, 38, "Upgrades", goldDark, kGoldLip, on)) screen_ = Screen::Shop;
  y += 46;
  if (ui_.button(x, y, half, 38, "How to play", panelLight, ink)) screen_ = Screen::HowTo;
  if (ui_.button(x + half + 8, y, half, 38, "Settings", panelLight, ink)) screen_ = Screen::Settings;
}

void Game::touchBrowse() {
  refresh_ -= 1 / 60.0f;
  if (refresh_ <= 0) refresh_ = 2, net_.send({{"t", "rooms"}});
  bool back = false;
  float x, w = std::min(460.0f, ui_.right() - ui_.left() - 20), y = sheet("browse", "Public rooms", w, blue, x, &back);
  if (net_.rooms.empty()) {
    ui_.text(x + w * 0.5f, y + 18, "No public rooms right now.", cream, 1, Align::Center);
    ui_.text(x + w * 0.5f, y + 36, "Start one and others can join it.", soft, 1, Align::Center);
    if (ui_.button(x + w * 0.5f - 90, y + 62, 180, 40, "Create room", green, greenDark)) screen_ = Screen::Create, createPublic_ = true, roomField_ = name_ + "'s village";
    y += 114;
  }
  for (auto& r : net_.rooms) {
    ui_.rect(x + 12, y, w - 24, 46, ui_.hit(x + 12, y, w - 24, 46) ? line : panelLight);
    ui_.text(x + 22, y + 9, r.name, cream);
    const bool waiting = r.phase == "lobby" || r.phase == "countdown";
    ui_.text(x + 22, y + 27, waiting ? "In the lobby" : r.phase == "results" ? "Finishing" : "Mid-round", waiting ? frost : soft);
    ui_.text(x + w - 94, y + 18, std::to_string(r.players) + " of " + std::to_string(r.max), gold, 1, Align::Right);
    if (ui_.button(x + w - 84, y + 5, 64, 36, "Join", green, greenDark)) net_.send({{"t", "join"}, {"code", r.code}});
    y += 52;
  }
  ui_.endScroll(y + 6);
  if (back) screen_ = Screen::Title;
}

void Game::touchCreate() {
  bool back = false;
  float x, w = std::min(360.0f, ui_.right() - ui_.left() - 20), y = sheet("create", "Create a room", w, green, x, &back);
  const float in = x + 18, wide = w - 36;
  ui_.textField("room", in, y + 6, wide, roomField_, 22, "Room name");
  y += 50;
  ui_.toggle(in, y, wide, "Public, listed for everyone", createPublic_);
  y += 42;
  ui_.stepper(in, y, wide, "Players at most", createMax_, 2, 16, std::to_string(createMax_));
  y += 42;
  ui_.stepper(in, y, wide, "Bots fill up to", createBots_, 0, 9, createBots_ ? std::to_string(createBots_) : "None");
  y += 48;
  y += ui_.paragraph(in, y, wide, createPublic_ ? "Bots give up their seats as people join." : "Only people with the code can join.", soft) + 6;
  if (ui_.button(in, y, wide, 44, "Create room", red, redDark, net_.online()))
    net_.send({{"t", "create"}, {"public", createPublic_}, {"name", roomField_}, {"max", createMax_}, {"bots", createBots_}});
  ui_.endScroll(y + 54);
  if (back) screen_ = Screen::Title;
}

void Game::touchJoin() {
  bool back = false;
  float x, w = std::min(320.0f, ui_.right() - ui_.left() - 20), y = sheet("join", "Join by code", w, red, x, &back);
  ui_.text(x + w * 0.5f, y + 4, invite_.empty() ? "Ask the host for their four letters." : "You have been invited to a village.", soft, 1, Align::Center);
  const bool enter = ui_.textField("code", x + 20, y + 26, w - 40, codeField_, 4, "Tap to type the code", true);
  const bool ready = codeField_.size() == 4 && net_.online();
  if (ui_.button(x + 20, y + 76, w - 40, 44, "Join", green, greenDark, ready) || (enter && ready)) net_.send({{"t", "join"}, {"code", codeField_}});
  ui_.endScroll(y + 130);
  if (back) screen_ = Screen::Title;
}

void Game::touchSettings(bool& open) {
  bool back = false;
  float x, w = std::min(340.0f, ui_.right() - ui_.left() - 20), y = sheet("settings", "Settings", w, blue, x, &back);
  const float in = x + 18, wide = w - 36;
  bool ch = ui_.stepper(in, y + 2, wide, "Sound", volume_, 0, 10, volume_ ? std::to_string(volume_) : "Off");
  ch |= ui_.stepper(in, y + 46, wide, "Music", music_, 0, 10, music_ ? std::to_string(music_) : "Off");
  ch |= ui_.stepper(in, y + 90, wide, "Pixel size", pixel_, 0, 6, pixel_ ? std::to_string(pixel_) : "Auto");
  if (ch) saveSettings();
  y += 134;
  if (platform_.canFullscreen()) {
    bool full = platform_.isFullscreen();
    if (ui_.toggle(in, y, wide, "Full screen", full)) platform_.setFullscreen(full);
    y += 42;
  }
  ui_.endScroll(y + 6);
  if (back) open = false;
}

void Game::touchHowTo(bool& open) {
  bool back = false;
  float x, w = std::min(560.0f, ui_.right() - ui_.left() - 20), y = sheet("how", "How to play", w, gold, x, &back);
  struct Row { Icon icon; const char* what; };
  auto rows = [&](const char* head, Color c, std::initializer_list<Row> list) {
    ui_.text(x + 18, y + 4, head, c);
    y += 24;
    for (auto& r : list) {
      ui_.rect(x + 18, y, 30, 28, ink);
      ui_.icon(r.icon, x + 22, y + 3, gold, 2);
      y += std::max(34.0f, ui_.paragraph(x + 60, y + 9, w - 82, r.what, cream) + 12);
    }
    y += 6;
  };
  if (in_.pad.on) {
    ui_.text(x + 18, y + 4, "With a controller", frost);
    y += 26;
    struct Line { Button a, b; const char* what; };
    for (auto& l : {Line{Button::A, Button::A, "Hop, and choose in menus"}, Line{Button::X, Button::X, "Hide as the nearest prop, or the one you aim at"},
                    Line{Button::B, Button::B, "Turn back into yourself, and go back in menus"}, Line{Button::Y, Button::Y, "Taunt"},
                    Line{Button::RT, Button::RT, "Throw a snowball. The right stick aims"}, Line{Button::LB, Button::RB, "Turn the camera"},
                    Line{Button::Left, Button::Right, "Tools: left, up and right"}, Line{Button::Down, Button::Down, "Turn your prop"}}) {
      ui_.badge(l.a, x + (l.a == l.b ? 38.0f : 28.0f), y + 7);
      if (l.a != l.b) ui_.badge(l.b, x + 50, y + 7);
      y += std::max(20.0f, ui_.paragraph(x + 68, y + 3, w - 90, l.what, cream) + 6);
    }
    y += 8;
  }
  rows("Everyone", frost, {{Icon::Person, "Drag on the left side to walk"}, {Icon::Hop, "Hop, also onto props"}, {Icon::TurnRight, "Turn the camera"}, {Icon::Note, "Taunt for coins"}});
  rows("Hiders", kHider, {{Icon::Hide, "Become the nearest prop, or tap the one you want"}, {Icon::Spin, "Turn your prop"}, {Icon::Person, "Turn back into yourself"}});
  rows("Seekers", kSeeker, {{Icon::Snowball, "Tap to throw a snowball there. Hold to keep throwing"}});
  for (auto* n : {"Hiders turn into props before the seekers open their eyes. Stay hidden until the clock runs out to win.",
                  "Every taunt earns coins, and more when a seeker is close. Louder taunts pay better and carry further.",
                  "Wasted snowballs cost a seeker warmth. At zero they stop to thaw. Hiders who are caught join the hunt."})
    y += ui_.paragraph(x + 18, y, w - 40, n, soft) + 8;
  ui_.endScroll(y + 4);
  if (back) open = false;
}

void Game::touchShop(bool* back, float top) {
  float x, w = std::min(560.0f, ui_.right() - ui_.left() - 20), y = sheet("shop", "Upgrades", w, seekTab_ ? red : green, x, back, top);
  const float half = std::floor((w - 32) * 0.5f);
  if (ui_.button(x + 12, y + 2, half, 36, "Seeker", seekTab_ ? red : panelLight, seekTab_ ? redDark : ink)) seekTab_ = true;
  if (ui_.button(x + 20 + half, y + 2, half, 36, "Hider", seekTab_ ? panelLight : green, seekTab_ ? ink : greenDark)) seekTab_ = false;
  y += 48;
  const float text = x + 68, wide = w - 68 - 104;
  for (auto& u : gameData().upgrades) {
    if (u.seeker != seekTab_) continue;
    const int lvl = net_.upgrade(u.id);
    // Measure first: narrow screens wrap the description.
    const float tall = 48 + 15 * std::ceil(ui_.textWidth(u.desc) / (wide * 0.92f));
    ui_.rect(x + 12, y, w - 24, tall, panelLight);
    ui_.rect(x + 20, y + 9, 38, 38, ink);
    ui_.icon(iconFor(u.id), x + 28, y + 17, lvl ? gold : dim, 2);
    ui_.text(text, y + 9, u.name, cream);
    for (int i = 0; i < 3; i++) ui_.rect(text + 8 + ui_.textWidth(u.name) + i * 10, y + 11, 7, 7, i < lvl ? gold : ink);
    float ty = y + 26;
    ty += ui_.paragraph(text, ty, wide, u.desc, soft);
    ui_.text(text, ty + 1, lvl ? statText(u, lvl - 1) : "Not owned yet", lvl ? frost : dim);
    if (buyButton(u, x + w - 98, y + std::floor((tall - 40) * 0.5f), 76, 40)) net_.send({{"t", "buy"}, {"id", u.id}});
    y += tall + 6;
  }
  ui_.endScroll(y + 2);
}

// --- in a room --------------------------------------------------------------------

void Game::touchHud(float dt) {
  worldLabels();
  const float mid = std::floor((ui_.left() + ui_.right()) * 0.5f), top = ui_.top() + 10;
  const bool results = net_.phase == Phase::Results;

  if (net_.phase != Phase::Lobby && !covered()) {
    int hidden = 0;
    for (auto& [id, p] : net_.players) hidden += p.role == Role::Hider;
    const std::string label = net_.phase == Phase::Countdown ? "Starting" : net_.phase == Phase::Hiding ? "Hiding time" : std::to_string(hidden) + " still hidden";
    const float w = std::max(104.0f, ui_.textWidth(label) + 24);
    ui_.panel(mid - w * 0.5f, top - 2, w, 58);
    ui_.awning(mid - w * 0.5f - 4, top - 6, w + 8, seeking() ? red : hiding() ? green : blue);
    const bool late = net_.phaseLeft < 11 && net_.phase == Phase::Hunt && std::fmod(net_.phaseLeft, 1.0f) > 0.5f;
    ui_.text(mid, top + 14, clockText(net_.phaseLeft), late ? kSeeker : cream, 2, Align::Center);
    ui_.text(mid, top + 40, label, soft, 1, Align::Center);
  }
  coinCounter(ui_.right() - 10, top);

  if (blindfolded() && !covered()) {
    ui_.text(mid, top + 64, "Eyes closed! The others are hiding.", cream, 1, Align::Center);
    touchShop(nullptr, 86);
  }
  if (!covered()) {
    if (net_.phase == Phase::Lobby && !chatting_) touchLobby(mid);
    if (!blindfolded()) taunting_ ? touchTaunts() : touchPads(dt);
    if (ui_.pad(ui_.left() + 10, top, 44, 40, Icon::Menu, "", kPad)) paused_ = true, taunting_ = false;
  }
  if (paused_) {
    touchPause();
  } else if (settingsOpen_) {
    touchSettings(settingsOpen_);
  } else if (howOpen_) {
    touchHowTo(howOpen_);
  } else if (peopleOpen_) {
    touchPeople();
  } else if (shopOpen_) {
    bool back = false;
    touchShop(&back, 30);
    shopOpen_ = !back;
  } else if (results) {
    touchResults();
  }
  if (!covered()) touchChat(mid);
}

void Game::touchLobby(float mid) {
  const bool tall = ui_.height() > ui_.width();
  const float w = 252, x = std::floor(mid - w * 0.5f), y = ui_.top() + (tall ? 96.0f : 12.0f);
  ui_.panel(x, y, w, 86);
  ui_.awning(x - 4, y - 5, w + 8, net_.isPublic ? blue : gold);
  ui_.text(x + 14, y + 20, net_.roomName, cream);
  ui_.text(x + w - 14, y + 20, std::to_string(net_.players.size()) + " here", soft, 1, Align::Right);
  if (ui_.button(x + 12, y + 38, 100, 38, copied_ > 0 ? "Link copied" : "Invite " + net_.code, panelLight, ink)) {
    const std::string link = platform_.inviteText(net_.code);
    if (!platform_.shareText(link)) platform_.copyText(link), copied_ = 1.5f;
  }
  if (self_ && self_->host) {
    if (ui_.button(x + 120, y + 38, w - 132, 38, "Start the round", red, redDark, net_.players.size() >= 2)) net_.send({{"t", "start"}});
  } else {
    ui_.text(x + 120 + (w - 132) * 0.5f, y + 52, net_.isPublic ? "Starting soon..." : "Waiting for host", soft, 1, Align::Center);
  }
  if (!threw_) ui_.shadowText(mid, y + 100, pad_.leads ? "Aim with the right stick, throw with the right trigger" : "Tap anywhere to throw a snowball", cream, 1, Align::Center);
  if (pad_.leads && !pad_.choosing) ui_.badge(Button::Up, x + w - 10, y + 38);
}

void Game::touchPads(float) {
  const float L = ui_.left() + 10, R = ui_.right() - 10, T = ui_.top() + 10, B = ui_.bottom() - 12;
  const bool tall = ui_.height() > ui_.width(), prop = ownProp() >= 0, lobby = !playing(), hunt = net_.phase == Phase::Hunt;
  auto press = [&](Key k) { in_.pressed[size_t(k)] = true; };
  auto badge = [&](Button b, float x, float y) {
    if (pad_.leads) ui_.badge(b, x, y);
  };

  // Joystick. It appears wherever the thumb lands.
  auto disc = [&](V2 c, float r, Color color) {
    for (float dy = -r; dy < r; dy += 2) {
      const float half = std::floor(std::sqrt(std::max(0.0f, r * r - (dy + 1) * (dy + 1))));
      ui_.rect(c.x - half, c.y + dy, half * 2, 2, color);
    }
  };
  const V2 rest{L + 62, B - 60}, base = stick_.on ? stick_.base : rest;
  if (!pad_.leads) disc(base, kStick, {ink.c, stick_.on ? 0.45f : 0.36f});
  if (!pad_.leads) disc({base.x + stick_.x * kStick * 0.62f, base.y - stick_.y * kStick * 0.62f}, 20, {cream.c, stick_.on ? 0.85f : 0.4f});
  if (!walked_ && !stick_.on && !pad_.leads) ui_.shadowText(rest.x, rest.y - 62, "Drag to walk", cream, 1, Align::Center);

  // Camera, under the coins.
  if (ui_.pad(R - 94, T + 34, 44, 40, Icon::TurnLeft, "", kPad)) press(Key::Q);
  if (ui_.pad(R - 44, T + 34, 44, 40, Icon::TurnRight, "", kPad)) press(Key::E);
  badge(Button::LB, R - 72, T + 74);
  badge(Button::RB, R - 22, T + 74);
  if (pad_.leads && pointer_.here) {
    // Where a snowball would go, or which prop is meant.
    const float s = float(ui_.scale()), px = std::floor(pointer_.x / s), py = std::floor(pointer_.y / s);
    for (int pass = 0; pass < 2; pass++) {
      const float o = pass ? 0.0f : 1.0f;
      const Color c = pass ? (target_.any ? gold : cream) : ink;
      for (float side : {-1.0f, 1.0f}) {
        ui_.rect(px - 1 + side * 9 - (4 - 1) * 0.5f - o, py - 1 - o, 5 + o * 2, 2 + o * 2, c);
        ui_.rect(px - 1 - o, py - 1 + side * 9 - (4 - 1) * 0.5f - o, 2 + o * 2, 5 + o * 2, c);
      }
    }
  }
  float fy = T + 84;
  for (auto& f : feed_) {
    ui_.shadowText(R - 2, fy, f.text, {f.color.c, clamp((6 - f.age) * 1.5f, 0, 1)}, 1, Align::Right);
    fy += 16;
  }

  // Right thumb.
  float edge = R;  // the tools go to the left of what is here
  if (hiding() || lobby) {
    const float big = 68;
    if (ui_.pad(R - big, B - big, big, big, Icon::Hide, lobby ? "Try on" : "Hide", hiding() ? green : kPad, target_.any)) press(Key::F);
    badge(Button::X, R - 8, B - big + 2);
    if (ui_.pad(R - big - 62, B - 54, 54, 54, Icon::Hop, "Hop", kPad)) press(Key::Space);
    badge(Button::A, R - big - 16, B - 52);
    if (prop) {
      if (ui_.pad(R - 48, B - big - 56, 48, 48, Icon::Spin, "Turn", kPad)) press(Key::R);
      if (ui_.pad(R - 104, B - big - 56, 48, 48, Icon::Person, "Undo", kPad)) press(Key::Shift);
      badge(Button::Down, R - 8, B - big - 54);
      badge(Button::B, R - 64, B - big - 54);
    }
    edge = R - big - 62;
  } else {
    if (ui_.pad(R - 60, B - 60, 60, 60, Icon::Hop, "Hop", kPad)) press(Key::Space);
    badge(Button::A, R - 8, B - 58);
    edge = R - 60;
  }
  if (lobby) return;

  // Tools and taunts.
  const float size = 48, gap = 6, wide = size * 4 + gap * 3;
  float x = tall ? R - wide : edge - 14 - wide, y = tall ? B - (hiding() ? 180.0f : 120.0f) : B - size;
  auto cooling = [&](float left, float total) {
    if (left > 0) {
      ui_.rect(x, y, size, std::floor(size * clamp(left / std::max(0.1f, total), 0, 1)), {ink.c, 0.6f});
      ui_.shadowText(x + size * 0.5f, y + 14, std::to_string(int(std::ceil(left))), gold, 1, Align::Center);
    }
    x += size + gap;
  };
  static const char* const shortName[][3] = {{"Blind", "Decoy", "Dash"}, {"Radar", "Freeze", "Cocoa"}};
  static const Key digits[] = {Key::N1, Key::N2, Key::N3};
  for (int i = 0; i < 3; i++) {
    auto* u = gameData().tool(seeking(), i + 1);
    const int lvl = net_.upgrade(u->id);
    const float left = net_.me.cooldown[i];
    if (ui_.pad(x, y, size, size, lvl ? iconFor(u->id) : Icon::Lock, shortName[seeking()][i], seeking() ? redDark : greenDark, lvl > 0 && left <= 0 && hunt)) press(digits[i]);
    static constexpr Button dpad[] = {Button::Left, Button::Up, Button::Right};
    badge(dpad[i], x + size - 8, y + 2);
    cooling(lvl ? left : 0, lvl ? float(u->cooldown[lvl - 1]) : 1);
  }
  if (ui_.pad(x, y, size, size, Icon::Note, "Taunt", seeking() ? redDark : greenDark)) press(Key::T);
  badge(Button::Y, x + size - 8, y + 2);
  cooling(net_.me.taunt, 7);

  // Condition, under the menu button.
  const float w = tall ? 112 : 132, sx = L, sy = T + 50;
  ui_.panel(sx, sy, w, 38);
  if (seeking()) {
    const bool cold = net_.me.chilled > 0;
    ui_.text(sx + 9, sy + 7, cold ? "Thawing: " + seconds(net_.me.chilled) : "Warmth", cold ? frost : cream);
    ui_.bar(sx + 10, sy + 24, w - 20, 7, net_.me.warmth / 100, net_.me.warmth > 35 ? Color(0xf08a3c) : blue);
  } else {
    const int p = ownProp();
    const float k = net_.me.hp / std::max(1.0f, net_.me.hpMax);
    ui_.text(sx + 9, sy + 7, p >= 0 ? gameData().props[p].name : "Not hidden yet", p >= 0 ? cream : kSeeker);
    ui_.bar(sx + 10, sy + 24, w - 20, 7, k, k > 0.35f ? green : red);
  }
  const float mid = std::floor((ui_.left() + ui_.right()) * 0.5f), my = std::floor(ui_.height() * 0.36f);
  if (net_.me.frozen > 0) ui_.shadowText(mid, my, "Frozen for " + seconds(net_.me.frozen), frost, 1, Align::Center);
  else if (net_.me.stunned > 0) ui_.shadowText(mid, my, "Snowblind!", white, 2, Align::Center);
  else if (seeking() && hunt && !threw_) ui_.shadowText(mid, my, pad_.leads ? "Aim with the right stick, throw with the right trigger" : "Tap anything suspicious to throw at it", cream, 1, Align::Center);
}

void Game::touchTaunts() {
  auto& ts = gameData().taunts;
  const int columns = ui_.height() > ui_.width() ? 1 : 2, lines = (int(ts.size()) + columns - 1) / columns;
  const float cell = 212, w = cell * columns + 6 * (columns - 1) + 20, h = 44 + float(lines) * 44;
  const float x = std::floor(ui_.right() - 10 - w), y = std::floor(ui_.bottom() - 12 - h);
  ui_.panel(x, y, w, h);
  const bool ready = net_.me.taunt <= 0;
  ui_.text(x + 14, y + 14, ready ? "Taunt" : "Taunt in " + seconds(net_.me.taunt), ready ? cream : dim);
  if (ui_.button(x + w - 66, y + 6, 56, 28, "Close", panelLight, ink)) taunting_ = false;
  if (hiding()) ui_.text(x + w - 76, y + 14, "x2 near a seeker", dim, 1, Align::Right);
  for (size_t i = 0; i < ts.size(); i++) {
    const float rx = x + 10 + float(int(i) % columns) * (cell + 6), ry = y + 40 + float(int(i) / columns) * 44;
    ui_.rect(rx, ry, cell, 40, ui_.hit(rx, ry, cell, 40) && ready ? line : panelLight);
    ui_.text(rx + 12, ry + 15, ts[i].name, ready ? cream : dim);
    for (int k = 0; k < 5; k++) ui_.rect(rx + 122 + k * 5, ry + 24 - k * 2, 3, 3 + k * 2.0f, ts[i].loud / 34 * 5 > k + 0.3f ? frost : ink);
    ui_.icon(Icon::Coin, rx + cell - 48, ry + 14, gold);
    ui_.text(rx + cell - 10, ry + 15, std::to_string(ts[i].coins), cream, 1, Align::Right);
    if (ready && ui_.clicked(rx, ry, cell, 40)) net_.send({{"t", "taunt"}, {"k", i}}), taunting_ = false;
  }
}

void Game::touchPause() {
  float x, w = 280, y = sheet("pause", "Menu", w, red, x, nullptr);
  const float in = x + 20, wide = w - 40, half = std::floor((wide - 8) * 0.5f);
  if (ui_.button(in, y + 2, wide, 40, "Keep playing", green, greenDark)) paused_ = false;
  if (ui_.button(in, y + 50, half, 38, "Upgrades", goldDark, kGoldLip)) paused_ = false, shopOpen_ = true, seekTab_ = !hiding();
  if (ui_.button(in + half + 8, y + 50, half, 38, "Who is here", panelLight, ink)) paused_ = false, peopleOpen_ = true;
  if (ui_.button(in, y + 96, half, 38, "How to play", panelLight, ink)) paused_ = false, howOpen_ = true;
  if (ui_.button(in + half + 8, y + 96, half, 38, "Settings", panelLight, ink)) paused_ = false, settingsOpen_ = true;
  if (ui_.button(in, y + 146, wide, 38, "Leave room", red, redDark)) leaveRoom();
  ui_.endScroll(y + 192);
}

void Game::touchPeople() {
  bool back = false;
  float x, w = std::min(360.0f, ui_.right() - ui_.left() - 20), y = sheet("people", "Who is here", w, blue, x, &back) + 4;
  for (auto& [id, p] : net_.players) {
    ui_.rect(x + 20, y + 1, 8, 8, playerColor(p.color));
    ui_.text(x + 36, y, p.name, id == net_.selfId ? gold : cream);
    ui_.text(x + w - 22, y, p.role == Role::Hider ? "Hiding" : p.role == Role::Seeker ? "Seeking" : p.bot ? "Bot" : "Ready", p.role == Role::Seeker ? kSeeker : soft, 1, Align::Right);
    y += 20;
  }
  ui_.endScroll(y + 4);
  if (back) peopleOpen_ = false;
}

void Game::touchResults() {
  const bool hidersWon = net_.winner == "hiders";
  float x, w = std::min(400.0f, ui_.right() - ui_.left() - 20), y = sheet("results", hidersWon ? "The hiders win!" : "Everyone was found!", w, hidersWon ? green : red, x, nullptr);
  ui_.text(x + w * 0.5f, y, "You earned " + std::to_string(self_ ? self_->earned : 0) + " coins. Next round in " + seconds(net_.phaseLeft), gold, 1, Align::Center);
  y += 24;
  std::vector<const PlayerInfo*> order;
  for (auto& [id, p] : net_.players) order.push_back(&p);
  std::sort(order.begin(), order.end(), [](auto* a, auto* b) { return a->earned > b->earned; });
  for (auto* p : order) {
    if (p->id == net_.selfId) ui_.rect(x + 10, y - 5, w - 22, 20, panelLight);
    ui_.rect(x + 18, y + 1, 8, 8, playerColor(p->color));
    ui_.text(x + 32, y, p->name, cream);
    ui_.text(x + std::floor(w * 0.48f), y, p->role == Role::Hider ? "Stayed hidden" : p->late ? "Joined late" : p->role == Role::Seeker ? "Seeking" : "", p->role == Role::Hider ? kHider : soft);
    ui_.icon(Icon::Coin, x + w - 62, y, gold);
    ui_.text(x + w - 20, y, std::to_string(p->earned), cream, 1, Align::Right);
    y += 20;
  }
  ui_.endScroll(y + 4);
}

void Game::touchChat(float mid) {
  const float L = ui_.left() + 10, T = ui_.top() + 10;
  float y = T + (net_.phase == Phase::Lobby ? (ui_.height() > ui_.width() ? 212.0f : 50.0f) : 98.0f);
  if (chatting_) {
    // At the top, clear of the keyboard.
    const float w = std::min(340.0f, ui_.right() - ui_.left() - 20), x = std::floor(mid - w * 0.5f);
    y = T + 66;
    ui_.panel(x - 6, y - 6, w + 12, 50);
    if (ui_.textField("chat", x, y, w, chatField_, 60, "Say something")) {
      if (!chatField_.empty()) net_.send({{"t", "chat"}, {"m", chatField_}});
      chatField_.clear();
      chatting_ = false;
    } else if (!ui_.typing()) {
      chatting_ = false;
    }
    y += 52;
  } else if (net_.chat) {
    // The keyboard only opens for a tap on a real text field, so one lies over the button.
    ui_.pad(L + 52, T, 44, 40, Icon::Chat, "", kPad);
    chatField_.clear();
    if (ui_.systemField("chat", L + 52, T, 44, 40, chatField_, 60).focused) chatting_ = true, taunting_ = false;
  }
  std::vector<const ChatLine*> lines;
  for (auto it = chat_.rbegin(); it != chat_.rend() && lines.size() < 4 && (chatting_ || it->age < 6); ++it) lines.push_back(&*it);
  for (auto it = lines.rbegin(); it != lines.rend(); ++it, y += 16) {
    const ChatLine& c = **it;
    const float a = chatting_ ? 1 : clamp((6 - c.age) * 1.5f, 0, 1);
    float x = L + 2;
    if (!c.from.empty()) {
      ui_.shadowText(x, y, c.from, {mix(playerColor(c.color), {1, 1, 1}, 0.35f), a});
      x += ui_.textWidth(c.from) + 8;
    }
    ui_.shadowText(x, y, c.text, {c.from.empty() ? soft.c : cream.c, a});
  }
}

}  // namespace mf

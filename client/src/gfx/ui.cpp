#include "gfx/ui.h"

#include <algorithm>
#include <cstring>

#include "core/data.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#include <stb_truetype.h>
#pragma clang diagnostic pop

namespace mf {

namespace {
constexpr int kAtlas = 256;
constexpr float kFontEm = 18.667f;  // the size at which Jersey 10 lands exactly on its pixel grid
constexpr int kAscent = 15, kCap = 10;

const char* const kIcons[] = {
    // Coin
    "...#####..." "..#######.." ".###...###." "###..#..###" "##..###..##" "##..###..##" "##..###..##" "###..#..###" ".###...###." "..#######.." "...#####...",
    // Radar
    "...#####..." ".##.....##." ".#..###..#." "#..#...#..#" "#.#..#..#.#" "#.#.###.#.#" "#.#..#..#.#" "#..#...#..#" ".#..###..#." ".##.....##." "...#####...",
    // Freeze
    ".....#....." "..#..#..#.." "...#.#.#..." ".#..###..#." "..#.###.#.." "###########" "..#.###.#.." ".#..###..#." "...#.#.#..." "..#..#..#.." ".....#.....",
    // Cocoa
    "..#...#...." "...#...#..." "..#...#...." "..........." "########..." "########.##" "########..#" "########..#" "########.##" "########..." ".######....",
    // Mittens
    "...####...." "..######..." "..######..." "..######..." "#.######..." "########..." ".#######..." "..######..." "..........." "..######..." "..######...",
    // Stun
    ".....#....." "#....#....#" ".#..###..#." "..#######.." "..##...##.." "####...####" "..##...##.." "..#######.." ".#..###..#." "#....#....#" ".....#.....",
    // Decoy
    ".######...." ".#....#...." ".#....#...." ".#....#####" ".#....#...#" ".######.#.#" "....#.....#" "....#.#.#.#" "....#.....#" "....#######" "...........",
    // Dash
    "......###.." ".....###..." "....###...." "...###....." "..########." ".########.." "....###...." "...###....." "..###......" ".##........" ".#.........",
    // Varnish
    ".#########." ".#...#####." ".#...#####." ".#...#####." ".#...#####." ".#####...#." ".#####...#." "..####..#.." "...###.#..." "....###...." ".....#.....",
    // Crown
    "..........." "#....#....#" "#...###...#" "##..###..##" "###########" "###########" "###########" ".#########." "..........." ".#########." "...........",
    // Clock
    "...#####..." ".##.....##." ".#...#...#." "#....#....#" "#....#....#" "#....####.#" "#.........#" "#.........#" ".#.......#." ".##.....##." "...#####...",
    // Note
    "....#######" "....#######" "....#.....#" "....#.....#" "....#.....#" "....#.....#" ".####..####" "#####.#####" "#####.#####" ".###...###." "...........",
    // Lock
    "...#####..." "..##...##.." "..#.....#.." "..#.....#.." ".#########." ".#########." ".####.####." ".####.####." ".#########." ".#########." "...........",
    // Snowball
    "...#####..." ".#########." ".###..####." "###..######" "###.#######" "###########" "###########" "##########." ".########.." ".#######..." "...####....",
    // Menu
    "..........." ".#########." ".#########." "..........." "..........." ".#########." ".#########." "..........." "..........." ".#########." ".#########.",
    // Hop
    ".....#....." "....###...." "...#####..." "..#######.." ".#########." "....###...." "....###...." "....###...." "..........." ".#########." "...........",
    // TurnLeft
    "...#......." "..##......." ".########.." "..##....##." "...#.....##" ".........##" ".........##" "........##." "..#######.." "..######..." "...........",
    // TurnRight
    ".......#..." ".......##.." "..########." ".##....##.." "##.....#..." "##........." "##........." ".##........" "..#######.." "...######.." "...........",
    // Hide
    "..#######.." ".#.......#." ".#########." ".#.#...#.#." ".#.#...#.#." ".#.#...#.#." ".#.#...#.#." ".#########." ".#.......#." "..#######.." "...........",
    // Person
    "....###...." "...#####..." "...#####..." "....###...." "..#######.." ".#########." ".##.###.##." ".##.###.##." "....###...." "...##.##..." "...##.##...",
    // Spin
    "...#####..." "..#######.." "..#######.." "...#####..." "..........." "..#.....#.." ".##.....##." "###########" ".##.....##." "..#.....#.." "...........",
    // Chat
    ".#########." "###########" "###########" "##.##.##.##" "###########" "###########" ".#########." "...###....." "...##......" "...#......." "...........",
};
constexpr int kIconSize = 11;
static_assert(sizeof(kIcons) / sizeof(kIcons[0]) == size_t(Icon::Count));

uint32_t pack(Color c) {
  auto b = [](float v) { return uint32_t(clamp(v, 0, 1) * 255 + 0.5f); };
  return b(c.a) << 24 | b(c.c.b) << 16 | b(c.c.g) << 8 | b(c.c.r);
}
Color lighten(Color c, float k) { return {mix(c.c, {1, 1, 1}, k), c.a}; }
}  // namespace

Icon iconFor(const std::string& id) {
  static const std::pair<const char*, Icon> t[] = {{"radar", Icon::Radar}, {"freeze", Icon::Freeze}, {"cocoa", Icon::Cocoa}, {"mittens", Icon::Mittens},
                                                   {"stun", Icon::Stun}, {"decoy", Icon::Decoy}, {"dash", Icon::Dash}, {"varnish", Icon::Varnish}};
  for (auto& [n, i] : t)
    if (id == n) return i;
  return Icon::Note;
}

void Ui::init(Renderer& r) {
  std::vector<uint8_t> px(kAtlas * kAtlas);
  int cx = 4, cy = 0, row = 0;
  for (int y = 0; y < 3; y++)
    for (int x = 0; x < 3; x++) px[y * kAtlas + x] = 255;
  whiteU_ = whiteV_ = 1.5f / kAtlas;

  auto place = [&](int w, int h) {
    if (cx + w + 1 > kAtlas) cx = 0, cy += row + 1, row = 0;
    row = std::max(row, h);
    int x = cx;
    cx += w + 1;
    return std::pair{x, cy};
  };
  auto finish = [&](Glyph& g, int x, int y) {
    g.u0 = float(x) / kAtlas, g.v0 = float(y) / kAtlas;
    g.u1 = float(x + g.w) / kAtlas, g.v1 = float(y + g.h) / kAtlas;
    g.top.assign(g.w, -1);
    for (int i = 0; i < g.w; i++)
      for (int j = g.h - 1; j >= 0; j--)
        if (px[(y + j) * kAtlas + x + i]) g.top[i] = int8_t(j);
  };

  Blob font = embedded("Jersey10-Regular.ttf");
  stbtt_fontinfo info;
  stbtt_InitFont(&info, font.data, 0);
  float s = stbtt_ScaleForMappingEmToPixels(&info, kFontEm);
  for (int c = 32; c < 127; c++) {
    int adv, lsb, x0, y0, x1, y1;
    stbtt_GetCodepointHMetrics(&info, c, &adv, &lsb);
    stbtt_GetCodepointBitmapBox(&info, c, s, s, &x0, &y0, &x1, &y1);
    Glyph g{0, 0, 0, 0, x0, kAscent + y0 - (kAscent - kCap), x1 - x0, y1 - y0, int(std::lround(adv * s)), {}};
    auto [x, y] = place(g.w, g.h);
    if (g.w > 0 && g.h > 0) stbtt_MakeCodepointBitmap(&info, &px[y * kAtlas + x], g.w, g.h, kAtlas, s, s, c);
    for (int j = 0; j < g.h; j++)
      for (int i = 0; i < g.w; i++) {
        auto& p = px[(y + j) * kAtlas + x + i];
        p = p > 127 ? 255 : 0;
      }
    finish(g, x, y);
    glyphs_.push_back(g);
  }
  for (auto* art : kIcons) {
    Glyph g{0, 0, 0, 0, 0, 0, kIconSize, kIconSize, kIconSize, {}};
    auto [x, y] = place(g.w, g.h);
    for (int j = 0; j < kIconSize; j++)
      for (int i = 0; i < kIconSize; i++) px[(y + j) * kAtlas + x + i] = art[j * kIconSize + i] == '#' ? 255 : 0;
    finish(g, x, y);
    icons_.push_back(g);
  }
  r.setUiAtlas(px, kAtlas, kAtlas);
}

void Ui::begin(const Input& in, int fbw, int fbh, float dt) {
  in_ = in;
  time_ += dt;
  touch_ = in.touch;
  if (touch_) {
    const float shorter = float(std::min(fbw, fbh));
    s_ = std::max(1, int(std::lround(in.density * (shorter / in.density >= 600 ? 1.35f : 1.0f))));
    while (s_ > 1 && shorter / s_ < 250) s_--;
  } else {
    s_ = std::max(1, std::min(fbh / 440, fbw / 720));
  }
  w_ = fbw / s_, h_ = fbh / s_;
  if (touch_) {
    left_ = std::ceil(in.insetLeft / s_), top_ = std::ceil(in.insetTop / s_);
    right_ = std::ceil(in.insetRight / s_), bottom_ = std::ceil(in.insetBottom / s_);
    dt_ = dt;
    const float y = in.mouseY / s_;
    dragY_ = held_ && in.mouseDown ? y - my_ : 0;
    held_ = in.mouseDown;
    if (!scrollSeen_) scrollId_.clear();
    scrollSeen_ = false;
    lastSolids_.swap(solids_);
    solids_.clear();
    std::erase_if(consumed_, [&](long id) { return std::none_of(in.fingers.begin(), in.fingers.end(), [&](const Finger& f) { return f.id == id && !f.pressed; }); });
  }
  mx_ = in.mouseX / s_, my_ = in.mouseY / s_;
  verts_.clear();
  idx_.clear();
  over_ = false;
  interactive_ = true;
  playstation_ = in.pad.playstation;
  choose();
  if (in_.mousePressed) focus_.clear();
}

void Ui::navigate(int screen, int dx, int dy, bool press, float scroll) {
  navigating_ = true;
  if (screen != choiceScreen_) choiceScreen_ = screen, chosen_ = false, choices_.clear();  // those are the old screen's
  moveX_ = dx, moveY_ = dy, choicePress_ = press, push_ = scroll;
}

// Finds the selected widget among those of the last frame, and moves on from it.
void Ui::choose() {
  lastChoices_.swap(choices_);
  choices_.clear();
  const bool on = navigating_ && !lastChoices_.empty();
  if (!on) {
    chosen_ = navigating_ = false;
    return;
  }
  navigating_ = false;  // until it is asked for again
  auto middle = [](const Rect& r) { return V2{r.x + r.w * 0.5f, r.y + r.h * 0.5f}; };
  if (chosen_) {
    // The same widget, or whatever has taken its place.
    const V2 at = middle(choice_.r);
    float best = 40;
    const Choice* same = nullptr;
    for (auto& c : lastChoices_) {
      const V2 m = middle(c.r);
      const float d = std::hypot(m.x - at.x, m.y - at.y);
      if (c.scrolls == choice_.scrolls && d < best) best = d, same = &c;
    }
    chosen_ = same;
    if (same) choice_ = *same;
  }
  if (!chosen_) {
    // The largest is what the screen is for.
    chosen_ = true;
    choice_ = lastChoices_[0];
    for (auto& c : lastChoices_)
      if (c.r.w * c.r.h > choice_.r.w * choice_.r.h + 1) choice_ = c;
  } else if (moveX_ || moveY_) {
    Rect from = shown(choice_);
    // Scrolled out of sight, it counts as being at the edge it left by.
    if (choice_.scrolls) from.y = std::max(choiceClip_.y, std::min(from.y, choiceClip_.y + choiceClip_.h - from.h));
    const V2 a = middle(from);
    float best = 1e9f;
    const Choice* next = nullptr;
    for (auto& c : lastChoices_) {
      const Rect r = shown(c);
      const V2 b = middle(r);
      const float along = moveX_ ? (b.x - a.x) * float(moveX_) : (b.y - a.y) * float(moveY_);
      if (along < 3) continue;
      const float gap = moveX_ ? std::max({0.0f, r.y - (from.y + from.h), from.y - (r.y + r.h)}) : std::max({0.0f, r.x - (from.x + from.w), from.x - (r.x + r.w)});
      const float aside = moveX_ ? std::fabs(b.y - a.y) : std::fabs(b.x - a.x);
      if (moveX_ && gap > 0) continue;  // sideways stays in the row
      if (const float score = along + gap * 3 + aside * 0.3f; score < best) best = score, next = &c;
    }
    if (next) choice_ = *next;
    else push_ += float(moveY_) * 60;  // nothing more to select, but maybe to read
  }
  pointAtChoice();
  in_.mousePressed = choicePress_;
  in_.mouseDown = false;
}

void Ui::pointAtChoice() {
  const Rect r = shown(choice_);
  mx_ = r.x + r.w * 0.5f, my_ = r.y + r.h * 0.5f;
}

void Ui::drawChoice() {
  if (!chosen_) return;
  Rect r = shown(choice_);
  if (choice_.scrolls) clip_ = choiceClip_, clipping_ = true;
  const float out = 3 + std::floor(std::fmod(time_, 0.8f) * 2.5f);
  frame(r.x - out, r.y - out, r.w + out * 2, r.h + out * 2, theme::gold, 2);
  clipping_ = false;
}

void Ui::badge(Button b, float x, float y) {
  static const char* const names[] = {"A", "B", "X", "Y", "LB", "RB", "LT", "RT", "^", "v", "<", ">", "Menu", "View"};
  static const char* const sony[] = {"", "", "", "", "L1", "R1", "L2", "R2", "^", "v", "<", ">", "Options", "Create"};
  static constexpr Color face[] = {0x7fd08f, 0xff8a80, 0x8fb4ff, 0xf0b440};
  static const char* const shapes[] = {"#.....#.#...#...#.#.....#.....#.#...#...#.#.....#", "..###...#...#.#.....##.....##.....#.#...#...###..",
                                       "########.....##.....##.....##.....##.....########", "...#......#.....#.#....#.#...#...#..#...#.#######"};
  const size_t i = size_t(b);
  const std::string name = playstation_ ? sony[i] : names[i];
  const float w = name.empty() ? 15 : std::max(15.0f, textWidth(name) + 8);
  x = std::floor(x - w * 0.5f), y = std::floor(y - 7.5f);
  rect(x + 1, y - 1, w - 2, 17, theme::ink);
  rect(x - 1, y + 1, w + 2, 13, theme::ink);
  const Color c = i < 4 ? face[i] : theme::cream;
  if (name.empty()) {
    for (int k = 0; k < 49; k++)
      if (shapes[i][k] == '#') rect(x + 4 + float(k % 7), y + 4 + float(k / 7), 1, 1, c);
  } else {
    text(x + w * 0.5f, y + 4, name, c, 1, Align::Center);
  }
}

void Ui::quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c) {
  if (verts_.size() > 65000 || c.a <= 0) return;
  if (clipping_) {
    x = std::floor(x), y = std::floor(y);
    const float x0 = std::max(x, clip_.x), y0 = std::max(y, clip_.y), x1 = std::min(x + w, clip_.x + clip_.w), y1 = std::min(y + h, clip_.y + clip_.h);
    if (x1 <= x0 || y1 <= y0) return;
    const float du = (u1 - u0) / w, dv = (v1 - v0) / h;
    u1 = u0 + (x1 - x) * du, v1 = v0 + (y1 - y) * dv;
    u0 += (x0 - x) * du, v0 += (y0 - y) * dv;
    x = x0, y = y0, w = x1 - x0, h = y1 - y0;
  }
  uint16_t b = uint16_t(verts_.size());
  uint32_t k = pack(c);
  float X0 = std::floor(x) * s_, Y0 = std::floor(y) * s_, X1 = X0 + w * s_, Y1 = Y0 + h * s_;
  verts_.push_back({X0, Y0, u0, v0, k});
  verts_.push_back({X1, Y0, u1, v0, k});
  verts_.push_back({X1, Y1, u1, v1, k});
  verts_.push_back({X0, Y1, u0, v1, k});
  for (int i : {0, 1, 2, 0, 2, 3}) idx_.push_back(uint16_t(b + i));
}

void Ui::rect(float x, float y, float w, float h, Color c) { quad(x, y, w, h, whiteU_, whiteV_, whiteU_, whiteV_, c); }

void Ui::frame(float x, float y, float w, float h, Color c, int t) {
  rect(x, y, w, t, c);
  rect(x, y + h - t, w, t, c);
  rect(x, y + t, t, h - 2 * t, c);
  rect(x + w - t, y + t, t, h - 2 * t, c);
}

void Ui::panel(float x, float y, float w, float h, Color fill) {
  rect(x + 2, y + 4, w, h, {0x120d1f, 0.45f});
  rect(x + 2, y, w - 4, h, theme::ink);
  rect(x, y + 2, w, h - 4, theme::ink);
  rect(x + 2, y + 2, w - 4, h - 4, fill);
  rect(x + 3, y + 2, w - 6, 1, theme::line);
  if (hit(x, y, w, h)) over_ = true;
  solid(x, y, w, h);
}

// The market stalls' cloth, scallops and all.
void Ui::awning(float x, float y, float w, Color cloth) {
  int n = std::max(3, int(w / 13)) | 1;
  float px = x;
  for (int i = 0; i < n; i++) {
    float nx = std::floor(x + w * (i + 1) / n), sw = nx - px;
    Color c = i % 2 ? theme::cream : cloth;
    Color dark = i % 2 ? Color(0xd8c3b4) : Color(mix(cloth.c, {0.1f, 0.05f, 0.15f}, 0.35f));
    rect(px, y, sw, 10, c);
    rect(px, y + 10, sw, 1, dark);
    rect(px, y + 11, sw, 3, c);
    rect(px + 1, y + 14, sw - 2, 2, c);
    rect(px + 3, y + 16, sw - 6, 1, dark);
    px = nx;
  }
  rect(x, y - 1, w, 2, theme::white);  // a line of snow along the pole
  for (int i = 0; i < int(w / 9); i++)
    if ((i * 7 + 3) % 5 < 3) rect(x + i * 9.0f, y + 1, 7, (i * 5) % 3 + 1.0f, theme::white);
}

float Ui::textWidth(const std::string& s, int size) const {
  int w = 0;
  for (char c : s)
    if (c >= 32 && c < 127) w += glyphs_[c - 32].adv;
  return float(w * size);
}

void Ui::text(float x, float y, const std::string& s, Color c, int size, Align a) {
  if (a != Align::Left) x -= textWidth(s, size) * (a == Align::Center ? 0.5f : 1.0f);
  x = std::floor(x);
  for (char ch : s) {
    if (ch < 32 || ch >= 127) continue;
    auto& g = glyphs_[ch - 32];
    if (g.w > 0) quad(x + g.x * size, y + g.y * size, float(g.w * size), float(g.h * size), g.u0, g.v0, g.u1, g.v1, c);
    x += g.adv * size;
  }
}

void Ui::shadowText(float x, float y, const std::string& s, Color c, int size, Align a) {
  for (V2 o : {V2{1, 0}, V2{-1, 0}, V2{0, 1}, V2{0, -1}, V2{1, 1}, V2{0, 2}}) text(x + o.x * size, y + o.y * size, s, {theme::ink.c, c.a * 0.85f}, size, a);
  text(x, y, s, c, size, a);
}

void Ui::snowText(float x, float y, const std::string& s, Color face, Color edge, int size, Align a) {
  if (a != Align::Left) x -= textWidth(s, size) * (a == Align::Center ? 0.5f : 1.0f);
  x = std::floor(x);
  for (int d = 3; d > 0; d--) text(x, y + d * size * 0.5f + size * 0.5f, s, d == 3 ? theme::ink : edge, size);
  for (V2 o : {V2{1, 0}, V2{-1, 0}, V2{0, -1}, V2{1, 2}, V2{-1, 2}}) text(x + o.x * size, y + o.y * size, s, theme::ink, size);
  text(x, y + size, s, edge, size);
  text(x, y, s, face, size);
  // Snow settles on the topmost pixel of every column.
  uint32_t seed = 5;
  for (char ch : s) {
    if (ch < 32 || ch >= 127) continue;
    auto& g = glyphs_[ch - 32];
    for (int i = 0; i < g.w; i++) {
      seed = seed * 1103515245 + 12345;
      if (g.top[i] < 0) continue;
      int deep = int((seed >> 16) % 3);
      float gx = x + (g.x + i) * size, gy = y + (g.y + g.top[i]) * size;
      rect(gx, gy - size, float(size), float(size * (deep ? 2 : 3)), theme::white);
      if (deep == 1) rect(gx, gy + size, float(size), float(size) * 0.5f, 0xcfe0f5);
    }
    x += g.adv * size;
  }
}

float Ui::paragraph(float x, float y, float w, const std::string& s, Color c) {
  std::string line, word;
  float top = y;
  auto flush = [&] {
    if (!line.empty()) text(x, y, line, c), y += 15;
    line.clear();
  };
  auto add = [&] {
    if (word.empty()) return;
    std::string next = line.empty() ? word : line + " " + word;
    if (textWidth(next) > w) flush(), next = word;
    line = next;
    word.clear();
  };
  for (char ch : s) ch == ' ' ? add() : word.push_back(ch);
  add();
  flush();
  return y - top;
}

void Ui::icon(Icon i, float x, float y, Color c, int size) {
  auto& g = icons_[size_t(i)];
  quad(x, y, float(g.w * size), float(g.h * size), g.u0, g.v0, g.u1, g.v1, c);
}

void Ui::bar(float x, float y, float w, float h, float v, Color c) {
  rect(x - 2, y - 2, w + 4, h + 4, theme::ink);
  rect(x, y, w, h, theme::panelLight);
  float f = std::floor(clamp(v, 0, 1) * w);
  rect(x, y, f, h, c);
  rect(x, y, f, 2, lighten(c, 0.35f));
}

bool Ui::covers(float x, float y) const {
  return std::any_of(lastSolids_.begin(), lastSolids_.end(), [&](const Rect& r) { return r.has(x, y); });
}

bool Ui::consumed(long finger) const { return std::find(consumed_.begin(), consumed_.end(), finger) != consumed_.end(); }

bool Ui::pad(float x, float y, float w, float h, Icon i, const std::string& label, Color face, bool enabled) {
  const Rect r{x - 3, y - 3, w + 6, h + 6};
  solid(r.x, r.y, r.w, r.h);
  bool hit = false, held = false;
  for (auto& f : in_.fingers) {
    if (!r.has(f.startX / s_, f.startY / s_)) continue;
    held |= f.down;
    if (f.pressed && !consumed(f.id)) hit = true, consumed_.push_back(f.id);
  }
  if (!enabled) face = theme::panel;
  const float a = enabled ? 0.92f : 0.6f, d = held && enabled ? 2 : 0;
  rect(x - 1, y + 1, w + 2, h - 2, {theme::ink.c, a});
  rect(x + 1, y - 1, w - 2, 2, {theme::ink.c, a});
  rect(x + 1, y + h - 1, w - 2, 2, {theme::ink.c, a});
  rect(x, y + d, w, h - d, {held && enabled ? lighten(face, 0.2f).c : face.c, a});
  if (enabled) rect(x + 1, y + d, w - 2, 1, lighten(face, 0.45f));
  const int size = w >= 60 ? 3 : 2;
  const float art = float(kIconSize * size), gap = label.empty() ? 0 : 14;
  icon(i, x + std::floor((w - art) * 0.5f), y + d + std::floor((h - art - gap) * 0.5f), enabled ? theme::cream : theme::dim, size);
  if (!label.empty()) shadowText(x + w * 0.5f, y + d + std::floor((h + art - gap) * 0.5f) + 3, label, enabled ? theme::cream : theme::dim, 1, Align::Center);
  return hit && enabled;
}

FieldEdit Ui::systemField(const char* id, float x, float y, float w, float h, std::string& value, size_t max, bool upper) {
  if (!touch_ || !platform || !interactive_) return {};
  if (clipping_ && (y < clip_.y || y + h > clip_.y + clip_.h)) return {};
  const float s = float(s_);
  FieldEdit e = platform->editField(id, x * s, y * s, w * s, h * s, value, max, upper);
  if (e.focused) focus_ = id;
  else if (focus_ == id) focus_.clear();
  return e;
}

float Ui::beginScroll(const char* id, float x, float y, float w, float h) {
  if (scrollId_ != id) scrollId_ = id, scroll_ = scrollSpeed_ = scrollContent_ = 0;
  scrollSeen_ = true;
  const float most = std::max(0.0f, scrollContent_ - h);
  if (held_ && hit(x, y, w, h)) {
    scroll_ -= dragY_;
    if (dt_ > 0) scrollSpeed_ = scrollSpeed_ * 0.6f - dragY_ / dt_ * 0.4f;
  } else {
    scroll_ += scrollSpeed_ * dt_;
    scrollSpeed_ *= std::exp(-4 * dt_);
  }
  if (chosen_) {
    scroll_ += push_;
    // Keep the selected widget in sight, unless this is about reading past it.
    if (choice_.scrolls && push_ == 0 && (moveX_ || moveY_ || choicePress_))
      scroll_ = std::min(std::max(scroll_, choice_.r.y + choice_.r.h + 8 - (y + h)), choice_.r.y - 8 - y);
    push_ = 0, scrollSpeed_ = 0;
  }
  if (scroll_ <= 0 || scroll_ >= most) scrollSpeed_ = 0;
  scroll_ = clamp(scroll_, 0, most);
  clip_ = choiceClip_ = {x, y, w, h};
  if (chosen_ && choice_.scrolls) pointAtChoice();
  clipping_ = true;
  return y - std::floor(scroll_);
}

void Ui::endScroll(float yEnd) {
  clipping_ = false;
  scrollContent_ = yEnd - (clip_.y - std::floor(scroll_));
  if (scrollContent_ <= clip_.h + 1) return;
  const float bar = std::max(20.0f, std::floor(clip_.h * clip_.h / scrollContent_));
  rect(clip_.x + clip_.w - 4, clip_.y, 3, clip_.h, theme::ink);
  rect(clip_.x + clip_.w - 4, clip_.y + std::floor((clip_.h - bar) * scroll_ / (scrollContent_ - clip_.h)), 3, bar, theme::soft);
}

bool Ui::hit(float x, float y, float w, float h) {
  if (clipping_ && !clip_.has(mx_, my_)) return false;
  return mx_ >= x && my_ >= y && mx_ < x + w && my_ < y + h;
}

bool Ui::clicked(float x, float y, float w, float h) {
  solid(x, y, w, h);
  offer(x, y, w, h);
  if (!hit(x, y, w, h)) return false;
  over_ = true;
  if (!interactive_ || !in_.mousePressed) return false;
  if (onClick) onClick();
  return true;
}

bool Ui::button(float x, float y, float w, float h, const std::string& label, Color face, Color lip, bool enabled) {
  bool hot = enabled && interactive_ && hit(x, y, w, h);
  bool held = hot && in_.mouseDown;
  if (hit(x, y, w, h)) over_ = true;
  solid(x, y, w, h);
  if (!enabled) face = theme::panelLight, lip = theme::panel;
  float d = held ? 2 : 0;
  rect(x + 1, y - 1 + d, w - 2, h + 2 - d, theme::ink);
  rect(x - 1, y + 1 + d, w + 2, h - 2 - d, theme::ink);
  rect(x, y + d, w, h - d, lip);
  rect(x, y + d, w, h - 3, hot ? lighten(face, 0.14f) : face);
  rect(x + 1, y + d, w - 2, 1, lighten(face, hot ? 0.5f : 0.3f));
  text(x + w * 0.5f, y + std::floor((h - 3 - kCap) * 0.5f) + d, label, enabled ? theme::white : theme::dim, 1, Align::Center);
  return enabled && clicked(x, y, w, h);
}

bool Ui::textField(const char* id, float x, float y, float w, std::string& value, size_t max, const char* hint, bool upper) {
  const float h = touch_ ? 38 : 24, ty = y + std::floor((h - kCap) * 0.5f);
  FieldEdit edit;
  if (touch_) {
    edit = systemField(id, x, y, w, h, value, max, upper);
    offer(x, y, w, h);
    if (chosen_ && in_.mousePressed && hit(x, y, w, h)) platform->openField(id);
  }
  else if (clicked(x, y, w, h)) focus_ = id;
  bool on = focus_ == id && interactive_, enter = edit.enter;
  if (on && !touch_) {
    for (char c : in_.text)
      if (value.size() < max && c >= 32 && c < 127) value.push_back(upper ? char(std::toupper(c)) : c);
    if (in_.wasPressed(Key::Backspace) && !value.empty()) value.pop_back();
    enter = in_.wasPressed(Key::Enter);
  }
  rect(x - 1, y - 1, w + 2, h + 2, on ? theme::gold : theme::line);
  rect(x, y, w, h, theme::ink);
  if (value.empty() && !on) text(x + 8, ty, hint, theme::dim);
  else text(x + 8, ty, value, theme::cream);
  if (on && std::fmod(time_, 1.0f) < 0.55f) rect(x + 9 + textWidth(value), ty - 2, 2, 14, theme::gold);
  return enter;
}

bool Ui::toggle(float x, float y, float w, const std::string& label, bool& v) {
  const float tall = touch_ ? 40 : 24;
  y += (tall - 24) * 0.5f;
  text(x, y + 7, label, theme::cream);
  float bx = x + w - 38;
  rect(bx - 1, y + 2, 40, 20, theme::ink);
  rect(bx, y + 3, 38, 18, v ? theme::green : theme::panelLight);
  rect(v ? bx + 21 : bx + 1, y + 4, 16, 16, theme::cream);
  if (!clicked(x, y - (tall - 24) * 0.5f, w, tall)) return false;
  v = !v;
  return true;
}

bool Ui::stepper(float x, float y, float w, const std::string& label, int& v, int lo, int hi, const std::string& shown) {
  if (touch_) {
    const float bx = x + w - 136;
    const int old = v;
    text(x, y + 15, label, theme::cream);
    if (button(bx, y + 1, 42, 38, "-", theme::panelLight, theme::ink, v > lo)) v--;
    text(bx + 68, y + 15, shown, theme::gold, 1, Align::Center);
    if (button(bx + 94, y + 1, 42, 38, "+", theme::panelLight, theme::ink, v < hi)) v++;
    return v != old;
  }
  text(x, y + 7, label, theme::cream);
  float bx = x + w - 112;
  int old = v;
  if (button(bx, y + 1, 22, 22, "-", theme::panelLight, theme::ink, v > lo)) v--;
  text(bx + 56, y + 7, shown, theme::gold, 1, Align::Center);
  if (button(bx + 90, y + 1, 22, 22, "+", theme::panelLight, theme::ink, v < hi)) v++;
  return v != old;
}

}  // namespace mf

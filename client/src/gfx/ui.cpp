#include "gfx/ui.h"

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
  s_ = std::max(1, std::min(fbh / 440, fbw / 720));
  w_ = fbw / s_, h_ = fbh / s_;
  mx_ = in.mouseX / s_, my_ = in.mouseY / s_;
  verts_.clear();
  idx_.clear();
  over_ = false;
  interactive_ = true;
  if (in.mousePressed) focus_.clear();
}

void Ui::quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c) {
  if (verts_.size() > 65000 || c.a <= 0) return;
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

bool Ui::hit(float x, float y, float w, float h) { return mx_ >= x && my_ >= y && mx_ < x + w && my_ < y + h; }

bool Ui::clicked(float x, float y, float w, float h) {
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
  const float h = 24;
  if (clicked(x, y, w, h)) focus_ = id;
  bool on = focus_ == id && interactive_, enter = false;
  if (on) {
    for (char c : in_.text)
      if (value.size() < max && c >= 32 && c < 127) value.push_back(upper ? char(std::toupper(c)) : c);
    if (in_.wasPressed(Key::Backspace) && !value.empty()) value.pop_back();
    enter = in_.wasPressed(Key::Enter);
  }
  rect(x - 1, y - 1, w + 2, h + 2, on ? theme::gold : theme::line);
  rect(x, y, w, h, theme::ink);
  if (value.empty() && !on) text(x + 8, y + 7, hint, theme::dim);
  else text(x + 8, y + 7, value, theme::cream);
  if (on && std::fmod(time_, 1.0f) < 0.55f) rect(x + 9 + textWidth(value), y + 5, 2, 14, theme::gold);
  return enter;
}

bool Ui::toggle(float x, float y, float w, const std::string& label, bool& v) {
  text(x, y + 7, label, theme::cream);
  float bx = x + w - 38;
  rect(bx - 1, y + 2, 40, 20, theme::ink);
  rect(bx, y + 3, 38, 18, v ? theme::green : theme::panelLight);
  rect(v ? bx + 21 : bx + 1, y + 4, 16, 16, theme::cream);
  if (!clicked(x, y, w, 24)) return false;
  v = !v;
  return true;
}

bool Ui::stepper(float x, float y, float w, const std::string& label, int& v, int lo, int hi, const std::string& shown) {
  text(x, y + 7, label, theme::cream);
  float bx = x + w - 112;
  int old = v;
  if (button(bx, y + 1, 22, 22, "-", theme::panelLight, theme::ink, v > lo)) v--;
  text(bx + 56, y + 7, shown, theme::gold, 1, Align::Center);
  if (button(bx + 90, y + 1, 22, 22, "+", theme::panelLight, theme::ink, v < hi)) v++;
  return v != old;
}

}  // namespace mf

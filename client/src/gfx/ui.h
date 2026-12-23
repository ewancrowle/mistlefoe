#pragma once
#include <cmath>
#include <string>
#include <vector>

#include "gfx/renderer.h"
#include "platform/platform.h"

namespace mf {

struct Color {
  Rgb c;
  float a = 1;
  constexpr Color(Rgb rgb, float alpha = 1) : c(rgb), a(alpha) {}
  constexpr Color(uint32_t h, float alpha = 1) : c(hex(h)), a(alpha) {}
};

namespace theme {
constexpr Color ink{0x231c33}, panel{0x2f2643}, panelLight{0x40345a}, line{0x5a4a78};
constexpr Color cream{0xf7ead2}, soft{0xc9b8d0}, dim{0x9686ab};
constexpr Color red{0xc93a3c}, redDark{0x8b2636}, green{0x3f8a52}, greenDark{0x27593a}, gold{0xf0b440}, goldDark{0xa86f28};
constexpr Color blue{0x5a78cf}, blueDark{0x374a8c}, frost{0x9fdcf5}, white{0xffffff};
}  // namespace theme

enum class Icon { Coin, Radar, Freeze, Cocoa, Mittens, Stun, Decoy, Dash, Varnish, Crown, Clock, Note, Lock, Snowball, Menu, Hop, TurnLeft, TurnRight, Hide, Person, Spin, Chat, Count };
Icon iconFor(const std::string& upgradeId);

enum class Align { Left, Center, Right };

// Immediate-mode interface in whole "pixels" of its own, scaled up by an
// integer so type and edges stay on one grid. Drawn through bgfx, so it is the
// same on every platform.
class Ui {
 public:
  void init(Renderer& r);
  void begin(const Input& in, int fbw, int fbh, float dt);

  int width() const { return w_; }
  int height() const { return h_; }
  int scale() const { return s_; }
  // On a touch screen a unit is close to a CSS pixel, so 40 is a fingertip.
  bool touch() const { return touch_; }
  // Edges of the part that no notch, corner or home bar covers.
  float left() const { return left_; }
  float top() const { return top_; }
  float right() const { return float(w_) - right_; }
  float bottom() const { return float(h_) - bottom_; }
  float mouseX() const { return mx_; }
  float mouseY() const { return my_; }
  bool mouseOver() const { return over_; }  // pointer is on some widget or panel
  void setInteractive(bool on) { interactive_ = on; }

  void rect(float x, float y, float w, float h, Color c);
  void frame(float x, float y, float w, float h, Color c, int t = 1);
  void panel(float x, float y, float w, float h, Color fill = theme::panel);
  void awning(float x, float y, float w, Color cloth);
  void text(float x, float y, const std::string& s, Color c, int size = 1, Align a = Align::Left);
  void shadowText(float x, float y, const std::string& s, Color c, int size = 1, Align a = Align::Left);
  void snowText(float x, float y, const std::string& s, Color face, Color edge, int size, Align a);
  // Wraps to a width; returns the height used.
  float paragraph(float x, float y, float w, const std::string& s, Color c);
  void icon(Icon i, float x, float y, Color c, int size = 1);
  void bar(float x, float y, float w, float h, float v, Color c);

  bool button(float x, float y, float w, float h, const std::string& label, Color face, Color lip, bool enabled = true);
  bool textField(const char* id, float x, float y, float w, std::string& value, size_t max, const char* hint, bool upper = false);
  bool toggle(float x, float y, float w, const std::string& label, bool& v);
  bool stepper(float x, float y, float w, const std::string& label, int& v, int lo, int hi, const std::string& shown);
  // Fires the moment any finger lands on it, so it works while others are held.
  bool pad(float x, float y, float w, float h, Icon i, const std::string& label, Color face, bool enabled = true);
  // An invisible system text field, for bringing up a phone's keyboard.
  FieldEdit systemField(const char* id, float x, float y, float w, float h, std::string& value, size_t max, bool upper = false);
  // A part that is dragged up and down when it does not fit. Returns the y for
  // the content; endScroll takes the y where it ended.
  float beginScroll(const char* id, float x, float y, float w, float h);
  void endScroll(float yEnd);
  float scrolled(const char* id, float unknown) const { return scrollId_ == id ? scrollContent_ : unknown; }  // content height
  bool covers(float x, float y) const;  // was some widget here in the last frame
  bool consumed(long finger) const;     // a pad has already acted on it

  bool hit(float x, float y, float w, float h);     // hovered
  bool clicked(float x, float y, float w, float h);
  void focus(const char* id) { focus_ = id ? id : ""; }
  bool typing() const { return !focus_.empty(); }

  // For a controller: call before begin() in every frame that a menu has it. One
  // widget is always selected; dx and dy move on to the next one that way. A new
  // screen starts from its main button.
  void navigate(int screen, int dx, int dy, bool press, float scroll);
  void drawChoice();  // after everything else
  // The controller button that does something, drawn around its middle.
  void badge(Button b, float x, float y);

  float textWidth(const std::string& s, int size = 1) const;

  std::function<void()> onClick;  // for a sound
  Platform* platform = nullptr;   // for system text fields

  const std::vector<UiVertex>& vertices() const { return verts_; }
  const std::vector<uint16_t>& indices() const { return idx_; }

 private:
  struct Glyph {
    float u0, v0, u1, v1;
    int x, y, w, h, adv;
    std::vector<int8_t> top;  // first filled row per column, -1 when empty
  };
  void quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, Color c);

  std::vector<UiVertex> verts_;
  std::vector<uint16_t> idx_;
  std::vector<Glyph> glyphs_, icons_;
  float whiteU_ = 0, whiteV_ = 0;
  Input in_;
  int w_ = 0, h_ = 0, s_ = 1;
  float mx_ = 0, my_ = 0, time_ = 0;
  bool over_ = false, interactive_ = true;
  std::string focus_;

  struct Rect {
    float x, y, w, h;
    bool has(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
  };
  void solid(float x, float y, float w, float h) {
    if (touch_) solids_.push_back({x, y, w, h});
  }
  struct Choice {
    Rect r;  // y is within the scrolled content if it scrolls
    bool scrolls;
  };
  void offer(float x, float y, float w, float h) {
    if (touch_) choices_.push_back({{x, y + (clipping_ ? std::floor(scroll_) : 0), w, h}, clipping_});
  }
  Rect shown(const Choice& c) const { return {c.r.x, c.r.y - (c.scrolls ? std::floor(scroll_) : 0), c.r.w, c.r.h}; }
  void choose();
  void pointAtChoice();
  std::vector<Choice> choices_, lastChoices_;
  Choice choice_{};
  Rect choiceClip_{};
  bool navigating_ = false, chosen_ = false, choicePress_ = false, playstation_ = false;
  int moveX_ = 0, moveY_ = 0, choiceScreen_ = -1;
  float push_ = 0;

  bool touch_ = false, clipping_ = false, scrollSeen_ = false, held_ = false;
  float left_ = 0, top_ = 0, right_ = 0, bottom_ = 0;
  Rect clip_{};
  std::vector<Rect> solids_, lastSolids_;
  std::vector<long> consumed_;
  std::string scrollId_;
  float scroll_ = 0, scrollSpeed_ = 0, scrollContent_ = 0, dragY_ = 0, dt_ = 0;
};

}  // namespace mf

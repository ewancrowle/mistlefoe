#pragma once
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

enum class Icon { Coin, Radar, Freeze, Cocoa, Mittens, Stun, Decoy, Dash, Varnish, Crown, Clock, Note, Lock, Snowball, Count };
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
  bool hit(float x, float y, float w, float h);     // hovered
  bool clicked(float x, float y, float w, float h);
  void focus(const char* id) { focus_ = id ? id : ""; }
  bool typing() const { return !focus_.empty(); }

  float textWidth(const std::string& s, int size = 1) const;

  std::function<void()> onClick;  // for a sound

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
};

}  // namespace mf

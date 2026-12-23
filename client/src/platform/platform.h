#pragma once
// The whole surface between the game and an operating system. The web target
// implements it in platform/web; each desktop system has a file in platform/desktop.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace mf {

enum class Key : uint8_t {
  W, A, S, D, Q, E, F, R, T, Space, Shift, Enter, Escape, Tab, Backspace, Up, Down, Left, Right,
  N1, N2, N3, N4, N5, N6, Count
};

// A finger on a touch screen, in framebuffer pixels. Stays in the list for one
// frame after it lifts.
struct Finger {
  long id = 0;
  float x = 0, y = 0, startX = 0, startY = 0;
  double since = 0;
  bool down = true, pressed = true;  // pressed: landed since the last frame
  bool cancelled = false;            // the system took it away; not a tap
};

// Named after where they are on an Xbox controller.
enum class Button : uint8_t { A, B, X, Y, LB, RB, LT, RT, Up, Down, Left, Right, Start, Select, Count };

struct Gamepad {
  bool on = false;           // one is connected
  bool playstation = false;  // shapes instead of letters
  float lx = 0, ly = 0, rx = 0, ry = 0;  // sticks, -1 to 1, y up
  bool down[size_t(Button::Count)] = {};
  bool pressed[size_t(Button::Count)] = {};  // went down since the last frame

  bool isDown(Button b) const { return down[size_t(b)]; }
  bool wasPressed(Button b) const { return pressed[size_t(b)]; }
};

struct Input {
  bool down[size_t(Key::Count)] = {};
  bool pressed[size_t(Key::Count)] = {};  // went down since the last frame
  float mouseX = 0, mouseY = 0;           // framebuffer pixels
  bool mouseDown = false, mousePressed = false, rightPressed = false;
  float wheel = 0;
  std::string text;  // characters typed since the last frame

  // Phones and tablets. Elsewhere touch stays false and the rest is unused.
  bool touch = false;
  std::vector<Finger> fingers;
  float density = 1;                                               // framebuffer pixels per CSS pixel
  float insetLeft = 0, insetTop = 0, insetRight = 0, insetBottom = 0;  // notch and home bar

  Gamepad pad;  // used on touch devices only

  bool isDown(Key k) const { return down[size_t(k)]; }
  bool wasPressed(Key k) const { return pressed[size_t(k)]; }
  void endFrame() {
    for (bool& p : pressed) p = false;
    for (bool& p : pad.pressed) p = false;
    mousePressed = rightPressed = false;
    wheel = 0;
    text.clear();
    std::erase_if(fingers, [](const Finger& f) { return !f.down; });
    for (Finger& f : fingers) f.pressed = false;
  }
};

// Text WebSocket. Callbacks run on the main thread, between frames.
class Socket {
 public:
  virtual ~Socket() = default;
  virtual void send(const std::string& text) = 0;
  std::function<void()> onOpen, onClose;
  std::function<void(const std::string&)> onMessage;
};

// What happened to a text field that the system edits itself.
struct FieldEdit {
  bool focused = false, enter = false;
};

class Platform {
 public:
  virtual ~Platform() = default;
  virtual void* windowHandle() = 0;  // what bgfx expects as nwh
  virtual void* displayHandle() { return nullptr; }  // X11 also needs its display
  virtual void* contextHandle() { return nullptr; }  // a graphics context the platform made itself
  virtual void framebufferSize(int& w, int& h) = 0;
  virtual double seconds() = 0;
  virtual std::string load(const std::string& key) = 0;  // small persistent strings
  virtual void save(const std::string& key, const std::string& value) = 0;
  virtual std::string randomToken() = 0;
  virtual void copyText(const std::string& text) = 0;
  virtual std::string serverUrl() = 0;
  virtual std::string launchRoom() = 0;  // room code from an invite link, if any
  virtual std::string inviteText(const std::string& code) = 0;
  virtual std::unique_ptr<Socket> connect(const std::string& url) = 0;
  // Audio may only start after a user gesture on some platforms.
  virtual bool audioAllowed() = 0;

  // --- touch devices only
  // Puts an invisible system text field over ours, which brings up the keyboard.
  // Call it every frame the field is on screen.
  virtual FieldEdit editField(const char* id, float x, float y, float w, float h, std::string& value, size_t max, bool upper) { return {}; }
  virtual void openField(const char* id) {}  // as if it had been tapped
  virtual void finishFields(bool dismiss) {}  // after the last editField of a frame
  virtual bool shareText(const std::string& text) { return false; }  // system share sheet
  virtual void keepAwake(bool on) {}
  virtual bool canFullscreen() { return false; }
  virtual bool isFullscreen() { return false; }
  virtual void setFullscreen(bool on) {}
};

}  // namespace mf

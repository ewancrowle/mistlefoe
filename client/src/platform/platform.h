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

struct Input {
  bool down[size_t(Key::Count)] = {};
  bool pressed[size_t(Key::Count)] = {};  // went down since the last frame
  float mouseX = 0, mouseY = 0;           // framebuffer pixels
  bool mouseDown = false, mousePressed = false, rightPressed = false;
  float wheel = 0;
  std::string text;  // characters typed since the last frame

  bool isDown(Key k) const { return down[size_t(k)]; }
  bool wasPressed(Key k) const { return pressed[size_t(k)]; }
  void endFrame() {
    for (bool& p : pressed) p = false;
    mousePressed = rightPressed = false;
    wheel = 0;
    text.clear();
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

class Platform {
 public:
  virtual ~Platform() = default;
  virtual void* windowHandle() = 0;  // what bgfx expects as nwh
  virtual void* displayHandle() { return nullptr; }  // X11 also needs its display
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
};

}  // namespace mf

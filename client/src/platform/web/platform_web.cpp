// Browser implementation of platform.h, and the web entry point.
#include <emscripten/emscripten.h>
#include <emscripten/html5.h>
#include <emscripten/websocket.h>

#include <cstring>

#include "game/game.h"
#include "platform/platform.h"

namespace mf {
namespace {

EM_JS(char*, js_load, (const char* key), {
  let v = "";
  try { v = localStorage.getItem("mistlefoe." + UTF8ToString(key)) || ""; } catch (e) {}
  return stringToNewUTF8(v);
});
EM_JS(void, js_save, (const char* key, const char* value), {
  try { localStorage.setItem("mistlefoe." + UTF8ToString(key), UTF8ToString(value)); } catch (e) {}
});
EM_JS(char*, js_token, (), {
  const b = crypto.getRandomValues(new Uint8Array(16));
  return stringToNewUTF8(Array.from(b, x => x.toString(16).padStart(2, "0")).join(""));
});
EM_JS(char*, js_server, (), {
  const q = new URLSearchParams(location.search).get("server");
  const site = document.querySelector('meta[name="mistlefoe-server"]').content;
  return stringToNewUTF8(q || (site !== "same-origin" && site) || (location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/ws");
});
EM_JS(char*, js_room, (), {
  return stringToNewUTF8((new URLSearchParams(location.search).get("room") || "").replace(/[^a-z]/gi, "").toUpperCase().slice(0, 4));
});
EM_JS(char*, js_invite, (const char* code), {
  return stringToNewUTF8(location.origin + location.pathname + "?room=" + UTF8ToString(code));
});
EM_JS(void, js_copy, (const char* text), {
  const t = UTF8ToString(text);
  if (navigator.clipboard) navigator.clipboard.writeText(t).catch(() => {});
});
EM_JS(void, js_ready, (), { document.body.classList.add("ready"); });
EM_JS(void, js_failed, (), { document.body.classList.add("failed"); });

std::string take(char* s) {
  std::string out = s;
  free(s);
  return out;
}

class WebSocketImpl : public Socket {
 public:
  explicit WebSocketImpl(const std::string& url) {
    EmscriptenWebSocketCreateAttributes a;
    emscripten_websocket_init_create_attributes(&a);
    a.url = url.c_str();
    ws_ = emscripten_websocket_new(&a);
    if (ws_ <= 0) return;
    emscripten_websocket_set_onopen_callback(ws_, this, [](int, const EmscriptenWebSocketOpenEvent*, void* u) {
      if (auto& f = static_cast<WebSocketImpl*>(u)->onOpen) f();
      return true;
    });
    emscripten_websocket_set_onmessage_callback(ws_, this, [](int, const EmscriptenWebSocketMessageEvent* e, void* u) {
      auto& f = static_cast<WebSocketImpl*>(u)->onMessage;
      if (e->isText && f) f(reinterpret_cast<const char*>(e->data));
      return true;
    });
    emscripten_websocket_set_onclose_callback(ws_, this, [](int, const EmscriptenWebSocketCloseEvent*, void* u) {
      // The handler destroys this object, so run a copy.
      if (auto f = static_cast<WebSocketImpl*>(u)->onClose) f();
      return true;
    });
  }
  ~WebSocketImpl() override {
    if (ws_ > 0) emscripten_websocket_delete(ws_);
  }
  bool ok() const { return ws_ > 0; }
  void send(const std::string& t) override { emscripten_websocket_send_utf8_text(ws_, t.c_str()); }

 private:
  EMSCRIPTEN_WEBSOCKET_T ws_ = 0;
};

class WebPlatform : public Platform {
 public:
  Input input;

  WebPlatform() {
    const char* win = EMSCRIPTEN_EVENT_TARGET_WINDOW;
    emscripten_set_keydown_callback(win, this, true, onKey);
    emscripten_set_keyup_callback(win, this, true, onKey);
    emscripten_set_mousemove_callback(win, this, true, onMouse);
    emscripten_set_mousedown_callback("#canvas", this, true, onMouse);
    emscripten_set_mouseup_callback(win, this, true, onMouse);
    emscripten_set_wheel_callback("#canvas", this, true, [](int, const EmscriptenWheelEvent* e, void* u) {
      static_cast<WebPlatform*>(u)->input.wheel += e->deltaY < 0 ? 1.0f : -1.0f;
      return true;
    });
    emscripten_set_blur_callback(win, this, true, [](int, const EmscriptenFocusEvent*, void* u) {
      auto& in = static_cast<WebPlatform*>(u)->input;
      for (bool& d : in.down) d = false;
      in.mouseDown = false;
      return false;
    });
  }

  void* windowHandle() override { return const_cast<char*>("#canvas"); }
  void framebufferSize(int& w, int& h) override {
    double cw = 0, ch = 0, dpr = emscripten_get_device_pixel_ratio();
    emscripten_get_element_css_size("#canvas", &cw, &ch);
    w = int(cw * dpr + 0.5), h = int(ch * dpr + 0.5);
  }
  double seconds() override { return emscripten_get_now() / 1000; }
  std::string load(const std::string& k) override { return take(js_load(k.c_str())); }
  void save(const std::string& k, const std::string& v) override { js_save(k.c_str(), v.c_str()); }
  std::string randomToken() override { return take(js_token()); }
  void copyText(const std::string& t) override { js_copy(t.c_str()); }
  std::string serverUrl() override { return take(js_server()); }
  std::string launchRoom() override { return take(js_room()); }
  std::string inviteText(const std::string& c) override { return take(js_invite(c.c_str())); }
  std::unique_ptr<Socket> connect(const std::string& url) override {
    auto s = std::make_unique<WebSocketImpl>(url);
    if (!s->ok()) return nullptr;
    return s;
  }
  bool audioAllowed() override { return gesture_; }

 private:
  static bool onKey(int type, const EmscriptenKeyboardEvent* e, void* u) {
    auto* self = static_cast<WebPlatform*>(u);
    auto& in = self->input;
    const bool down = type == EMSCRIPTEN_EVENT_KEYDOWN;
    if (e->metaKey || (e->ctrlKey && !e->altKey)) return false;
    if (down) {
      self->gesture_ = true;
      if (std::strlen(e->key) == 1) in.text += e->key;
    }
    static const std::pair<const char*, Key> map[] = {
        {"KeyW", Key::W}, {"KeyA", Key::A}, {"KeyS", Key::S}, {"KeyD", Key::D}, {"KeyQ", Key::Q}, {"KeyE", Key::E}, {"KeyF", Key::F}, {"KeyR", Key::R},
        {"KeyT", Key::T}, {"Space", Key::Space}, {"ShiftLeft", Key::Shift}, {"ShiftRight", Key::Shift}, {"Enter", Key::Enter}, {"NumpadEnter", Key::Enter},
        {"Escape", Key::Escape}, {"Tab", Key::Tab}, {"Backspace", Key::Backspace}, {"ArrowUp", Key::Up}, {"ArrowDown", Key::Down}, {"ArrowLeft", Key::Left},
        {"ArrowRight", Key::Right}, {"Digit1", Key::N1}, {"Digit2", Key::N2}, {"Digit3", Key::N3}, {"Digit4", Key::N4}, {"Digit5", Key::N5}, {"Digit6", Key::N6}};
    for (auto& [code, key] : map)
      if (!std::strcmp(e->code, code)) {
        // Key repeat only matters for deleting text.
        if (down && (!e->repeat || key == Key::Backspace)) in.pressed[size_t(key)] = true;
        in.down[size_t(key)] = down;
        return true;
      }
    return false;
  }

  static bool onMouse(int type, const EmscriptenMouseEvent* e, void* u) {
    auto* self = static_cast<WebPlatform*>(u);
    auto& in = self->input;
    float dpr = float(emscripten_get_device_pixel_ratio());
    in.mouseX = float(e->clientX) * dpr, in.mouseY = float(e->clientY) * dpr;
    if (type == EMSCRIPTEN_EVENT_MOUSEDOWN) {
      self->gesture_ = true;
      if (e->button == 0) in.mouseDown = in.mousePressed = true;
      if (e->button == 2) in.rightPressed = true;
    } else if (type == EMSCRIPTEN_EVENT_MOUSEUP && e->button == 0) {
      in.mouseDown = false;
    }
    return false;
  }

  bool gesture_ = false;
};

WebPlatform* g_platform;
Game* g_game;
double g_last;

void loop() {
  double t = g_platform->seconds();
  g_game->frame(float(t - g_last), g_platform->input);
  g_last = t;
  g_platform->input.endFrame();
}

}  // namespace
}  // namespace mf

int main() {
  using namespace mf;
  g_platform = new WebPlatform;
  g_game = new Game(*g_platform);
  if (!g_game->init()) {
    js_failed();
    return 1;
  }
  g_last = g_platform->seconds();
  emscripten_set_main_loop(loop, 0, false);
  js_ready();
  return 0;
}

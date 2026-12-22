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
// --- phones and tablets
EM_JS(int, js_touch, (), {
  // A laptop with a touch screen still has a mouse as its main pointer, and keeps the desktop version.
  const on = navigator.maxTouchPoints > 0 && matchMedia("(pointer: coarse)").matches;
  if (!on) return 0;
  document.documentElement.classList.add("touch");
  const probe = document.createElement("div");
  probe.id = "insets";
  document.body.appendChild(probe);
  const measure = () => {
    const s = getComputedStyle(probe);
    globalThis.mfInsets = [s.paddingLeft, s.paddingTop, s.paddingRight, s.paddingBottom].map(parseFloat);
  };
  measure();
  addEventListener("resize", () => { measure(); setTimeout(measure, 400); });
  // Phones suspend sound when a call or another app interrupts. Any touch brings it back.
  document.addEventListener("touchend", () => {
    for (const d of (window.miniaudio && window.miniaudio.devices) || [])
      if (d && d.webaudio && d.webaudio.state !== "running" && d.state === window.miniaudio.device_state.started) d.webaudio.resume().catch(() => {});
  }, true);
  document.addEventListener("visibilitychange", () => { if (!document.hidden && globalThis.mfAwake) globalThis.mfLock(); });
  globalThis.mfLock = () => {
    if (navigator.wakeLock) navigator.wakeLock.request("screen").then(l => { if (globalThis.mfAwake) globalThis.mfWake = l; else l.release(); }).catch(() => {});
  };
  globalThis.mfFields = new Map();
  return 1;
});
EM_JS(void, js_insets, (float* out), { HEAPF32.set(globalThis.mfInsets, out >> 2); });
EM_JS(int, js_typing, (), { return document.activeElement && document.activeElement.tagName === "INPUT" ? 1 : 0; });
// Returns two flags, focused and enter, followed by the text.
EM_JS(char*, js_field, (const char* idPtr, float x, float y, float w, float h, const char* value, int max, int upper), {
  const id = UTF8ToString(idPtr), fields = globalThis.mfFields;
  const clean = s => {  // phones type curly apostrophes, which the game font lacks
    s = s.replace(new RegExp("[" + String.fromCharCode(8216, 8217) + "]", "g"), "'").replace(/[^ -~]/g, "");
    return (upper ? s.replace(/[^a-z]/gi, "").toUpperCase() : s).slice(0, max);
  };
  let f = fields.get(id);
  if (!f) {
    const el = document.createElement("input");
    f = { el, enter: false, dirty: false };
    el.className = "field";
    el.type = "text";
    el.maxLength = max;
    el.autocomplete = "off";
    el.spellcheck = false;
    el.setAttribute("autocorrect", "off");
    el.setAttribute("autocapitalize", upper ? "characters" : "sentences");
    el.setAttribute("enterkeyhint", id === "chat" ? "send" : id === "code" ? "go" : "done");
    el.setAttribute("aria-label", ({ name: "Your name", room: "Room name", code: "Room code", chat: "Say something" })[id] || id);
    el.addEventListener("focus", () => setTimeout(() => el.setSelectionRange(el.value.length, el.value.length), 0));
    el.addEventListener("input", () => { f.dirty = true; });
    el.addEventListener("keydown", e => {
      e.stopPropagation();
      if (e.key === "Enter" && !e.isComposing) { f.enter = true; el.blur(); }
    });
    // The browser may have slid the page up to make room for the keyboard.
    el.addEventListener("blur", () => scrollTo(0, 0));
    document.body.appendChild(el);
    fields.set(id, f);
  }
  const el = f.el, s = el.style, focused = document.activeElement === el;
  const box = [x, y, w, h].map(v => (v / devicePixelRatio).toFixed(1) + "px").join(" ");
  if (f.box !== box) { f.box = box; [s.left, s.top, s.width, s.height] = box.split(" "); }
  if (f.hidden !== false) f.hidden = false, s.display = "block";
  f.seen = true;
  if (!focused && !f.dirty) { const v = UTF8ToString(value); if (el.value !== v) el.value = v; }
  const out = (focused ? "1" : "0") + (f.enter ? "1" : "0") + clean(el.value);
  f.enter = f.dirty = false;
  return stringToNewUTF8(out);
});
EM_JS(void, js_fields_done, (int dismiss), {
  for (const f of globalThis.mfFields.values()) {
    if (dismiss || !f.seen) f.el.blur();
    if (!f.seen && !f.hidden) f.hidden = true, f.dirty = f.enter = false, f.el.style.display = "none";
    f.seen = false;
  }
});
EM_JS(void, js_blur, (), { if (document.activeElement && document.activeElement.tagName === "INPUT") document.activeElement.blur(); });
EM_JS(int, js_share, (const char* text), {
  if (!navigator.share) return 0;
  const url = UTF8ToString(text);
  navigator.share({ title: "Mistlefoe", text: "Join my village in Mistlefoe", url }).catch(e => {
    if (e.name !== "AbortError" && navigator.clipboard) navigator.clipboard.writeText(url).catch(() => {});
  });
  return 1;
});
EM_JS(void, js_awake, (int on), {
  globalThis.mfAwake = !!on;
  if (on) globalThis.mfLock();
  else if (globalThis.mfWake) globalThis.mfWake.release().catch(() => {}), globalThis.mfWake = null;
});
EM_JS(int, js_can_fullscreen, (), { return document.fullscreenEnabled ? 1 : 0; });
EM_JS(int, js_is_fullscreen, (), { return document.fullscreenElement ? 1 : 0; });
EM_JS(void, js_fullscreen, (int on), {
  if (on) document.documentElement.requestFullscreen({ navigationUI: "hide" }).catch(() => {});
  else if (document.fullscreenElement) document.exitFullscreen().catch(() => {});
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
    emscripten_set_blur_callback(win, this, true, [](int, const EmscriptenFocusEvent* e, void* u) {
      auto& in = static_cast<WebPlatform*>(u)->input;
      if (in.touch && std::strcmp(e->nodeName, "#window")) return false;  // only a text field losing focus
      for (bool& d : in.down) d = false;
      in.mouseDown = false;
      for (Finger& f : in.fingers) {
        f.down = false;
        f.cancelled = true;
      }
      return false;
    });
    if (!js_touch()) return;
    input.touch = true;
    emscripten_set_touchstart_callback("#canvas", this, true, onTouch);
    emscripten_set_touchmove_callback("#canvas", this, true, onTouch);
    emscripten_set_touchend_callback("#canvas", this, true, onTouch);
    emscripten_set_touchcancel_callback("#canvas", this, true, onTouch);
  }

  void beginFrame() {
    if (!input.touch) return;
    float inset[4];
    js_insets(inset);
    input.density = float(emscripten_get_device_pixel_ratio());
    input.insetLeft = inset[0] * input.density, input.insetTop = inset[1] * input.density;
    input.insetRight = inset[2] * input.density, input.insetBottom = inset[3] * input.density;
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

  FieldEdit editField(const char* id, float x, float y, float w, float h, std::string& value, size_t max, bool upper) override {
    std::string s = take(js_field(id, x, y, w, h, value.c_str(), int(max), upper));
    value = s.substr(2);
    return {s[0] == '1', s[1] == '1'};
  }
  void finishFields(bool dismiss) override {
    if (input.touch) js_fields_done(dismiss);
  }
  bool shareText(const std::string& t) override { return input.touch && js_share(t.c_str()); }
  void keepAwake(bool on) override {
    if (input.touch) js_awake(on);
  }
  bool canFullscreen() override { return input.touch && js_can_fullscreen(); }
  bool isFullscreen() override { return js_is_fullscreen(); }
  void setFullscreen(bool on) override { js_fullscreen(on); }

 private:
  Finger* finger(long id) {
    for (Finger& f : input.fingers)
      if (f.id == id && f.down) return &f;
    return nullptr;
  }
  void land(long id, float x, float y) {
    gesture_ = true;
    if (Finger* f = finger(id)) f->down = false, f->cancelled = true;
    input.fingers.push_back({id, x, y, x, y, seconds()});
  }

  static bool onTouch(int type, const EmscriptenTouchEvent* e, void* u) {
    auto* self = static_cast<WebPlatform*>(u);
    const float dpr = float(emscripten_get_device_pixel_ratio());
    for (int i = 0; i < e->numTouches; i++) {
      const EmscriptenTouchPoint& t = e->touches[i];
      if (!t.isChanged) continue;
      const float x = float(t.targetX) * dpr, y = float(t.targetY) * dpr;
      if (type == EMSCRIPTEN_EVENT_TOUCHSTART) {
        self->land(t.identifier, x, y);
      } else if (Finger* f = self->finger(t.identifier)) {
        f->x = x, f->y = y;
        if (type != EMSCRIPTEN_EVENT_TOUCHMOVE) f->down = false, f->cancelled = type == EMSCRIPTEN_EVENT_TOUCHCANCEL;
      }
    }
    // A tap beside a text field puts the keyboard away.
    if (type == EMSCRIPTEN_EVENT_TOUCHEND) js_blur();
    return true;  // no scrolling, zooming or imitation mouse events
  }

  static bool onKey(int type, const EmscriptenKeyboardEvent* e, void* u) {
    auto* self = static_cast<WebPlatform*>(u);
    auto& in = self->input;
    const bool down = type == EMSCRIPTEN_EVENT_KEYDOWN;
    if (e->metaKey || (e->ctrlKey && !e->altKey)) return false;
    if (in.touch && js_typing()) return false;  // a system text field has it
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
    if (in.touch) {  // a mouse plugged into a tablet acts as one more finger
      constexpr long kMouse = -1;
      if (type == EMSCRIPTEN_EVENT_MOUSEDOWN && e->button == 0) self->land(kMouse, in.mouseX, in.mouseY);
      else if (Finger* f = self->finger(kMouse)) f->x = in.mouseX, f->y = in.mouseY, f->down = type != EMSCRIPTEN_EVENT_MOUSEUP;
      return false;
    }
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
  g_platform->beginFrame();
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

// Android implementation of platform.h, and the app's native half. Bridge.java is
// the other half. Everything here runs on one game thread; what Java reports is
// queued and handled between frames. The app has no server of its own and plays
// on the public one.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <bgfx/bgfx.h>
#include <jni.h>
#include <stdlib.h>
#include <time.h>

#include <condition_variable>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

#include "game/game.h"
#include "platform/platform.h"

namespace mf {
namespace {

constexpr double kLinger = 60;  // seconds the connection is kept while the app is hidden, with help from StayService.java

JavaVM* g_vm;
jclass g_bridge;
thread_local JNIEnv* t_env;

// ---------------------------------------------------------------- calling Java

JNIEnv* env() {
  if (!t_env) g_vm->AttachCurrentThread(&t_env, nullptr);
  return t_env;
}

// Text crosses as UTF-8 bytes: JNI's own strings use a different encoding.
jbyteArray bytes(const std::string& s) {
  jbyteArray a = env()->NewByteArray(jsize(s.size()));
  env()->SetByteArrayRegion(a, 0, jsize(s.size()), reinterpret_cast<const jbyte*>(s.data()));
  return a;
}
std::string text(JNIEnv* e, jbyteArray a) {
  std::string s(a ? size_t(e->GetArrayLength(a)) : 0, '\0');
  if (!s.empty()) e->GetByteArrayRegion(a, 0, jsize(s.size()), reinterpret_cast<jbyte*>(s.data()));
  return s;
}

// The game thread never returns to Java, so local references need a frame.
struct Frame {
  Frame() { env()->PushLocalFrame(16); }
  ~Frame() { env()->PopLocalFrame(nullptr); }
};
template <class... Args>
void call(const char* name, const char* signature, Args... args) {
  env()->CallStaticVoidMethod(g_bridge, env()->GetStaticMethodID(g_bridge, name, signature), args...);
}
template <class... Args>
std::string ask(const char* name, const char* signature, Args... args) {
  return text(env(), static_cast<jbyteArray>(env()->CallStaticObjectMethod(g_bridge, env()->GetStaticMethodID(g_bridge, name, signature), args...)));
}

// ---------------------------------------------------------------- websocket

class AndroidSocket : public Socket {
 public:
  const int id;
  AndroidSocket(const std::string& url, AndroidSocket** current) : id(++last_), current_(current) {
    *current_ = this;
    Frame f;
    call("connect", "(I[B)V", jint(id), bytes(url));
  }
  ~AndroidSocket() override {
    if (*current_ == this) *current_ = nullptr;
    call("close", "(I)V", jint(id));
  }
  void send(const std::string& t) override {
    Frame f;
    call("send", "(I[B)V", jint(id), bytes(t));
  }

 private:
  static inline int last_ = 0;
  AndroidSocket** current_;
};

// ---------------------------------------------------------------- graphics

// The context outlives the surface, which goes away whenever the app is hidden.
// Until there is a new one, a tiny off-screen surface takes its place.
class Graphics {
 public:
  EGLContext context = EGL_NO_CONTEXT;
  ANativeWindow* window = nullptr;
  uintptr_t generation = 0;  // tells the renderer that the surface is a new one

  void show(ANativeWindow* w) {
    hide();
    if (!w || !(context != EGL_NO_CONTEXT || create())) {
      if (w) ANativeWindow_release(w);
      return;
    }
    surface_ = eglCreateWindowSurface(display_, config_, w, nullptr);
    if (surface_ == EGL_NO_SURFACE || !eglMakeCurrent(display_, surface_, surface_, context)) {
      __android_log_print(ANDROID_LOG_ERROR, "Mistlefoe", "no window surface: EGL error 0x%x", eglGetError());
      if (surface_ != EGL_NO_SURFACE) eglDestroySurface(display_, surface_);
      surface_ = EGL_NO_SURFACE;
      ANativeWindow_release(w);
      return;
    }
    window = w;
    generation++;
  }

  void hide() {
    if (!window) return;
    eglMakeCurrent(display_, spare_, spare_, context);
    eglDestroySurface(display_, surface_);
    ANativeWindow_release(window);
    surface_ = EGL_NO_SURFACE, window = nullptr;
  }

 private:
  bool create() {
    display_ = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(display_, nullptr, nullptr)) return false;
    const EGLint want[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT_KHR, EGL_SURFACE_TYPE, EGL_WINDOW_BIT | EGL_PBUFFER_BIT,
                           EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(display_, want, &config_, 1, &n) || n < 1) return false;
    const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, size[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
    spare_ = eglCreatePbufferSurface(display_, config_, size);
    context = eglCreateContext(display_, config_, EGL_NO_CONTEXT, version);
    return context != EGL_NO_CONTEXT;
  }
  EGLDisplay display_ = EGL_NO_DISPLAY;
  EGLConfig config_ = nullptr;
  EGLSurface surface_ = EGL_NO_SURFACE, spare_ = EGL_NO_SURFACE;
};

// ---------------------------------------------------------------- platform

class AndroidPlatform : public Platform {
 public:
  Input input;
  Graphics graphics;
  AndroidSocket* socket = nullptr;

  // Our side of a system text field.
  struct Field {
    std::string text;
    float box[4] = {};
    bool focused = false, enter = false, dirty = false, shown = false, seen = false;
  };
  std::map<std::string, Field> fields;

  AndroidPlatform() { input.touch = true; }

  void* windowHandle() override { return reinterpret_cast<void*>(graphics.generation); }
  void* contextHandle() override { return graphics.context; }
  void framebufferSize(int& w, int& h) override {
    w = graphics.window ? ANativeWindow_getWidth(graphics.window) : 0;
    h = graphics.window ? ANativeWindow_getHeight(graphics.window) : 0;
  }
  double seconds() override {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
  }
  std::string load(const std::string& k) override {
    Frame f;
    return ask("load", "([B)[B", bytes(k));
  }
  void save(const std::string& k, const std::string& v) override {
    Frame f;
    call("save", "([B[B)V", bytes(k), bytes(v));
  }
  std::string randomToken() override {
    uint8_t b[16];
    arc4random_buf(b, sizeof b);
    std::string out;
    for (uint8_t x : b) out += "0123456789abcdef"[x >> 4], out += "0123456789abcdef"[x & 15];
    return out;
  }
  void copyText(const std::string& t) override {
    Frame f;
    call("copy", "([B)V", bytes(t));
  }
  std::string serverUrl() override {
    Frame f;
    return ask("server", "()[B");
  }
  std::string launchRoom() override {
    Frame f;
    return ask("launchRoom", "()[B");
  }
  std::string inviteText(const std::string& code) override {
    Frame f;
    return ask("invite", "([B)[B", bytes(code));
  }
  std::unique_ptr<Socket> connect(const std::string& url) override { return std::make_unique<AndroidSocket>(url, &socket); }
  bool audioAllowed() override { return true; }

  FieldEdit editField(const char* id, float x, float y, float w, float h, std::string& value, size_t max, bool upper) override {
    Field& f = fields[id];
    const float box[4] = {x, y, w, h};
    const bool changed = !f.focused && !f.dirty && f.text != value;
    if (changed) f.text = value;
    if (changed || !f.shown || !std::equal(box, box + 4, f.box)) {
      std::copy(box, box + 4, f.box);
      Frame frame;
      call("placeField", "([BIIII[BIZ)V", bytes(id), jint(x), jint(y), jint(w), jint(h), changed || !f.shown ? bytes(f.text) : nullptr, jint(max), jboolean(upper));
      f.shown = true;
    }
    f.seen = true;
    value.clear();
    for (char c : f.text) {
      if (upper && !std::isalpha(uint8_t(c))) continue;
      if (value.size() < max && c >= 32 && c < 127) value += upper ? char(std::toupper(c)) : c;
    }
    FieldEdit out{f.focused, f.enter};
    f.enter = f.dirty = false;
    return out;
  }
  void openField(const char* id) override {
    Frame f;
    call("openField", "([B)V", bytes(id));
  }
  void finishFields(bool dismiss) override {
    for (auto& [id, f] : fields) {
      if (f.shown && !f.seen) {
        Frame frame;
        call("hideField", "([B)V", bytes(id));
        f = {};
      } else if (dismiss && f.focused) {
        call("blur", "()V");
      }
      f.seen = false;
    }
  }
  bool shareText(const std::string& t) override {
    Frame f;
    call("share", "([B)V", bytes(t));
    return true;
  }
  void keepAwake(bool on) override { call("playing", "(Z)V", jboolean(on)); }

  void touch(int action, long id, float x, float y) {
    if (action == 0) {
      if (Finger* f = finger(id)) f->down = false, f->cancelled = true;
      input.fingers.push_back({id, x, y, x, y, seconds()});
    } else if (Finger* f = finger(id)) {
      f->x = x, f->y = y;
      if (action != 2) f->down = false, f->cancelled = action == 3;
    }
  }
  // Triggers and the D-pad arrive as buttons, as axes, or as both.
  void button(int b, bool on, bool axis) {
    (axis ? axes_ : keys_)[b] = on;
    const bool now = axes_[b] || keys_[b];
    if (now && !input.pad.down[b]) input.pad.pressed[b] = true;
    input.pad.down[b] = now;
  }
  void sticks(float lx, float ly, float rx, float ry) {
    // Sticks never rest at exactly zero.
    auto live = [](float& x, float& y) {
      constexpr float dead = 0.2f, full = 0.95f;
      const float n = std::hypot(x, y), k = n > dead ? std::min(1.0f, (n - dead) / (full - dead)) / n : 0;
      x *= k, y *= k;
    };
    ly = -ly, ry = -ry;
    live(lx, ly);
    live(rx, ry);
    input.pad.lx = lx, input.pad.ly = ly, input.pad.rx = rx, input.pad.ry = ry;
  }
  void controller(bool on, bool playstation) {
    input.pad = {};
    input.pad.on = on, input.pad.playstation = playstation;
    for (int i = 0; i < int(Button::Count); i++) axes_[i] = keys_[i] = false;
  }

  void releaseAll() {
    controller(input.pad.on, input.pad.playstation);
    for (bool& d : input.down) d = false;
    for (Finger& f : input.fingers) f.down = false, f.cancelled = true;
  }

 private:
  bool axes_[size_t(Button::Count)] = {}, keys_[size_t(Button::Count)] = {};
  Finger* finger(long id) {
    for (Finger& f : input.fingers)
      if (f.id == id && f.down) return &f;
    return nullptr;
  }
};

// ---------------------------------------------------------------- game thread

class App {
 public:
  void post(std::function<void()> f) {
    {
      std::lock_guard g(lock_);
      queue_.push_back(std::move(f));
    }
    wake_.notify_one();
  }
  // Waits until it has run. A surface must not be used once Java has taken it back.
  void run(std::function<void()> f) {
    std::mutex m;
    std::condition_variable done;
    bool ran = false;
    post([&] {
      f();
      std::lock_guard g(m);
      ran = true;
      done.notify_one();
    });
    std::unique_lock g(m);
    done.wait(g, [&] { return ran; });
  }

  [[noreturn]] void loop() {
    bgfx::renderFrame();  // before init: render on this thread
    double last = platform.seconds(), hiddenAt = last;
    bool hidden = false;
    for (;;) {
      const bool asleep = !game || (hidden && platform.seconds() - hiddenAt > kLinger);
      drain(platform.graphics.window ? (game ? 0 : 16) : asleep ? -1 : 100);
      const double t = platform.seconds();
      const float dt = float(t - last);
      last = t;
      if (platform.graphics.window) {
        if (!game) start();
        if (!game) continue;
        if (hidden) hidden = false, game->silence(false), game->reconnect();
        game->frame(dt, platform.input);
        platform.input.endFrame();
      } else if (game) {
        if (!hidden) hidden = true, hiddenAt = t, platform.releaseAll(), game->silence(true);
        // Long enough to answer a message and come back to the same round.
        if (t - hiddenAt < kLinger) game->idle(dt);
        else game->disconnect();
      }
    }
  }

  AndroidPlatform platform;
  std::unique_ptr<Game> game;

 private:
  void start() {
    int w, h;
    platform.framebufferSize(w, h);
    if (failed_ || w < 16 || h < 16) return;
    game = std::make_unique<Game>(platform);
    if (game->init()) return;
    game.release();  // half started, so not safe to take apart
    failed_ = true;
    platform.graphics.hide();
    call("failed", "()V");
  }

  // Runs what has been queued. Waits for something first, up to so many ms, or forever if negative.
  void drain(int wait) {
    std::unique_lock g(lock_);
    auto some = [this] { return !queue_.empty(); };
    if (wait < 0) wake_.wait(g, some);
    else if (wait > 0) wake_.wait_for(g, std::chrono::milliseconds(wait), some);
    while (!queue_.empty()) {
      auto f = std::move(queue_.front());
      queue_.pop_front();
      g.unlock();
      f();
      g.lock();
    }
  }

  std::mutex lock_;
  std::condition_variable wake_;
  std::deque<std::function<void()>> queue_;
  bool failed_ = false;
};

App* g_app;

int keyFor(int code) {
  switch (code) {  // android.view.KeyEvent
    case 51: return int(Key::W);
    case 29: return int(Key::A);
    case 47: return int(Key::S);
    case 32: return int(Key::D);
    case 45: return int(Key::Q);
    case 33: return int(Key::E);
    case 34: return int(Key::F);
    case 46: return int(Key::R);
    case 48: return int(Key::T);
    case 62: return int(Key::Space);
    case 59: case 60: return int(Key::Shift);
    case 111: return int(Key::Escape);
    case 19: return int(Key::Up);
    case 20: return int(Key::Down);
    case 21: return int(Key::Left);
    case 22: return int(Key::Right);
    case 8: case 9: case 10: case 11: case 12: case 13: return int(Key::N1) + code - 8;
    default: return -1;
  }
}

// ---------------------------------------------------------------- called by Bridge.java

// The activity is new, also when the system rebuilt it around a running game.
void attached(JNIEnv*, jclass) {
  if (!g_app) {
    g_app = new App;
    std::thread([] { g_app->loop(); }).detach();
  }
  g_app->post([] { g_app->platform.fields.clear(); });
}

void surface(JNIEnv* e, jclass, jobject s) {
  ANativeWindow* w = s ? ANativeWindow_fromSurface(e, s) : nullptr;
  if (w) g_app->post([w] { g_app->platform.graphics.show(w); });
  else g_app->run([] { g_app->platform.graphics.hide(); });
}

void screen(JNIEnv*, jclass, jfloat density, jint l, jint t, jint r, jint b) {
  g_app->post([=] {
    Input& in = g_app->platform.input;
    in.density = density;
    in.insetLeft = float(l), in.insetTop = float(t), in.insetRight = float(r), in.insetBottom = float(b);
  });
}

void touch(JNIEnv*, jclass, jint action, jint id, jfloat x, jfloat y) {
  g_app->post([=] { g_app->platform.touch(action, id, x, y); });
}

jboolean key(JNIEnv*, jclass, jint code, jboolean down) {
  const int k = keyFor(code);
  if (k < 0) return false;
  g_app->post([=] {
    Input& in = g_app->platform.input;
    if (down) in.pressed[k] = true;
    in.down[k] = down;
  });
  return true;
}

void controller(JNIEnv*, jclass, jboolean on, jboolean playstation) {
  g_app->post([=] { g_app->platform.controller(on, playstation); });
}

jboolean controllerButton(JNIEnv*, jclass, jint code, jboolean down) {
  Button b;
  switch (code) {  // android.view.KeyEvent
    case 23: case 96: b = Button::A; break;
    case 97: b = Button::B; break;
    case 99: b = Button::X; break;
    case 100: b = Button::Y; break;
    case 102: b = Button::LB; break;
    case 103: b = Button::RB; break;
    case 104: b = Button::LT; break;
    case 105: b = Button::RT; break;
    case 108: b = Button::Start; break;
    case 109: b = Button::Select; break;
    case 19: b = Button::Up; break;
    case 20: b = Button::Down; break;
    case 21: b = Button::Left; break;
    case 22: b = Button::Right; break;
    default: return false;
  }
  g_app->post([=] { g_app->platform.button(int(b), down, false); });
  return true;
}

void controllerAxes(JNIEnv*, jclass, jfloat lx, jfloat ly, jfloat rx, jfloat ry, jfloat lt, jfloat rt, jfloat hx, jfloat hy) {
  g_app->post([=] {
    AndroidPlatform& p = g_app->platform;
    p.sticks(lx, ly, rx, ry);
    const std::pair<Button, bool> now[] = {{Button::LT, lt > 0.4f}, {Button::RT, rt > 0.4f}, {Button::Left, hx < -0.5f},
                                           {Button::Right, hx > 0.5f}, {Button::Up, hy < -0.5f}, {Button::Down, hy > 0.5f}};
    for (auto& [b, on] : now) p.button(int(b), on, true);
  });
}

void back(JNIEnv*, jclass) {
  g_app->post([] {
    if (!g_app->game || g_app->game->atTitle()) call("leave", "()V");
    else g_app->platform.input.pressed[size_t(Key::Escape)] = true;
  });
}

void link(JNIEnv* e, jclass, jbyteArray code) {
  g_app->post([c = text(e, code)] {
    if (g_app->game) g_app->game->invite(c);
  });
}

void fieldText(JNIEnv* e, jclass, jbyteArray id, jbyteArray value) {
  g_app->post([i = text(e, id), v = text(e, value)] {
    auto f = g_app->platform.fields.find(i);
    if (f != g_app->platform.fields.end()) f->second.text = v, f->second.dirty = true;
  });
}

void fieldState(JNIEnv* e, jclass, jbyteArray id, jboolean focused, jboolean enter) {
  g_app->post([=, i = text(e, id)] {
    auto f = g_app->platform.fields.find(i);
    if (f != g_app->platform.fields.end()) f->second.focused = focused, f->second.enter |= bool(enter);
  });
}

// what: 0 opened, 1 a message, 2 closed
void socketEvent(JNIEnv* e, jclass, jint id, jint what, jbyteArray data) {
  g_app->post([=, m = text(e, data)] {
    AndroidSocket* s = g_app->platform.socket;
    if (!s || s->id != id) return;
    if (what == 1) {
      if (s->onMessage) s->onMessage(m);
    } else if (auto f = what == 0 ? s->onOpen : s->onClose) {
      f();  // a copy, because closing destroys the socket
    }
  });
}

}  // namespace
}  // namespace mf

extern "C" JNIEXPORT jint JNI_OnLoad(JavaVM* vm, void*) {
  using namespace mf;
  g_vm = vm;
  JNIEnv* e;
  if (vm->GetEnv(reinterpret_cast<void**>(&e), JNI_VERSION_1_6) != JNI_OK) return JNI_ERR;
  jclass c = e->FindClass("game/mistlefoe/Bridge");
  if (!c) return JNI_ERR;
  g_bridge = static_cast<jclass>(e->NewGlobalRef(c));
  const JNINativeMethod methods[] = {
      {"attached", "()V", reinterpret_cast<void*>(attached)},
      {"surface", "(Landroid/view/Surface;)V", reinterpret_cast<void*>(surface)},
      {"screen", "(FIIII)V", reinterpret_cast<void*>(screen)},
      {"touch", "(IIFF)V", reinterpret_cast<void*>(touch)},
      {"key", "(IZ)Z", reinterpret_cast<void*>(key)},
      {"controller", "(ZZ)V", reinterpret_cast<void*>(controller)},
      {"controllerButton", "(IZ)Z", reinterpret_cast<void*>(controllerButton)},
      {"controllerAxes", "(FFFFFFFF)V", reinterpret_cast<void*>(controllerAxes)},
      {"back", "()V", reinterpret_cast<void*>(back)},
      {"link", "([B)V", reinterpret_cast<void*>(link)},
      {"fieldText", "([B[B)V", reinterpret_cast<void*>(fieldText)},
      {"fieldState", "([BZZ)V", reinterpret_cast<void*>(fieldState)},
      {"socketEvent", "(II[B)V", reinterpret_cast<void*>(socketEvent)},
  };
  return e->RegisterNatives(c, methods, sizeof methods / sizeof *methods) == JNI_OK ? JNI_VERSION_1_6 : JNI_ERR;
}

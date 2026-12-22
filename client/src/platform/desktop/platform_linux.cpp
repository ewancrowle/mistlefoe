// Linux implementation of platform.h, and the app's entry point. Like the Mac
// and Windows apps, it carries its own copy of the game server. There is no menu
// bar here, so the server options are command line flags.
#include <SDL3/SDL.h>
#include <arpa/inet.h>
#include <bgfx/bgfx.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <ixwebsocket/IXWebSocket.h>
#include <net/if.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/random.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <nlohmann/json.hpp>

#include "game/game.h"
#include "platform/platform.h"

namespace fs = std::filesystem;

namespace mf {
namespace {

// XDG base directories, with their standard fallbacks.
fs::path userDir(const char* variable, const char* fallback) {
  const char* v = std::getenv(variable);
  const char* home = std::getenv("HOME");
  fs::path p = v && *v ? fs::path(v) : fs::path(home ? home : ".") / fallback;
  p /= "mistlefoe";
  std::error_code ignored;
  fs::create_directories(p, ignored);
  return p;
}

// ---------------------------------------------------------------- bundled server

bool portFree(int port) {
  int fd = socket(AF_INET, SOCK_STREAM, 0), on = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(port)), a.sin_addr.s_addr = htonl(INADDR_ANY);
  bool ok = bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
  close(fd);
  return ok;
}

class Server {
 public:
  int port = 0;
  ~Server() { stop(); }

  void start(bool open) {
    std::error_code ec;
    fs::path bin = fs::read_symlink("/proc/self/exe", ec).parent_path() / "server/bin/mistlefoe";
    if (ec || !fs::exists(bin)) return;  // a bare build: run the server yourself

    // Keep the same address between launches when possible, for invite links.
    port = 4000;
    while (port < 4100 && !portFree(port)) port++;

    fs::path support = userDir("XDG_DATA_HOME", ".local/share");
    setenv("PORT", std::to_string(port).c_str(), 1);
    setenv("BIND", open ? "0.0.0.0" : "127.0.0.1", 1);
    setenv("DATA_DIR", (support / "data").c_str(), 1);
    setenv("RELEASE_TMP", (support / "tmp").c_str(), 1);  // the app's folder may be read-only
    setenv("RELEASE_DISTRIBUTION", "none", 1);
    setenv("EXIT_WITH_PARENT", "1", 1);
    setenv("ELIXIR_ERL_OPTIONS", "+fnu", 1);
    const std::string log = support / "server.log", path = bin;

    int life[2];
    if (pipe2(life, O_CLOEXEC)) return;
    pid_ = fork();
    if (pid_ == 0) {
      int out = ::open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
      dup2(life[0], 0);
      if (out >= 0) dup2(out, 1), dup2(out, 2);
      execl(path.c_str(), path.c_str(), "start", nullptr);
      _exit(127);
    }
    close(life[0]);
    lifeline_ = life[1];  // the server quits when this closes, even if the app crashes
  }

  void stop() {
    if (lifeline_ >= 0) close(lifeline_);
    lifeline_ = -1;
    if (pid_ <= 0) return;
    for (int i = 0; i < 100; i++) {
      if (waitpid(pid_, nullptr, WNOHANG) == pid_) return void(pid_ = -1);
      usleep(50000);
    }
    kill(pid_, SIGKILL);
    waitpid(pid_, nullptr, 0);
    pid_ = -1;
  }

 private:
  pid_t pid_ = -1;
  int lifeline_ = -1;
};

// ---------------------------------------------------------------- websocket

class LinuxSocket : public Socket {
 public:
  LinuxSocket(const std::string& url, LinuxSocket** current) : current_(current) {
    *current_ = this;
    ws_.setUrl(url);
    ws_.disableAutomaticReconnection();  // the game does that itself
    // Runs on the socket's own thread.
    ws_.setOnMessageCallback([this](const ix::WebSocketMessagePtr& m) {
      using T = ix::WebSocketMessageType;
      if (m->type != T::Open && m->type != T::Message && m->type != T::Close && m->type != T::Error) return;
      std::lock_guard g(lock_);
      events_.emplace_back(m->type == T::Error ? T::Close : m->type, m->str);
    });
    ws_.start();
  }
  ~LinuxSocket() override {
    ws_.stop();
    if (*current_ == this) *current_ = nullptr;
  }
  void send(const std::string& t) override { ws_.sendText(t); }

  // Runs the callbacks for everything that arrived. Only Close may destroy this.
  void pump() {
    for (;;) {
      std::pair<ix::WebSocketMessageType, std::string> e;
      {
        std::lock_guard g(lock_);
        if (events_.empty()) return;
        e = std::move(events_.front());
        events_.pop_front();
      }
      if (e.first == ix::WebSocketMessageType::Message) {
        if (onMessage) onMessage(e.second);
      } else if (e.first == ix::WebSocketMessageType::Open) {
        if (onOpen) onOpen();
      } else {
        if (auto f = onClose) f();
        return;
      }
    }
  }

 private:
  std::mutex lock_;
  std::deque<std::pair<ix::WebSocketMessageType, std::string>> events_;
  LinuxSocket** current_;
  ix::WebSocket ws_;  // last, so its thread stops before the queue goes away
};

// ---------------------------------------------------------------- platform

class LinuxPlatform : public Platform {
 public:
  Input input;
  SDL_Window* window = nullptr;
  Server server;
  LinuxSocket* socket = nullptr;
  std::string customServer, room;
  bool openToNetwork = false;

  LinuxPlatform() : file_(userDir("XDG_CONFIG_HOME", ".config") / "settings.json") {
    std::ifstream in(file_);
    settings_ = nlohmann::json::parse(in, nullptr, false);
    if (!settings_.is_object()) settings_ = nlohmann::json::object();
  }

  void* windowHandle() override {
    return reinterpret_cast<void*>(uintptr_t(SDL_GetNumberProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_WINDOW_NUMBER, 0)));
  }
  void* displayHandle() override { return SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_X11_DISPLAY_POINTER, nullptr); }
  void framebufferSize(int& w, int& h) override { SDL_GetWindowSizeInPixels(window, &w, &h); }
  double seconds() override { return double(SDL_GetTicksNS()) * 1e-9; }
  std::string load(const std::string& k) override {
    auto i = settings_.find(k);
    return i != settings_.end() && i->is_string() ? i->get<std::string>() : "";
  }
  void save(const std::string& k, const std::string& v) override {
    if (load(k) == v && settings_.contains(k)) return;
    settings_[k] = v;
    // Write a new file and swap it in, so a crash cannot lose the player's token.
    fs::path next = file_;
    next += ".new";
    std::ofstream(next) << settings_.dump(2);
    std::error_code ignored;
    fs::rename(next, file_, ignored);
  }
  std::string randomToken() override {
    uint8_t bytes[16];
    if (getrandom(bytes, sizeof bytes, 0) != sizeof bytes) std::abort();
    std::string out;
    for (uint8_t b : bytes) out += "0123456789abcdef"[b >> 4], out += "0123456789abcdef"[b & 15];
    return out;
  }
  void copyText(const std::string& t) override { SDL_SetClipboardText(t.c_str()); }
  std::string serverUrl() override {
    return customServer.empty() ? "ws://127.0.0.1:" + std::to_string(server.port ? server.port : 4000) + "/ws" : customServer;
  }
  std::string launchRoom() override { return room; }
  std::string inviteText(const std::string& code) override {
    if (!customServer.empty()) {
      size_t slash = customServer.find('/', customServer.find("://") + 3);
      return "http" + customServer.substr(2, slash == std::string::npos ? slash : slash - 2) + "/?room=" + code;
    }
    std::string ip = networkAddress();
    if (!openToNetwork || ip.empty()) return code;  // nobody else can reach this computer
    return "http://" + ip + ":" + std::to_string(server.port) + "/?room=" + code;
  }
  std::unique_ptr<Socket> connect(const std::string& url) override { return std::make_unique<LinuxSocket>(url, &socket); }
  bool audioAllowed() override { return true; }

 private:
  static std::string networkAddress() {
    std::string out;
    ifaddrs* all = nullptr;
    if (getifaddrs(&all)) return out;
    for (ifaddrs* i = all; i && out.empty(); i = i->ifa_next) {
      // en* and wl* are wired and wireless cards; the rest are mostly virtual.
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP)) continue;
      if (std::strncmp(i->ifa_name, "e", 1) && std::strncmp(i->ifa_name, "wl", 2)) continue;
      char text[INET_ADDRSTRLEN];
      if (inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr, text, sizeof text)) out = text;
    }
    freeifaddrs(all);
    return out;
  }
  fs::path file_;
  nlohmann::json settings_;
};

// ---------------------------------------------------------------- input

int keyFor(SDL_Scancode code) {
  static const std::pair<SDL_Scancode, Key> map[] = {
      {SDL_SCANCODE_W, Key::W}, {SDL_SCANCODE_A, Key::A}, {SDL_SCANCODE_S, Key::S}, {SDL_SCANCODE_D, Key::D}, {SDL_SCANCODE_Q, Key::Q},
      {SDL_SCANCODE_E, Key::E}, {SDL_SCANCODE_F, Key::F}, {SDL_SCANCODE_R, Key::R}, {SDL_SCANCODE_T, Key::T}, {SDL_SCANCODE_SPACE, Key::Space},
      {SDL_SCANCODE_LSHIFT, Key::Shift}, {SDL_SCANCODE_RSHIFT, Key::Shift}, {SDL_SCANCODE_RETURN, Key::Enter}, {SDL_SCANCODE_KP_ENTER, Key::Enter},
      {SDL_SCANCODE_ESCAPE, Key::Escape}, {SDL_SCANCODE_TAB, Key::Tab}, {SDL_SCANCODE_BACKSPACE, Key::Backspace}, {SDL_SCANCODE_UP, Key::Up},
      {SDL_SCANCODE_DOWN, Key::Down}, {SDL_SCANCODE_LEFT, Key::Left}, {SDL_SCANCODE_RIGHT, Key::Right}, {SDL_SCANCODE_1, Key::N1},
      {SDL_SCANCODE_2, Key::N2}, {SDL_SCANCODE_3, Key::N3}, {SDL_SCANCODE_4, Key::N4}, {SDL_SCANCODE_5, Key::N5}, {SDL_SCANCODE_6, Key::N6}};
  for (auto& [c, k] : map)
    if (c == code) return int(k);
  return -1;
}

void handle(const SDL_Event& e, LinuxPlatform& p) {
  Input& in = p.input;
  auto point = [&](float x, float y) {
    float d = SDL_GetWindowPixelDensity(p.window);
    in.mouseX = x * d, in.mouseY = y * d;
  };
  switch (e.type) {
    case SDL_EVENT_KEY_DOWN: {
      if (e.key.scancode == SDL_SCANCODE_F11 && !e.key.repeat)
        SDL_SetWindowFullscreen(p.window, !(SDL_GetWindowFlags(p.window) & SDL_WINDOW_FULLSCREEN));
      int k = keyFor(e.key.scancode);
      if (k < 0 || (e.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_GUI))) break;
      // Key repeat only matters for deleting text.
      if (!e.key.repeat || k == int(Key::Backspace)) in.pressed[k] = true;
      in.down[k] = true;
      break;
    }
    case SDL_EVENT_KEY_UP:
      if (int k = keyFor(e.key.scancode); k >= 0) in.down[k] = false;
      break;
    case SDL_EVENT_TEXT_INPUT:
      for (const char* c = e.text.text; *c; c++)
        if (*c >= 32 && *c < 127) in.text += *c;
      break;
    case SDL_EVENT_MOUSE_MOTION: point(e.motion.x, e.motion.y); break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
      point(e.button.x, e.button.y);
      if (e.button.button == SDL_BUTTON_LEFT) in.mouseDown = in.mousePressed = true;
      if (e.button.button == SDL_BUTTON_RIGHT) in.rightPressed = true;
      break;
    case SDL_EVENT_MOUSE_BUTTON_UP:
      point(e.button.x, e.button.y);
      if (e.button.button == SDL_BUTTON_LEFT) in.mouseDown = false;
      break;
    case SDL_EVENT_MOUSE_WHEEL: in.wheel += float(e.wheel.integer_y); break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
      // Keys released while another app has focus would otherwise stick.
      for (bool& d : in.down) d = false;
      in.mouseDown = false;
      break;
    default: break;
  }
}

int fail(const char* what) {
  std::fprintf(stderr, "%s: %s\n", what, SDL_GetError());
  SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Mistlefoe", what, nullptr);
  return 1;
}

int run(int argc, char** argv) {
  LinuxPlatform p;
  if (const char* s = std::getenv("MISTLEFOE_SERVER")) p.customServer = s;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--lan") {
      p.openToNetwork = true;
    } else if (a == "--server" && i + 1 < argc) {
      p.customServer = argv[++i];
      if (p.customServer.find("://") == std::string::npos) p.customServer = "ws://" + p.customServer + "/ws";
    } else if (a == "--room" && i + 1 < argc) {
      p.room = argv[++i];
    } else {
      std::printf(
          "Mistlefoe\n\n"
          "  --lan             let others on your network join the built-in server\n"
          "  --server ADDRESS  play on another server, such as 192.168.1.20:4000\n"
          "  --room CODE       go straight to a room\n");
      return a == "--help" || a == "-h" ? 0 : 2;
    }
  }

  // bgfx draws to an X11 window; Wayland desktops provide one through XWayland.
  SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "x11");
  SDL_SetAppMetadata("Mistlefoe", nullptr, "game.mistlefoe");
  if (!SDL_Init(SDL_INIT_VIDEO)) return fail("Mistlefoe needs an X11 or XWayland display");
  p.window = SDL_CreateWindow("Mistlefoe", 1280, 800, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!p.window) return fail("Mistlefoe could not open a window");
  SDL_SetWindowMinimumSize(p.window, 720, 440);
  SDL_StartTextInput(p.window);

  if (p.customServer.empty()) p.server.start(p.openToNetwork);

  bgfx::renderFrame();  // before init: render on this thread
  Game game(p);
  if (!game.init()) return fail("Mistlefoe could not start the graphics. It needs OpenGL ES 3");
  double last = p.seconds();
  for (;;) {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
      if (e.type == SDL_EVENT_QUIT) {
        // Leave without tearing the renderer down.
        p.server.stop();
        std::fflush(nullptr);
        _exit(0);
      }
      handle(e, p);
    }
    if (p.socket) p.socket->pump();
    if (SDL_GetWindowFlags(p.window) & SDL_WINDOW_MINIMIZED) {
      SDL_Delay(16);
      continue;
    }
    double t = p.seconds();
    game.frame(float(t - last), p.input);
    last = t;
    p.input.endFrame();
  }
}

}  // namespace
}  // namespace mf

int main(int argc, char** argv) {
  signal(SIGPIPE, SIG_IGN);
  return mf::run(argc, argv);
}

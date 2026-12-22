// Windows implementation of platform.h, and the app's entry point. Like the Mac
// app, it carries its own copy of the game server and starts it unless told to
// use another one.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <bcrypt.h>
#include <iphlpapi.h>
#include <shlobj.h>
#include <winhttp.h>

#include <bgfx/bgfx.h>

#include <algorithm>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <mutex>
#include <thread>

#include "../../../windows/resource.h"
#include "game/game.h"
#include "platform/platform.h"

namespace fs = std::filesystem;

namespace mf {
namespace {

std::wstring wide(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring out(size_t(n), 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n);
  return out;
}
std::string utf8(const std::wstring& s) {
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(n), 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), out.data(), n, nullptr, nullptr);
  return out;
}

// ---------------------------------------------------------------- settings

constexpr wchar_t kRegistry[] = L"Software\\Mistlefoe";

std::string setting(const std::string& key) {
  wchar_t buf[1024];
  DWORD size = sizeof buf;
  if (RegGetValueW(HKEY_CURRENT_USER, kRegistry, wide(key).c_str(), RRF_RT_REG_SZ, nullptr, buf, &size)) return "";
  return utf8(buf);
}
void setSetting(const std::string& key, const std::string& value) {
  std::wstring v = wide(value);
  RegSetKeyValueW(HKEY_CURRENT_USER, kRegistry, wide(key).c_str(), REG_SZ, v.c_str(), DWORD((v.size() + 1) * sizeof(wchar_t)));
}
bool openToNetwork() { return setting("openToNetwork") == "1"; }

// ---------------------------------------------------------------- bundled server

bool portFree(int port) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
  BOOL on = TRUE;
  setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<char*>(&on), sizeof on);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(u_short(port)), a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  bool ok = bind(s, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
  closesocket(s);
  return ok;
}

class Server {
 public:
  int port = 0;
  ~Server() { stop(); }

  void start(bool open) {
    wchar_t self[MAX_PATH * 4];
    GetModuleFileNameW(nullptr, self, DWORD(std::size(self)));
    fs::path script = fs::path(self).parent_path() / "server" / "bin" / "mistlefoe.bat";
    if (!fs::exists(script)) return;  // a bare build: run the server yourself

    // Keep the same address between launches when possible, for invite links.
    port = 4000;
    while (port < 4100 && !portFree(port)) port++;

    PWSTR local = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return;
    fs::path support = fs::path(local) / "Mistlefoe";
    CoTaskMemFree(local);
    std::error_code ignored;
    fs::create_directories(support, ignored);

    auto env = [](const wchar_t* k, const std::wstring& v) { SetEnvironmentVariableW(k, v.c_str()); };
    env(L"PORT", std::to_wstring(port));
    env(L"BIND", open ? L"0.0.0.0" : L"127.0.0.1");
    env(L"DATA_DIR", (support / "data").wstring());
    env(L"RELEASE_TMP", (support / "tmp").wstring());
    env(L"RELEASE_DISTRIBUTION", L"none");
    env(L"EXIT_WITH_PARENT", L"1");
    env(L"ELIXIR_ERL_OPTIONS", L"+fnu");

    SECURITY_ATTRIBUTES inherit{sizeof inherit, nullptr, TRUE};
    HANDLE in = nullptr;
    HANDLE log = CreateFileW((support / "server.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ, &inherit, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    CreatePipe(&in, &lifeline_, &inherit, 0);
    SetHandleInformation(lifeline_, HANDLE_FLAG_INHERIT, 0);

    // Everything in the job dies with this process, even if it crashes.
    job_ = CreateJobObjectW(nullptr, nullptr);
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
    limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
    SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof limits);

    STARTUPINFOW si{};
    si.cb = sizeof si;
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = in, si.hStdOutput = log, si.hStdError = log;
    PROCESS_INFORMATION pi{};
    std::wstring cmd = L"cmd.exe /d /s /c \"\"" + script.wstring() + L"\" start\"";
    if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr, nullptr, &si, &pi)) {
      AssignProcessToJobObject(job_, pi.hProcess);
      ResumeThread(pi.hThread);
      CloseHandle(pi.hThread);
      process_ = pi.hProcess;
    }
    CloseHandle(in);
    if (log != INVALID_HANDLE_VALUE) CloseHandle(log);
  }

  void stop() {
    if (lifeline_) CloseHandle(lifeline_);  // asks it to shut down and save
    if (process_) {
      WaitForSingleObject(process_, 5000);
      CloseHandle(process_);
    }
    if (job_) CloseHandle(job_);
    lifeline_ = process_ = job_ = nullptr;
  }

 private:
  HANDLE lifeline_ = nullptr, process_ = nullptr, job_ = nullptr;
};

// ---------------------------------------------------------------- websocket

// Shared by the socket and its reader thread. The reader blocks in WinHTTP;
// closing the handles from the main thread is what wakes it up.
struct Link {
  enum class Event { Open, Message, Close };
  std::mutex lock;
  bool alive = true;
  HINTERNET session = nullptr, connection = nullptr, request = nullptr, socket = nullptr;
  std::deque<std::pair<Event, std::string>> events;

  void push(Event e, std::string text = {}) {
    std::lock_guard g(lock);
    if (alive) events.emplace_back(e, std::move(text));
  }
  bool keep(HINTERNET Link::*slot, HINTERNET h) {
    std::lock_guard g(lock);
    if (h && alive) {
      this->*slot = h;
      return true;
    }
    if (h) WinHttpCloseHandle(h);
    return false;
  }
  void closeAll() {
    std::lock_guard g(lock);
    for (HINTERNET* h : {&socket, &request, &connection, &session})
      if (*h) WinHttpCloseHandle(*h), *h = nullptr;
  }
};

void readSocket(Link& l, const std::string& url) {
  // WinHTTP only parses http addresses.
  std::wstring http = wide("http" + url.substr(2));
  URL_COMPONENTS u{};
  u.dwStructSize = sizeof u;
  wchar_t host[256], path[1024];
  u.lpszHostName = host, u.dwHostNameLength = DWORD(std::size(host));
  u.lpszUrlPath = path, u.dwUrlPathLength = DWORD(std::size(path));
  if (!WinHttpCrackUrl(http.c_str(), 0, 0, &u)) return;

  if (!l.keep(&Link::session, WinHttpOpen(L"Mistlefoe", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0))) return;
  if (!l.keep(&Link::connection, WinHttpConnect(l.session, host, u.nPort, 0))) return;
  DWORD flags = u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
  if (!l.keep(&Link::request, WinHttpOpenRequest(l.connection, L"GET", path, nullptr, nullptr, nullptr, flags))) return;
  // No receive timeout: a quiet menu screen is not a lost connection.
  WinHttpSetTimeouts(l.request, 10000, 10000, 10000, 0);
  if (!WinHttpSetOption(l.request, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) return;
  if (!WinHttpSendRequest(l.request, nullptr, 0, nullptr, 0, 0, 0)) return;
  if (!WinHttpReceiveResponse(l.request, nullptr)) return;
  if (!l.keep(&Link::socket, WinHttpWebSocketCompleteUpgrade(l.request, 0))) return;
  l.push(Link::Event::Open);

  std::string text, buf(64 * 1024, 0);
  for (;;) {
    DWORD n = 0;
    WINHTTP_WEB_SOCKET_BUFFER_TYPE type;
    if (WinHttpWebSocketReceive(l.socket, buf.data(), DWORD(buf.size()), &n, &type)) return;
    if (type == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) return;
    text.append(buf.data(), n);
    if (type == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE) l.push(Link::Event::Message, std::move(text)), text.clear();
    if (type == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE) text.clear();
  }
}

class WinSocket : public Socket {
 public:
  WinSocket(const std::string& url, WinSocket** current) : link_(std::make_shared<Link>()), current_(current) {
    *current_ = this;
    std::thread([link = link_, url] {
      readSocket(*link, url);
      link->push(Link::Event::Close);
      link->closeAll();
    }).detach();
  }
  ~WinSocket() override {
    {
      std::lock_guard g(link_->lock);
      link_->alive = false;
      link_->events.clear();
    }
    link_->closeAll();
    if (*current_ == this) *current_ = nullptr;
  }
  void send(const std::string& t) override {
    std::lock_guard g(link_->lock);
    if (link_->socket)
      WinHttpWebSocketSend(link_->socket, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, const_cast<char*>(t.data()), DWORD(t.size()));
  }
  void drop() { link_->closeAll(); }

  // Runs the callbacks for everything that arrived. A callback may destroy this.
  void pump() {
    auto link = link_;
    for (;;) {
      std::pair<Link::Event, std::string> e;
      {
        std::lock_guard g(link->lock);
        if (!link->alive || link->events.empty()) return;
        e = std::move(link->events.front());
        link->events.pop_front();
      }
      if (e.first == Link::Event::Message) {
        if (onMessage) onMessage(e.second);
      } else if (auto f = e.first == Link::Event::Open ? onOpen : onClose) {
        f();
      }
    }
  }

 private:
  std::shared_ptr<Link> link_;
  WinSocket** current_;
};

// ---------------------------------------------------------------- platform

class WinPlatform : public Platform {
 public:
  Input input;
  HWND window = nullptr;
  Server server;
  WinSocket* socket = nullptr;

  void* windowHandle() override { return window; }
  void framebufferSize(int& w, int& h) override {
    RECT r{};
    GetClientRect(window, &r);
    w = r.right, h = r.bottom;
  }
  double seconds() override {
    LARGE_INTEGER t, f;
    QueryPerformanceCounter(&t);
    QueryPerformanceFrequency(&f);
    return double(t.QuadPart) / double(f.QuadPart);
  }
  std::string load(const std::string& k) override { return setting("game." + k); }
  void save(const std::string& k, const std::string& v) override { setSetting("game." + k, v); }
  std::string randomToken() override {
    uint8_t bytes[16];
    if (BCryptGenRandom(nullptr, bytes, sizeof bytes, BCRYPT_USE_SYSTEM_PREFERRED_RNG)) std::abort();
    std::string out;
    for (uint8_t b : bytes) out += "0123456789abcdef"[b >> 4], out += "0123456789abcdef"[b & 15];
    return out;
  }
  void copyText(const std::string& t) override {
    std::wstring w = wide(t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t));
    if (!mem) return;
    std::copy_n(w.c_str(), w.size() + 1, static_cast<wchar_t*>(GlobalLock(mem)));
    GlobalUnlock(mem);
    if (!OpenClipboard(window)) return void(GlobalFree(mem));
    EmptyClipboard();
    if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    CloseClipboard();
  }
  // Empty means the built-in server.
  std::string customServer() {
    wchar_t env[1024];
    DWORD n = GetEnvironmentVariableW(L"MISTLEFOE_SERVER", env, DWORD(std::size(env)));
    return n && n < std::size(env) ? utf8(env) : setting("server");
  }
  std::string serverUrl() override {
    std::string s = customServer();
    return s.empty() ? "ws://127.0.0.1:" + std::to_string(server.port ? server.port : 4000) + "/ws" : s;
  }
  std::string launchRoom() override { return ""; }
  std::string inviteText(const std::string& code) override {
    std::string s = customServer();
    if (!s.empty()) {
      size_t slash = s.find('/', s.find("://") + 3);
      return "http" + s.substr(2, slash == std::string::npos ? slash : slash - 2) + "/?room=" + code;
    }
    std::string ip = networkAddress();
    if (!openToNetwork() || ip.empty()) return code;  // nobody else can reach this PC
    return "http://" + ip + ":" + std::to_string(server.port) + "/?room=" + code;
  }
  std::unique_ptr<Socket> connect(const std::string& url) override {
    if (url.rfind("ws://", 0) && url.rfind("wss://", 0)) return nullptr;
    return std::make_unique<WinSocket>(url, &socket);
  }
  bool audioAllowed() override { return true; }

 private:
  static std::string networkAddress() {
    ULONG size = 32 * 1024;
    std::vector<uint8_t> buf(size);
    auto* all = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buf.data());
    ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER | GAA_FLAG_INCLUDE_GATEWAYS;
    if (GetAdaptersAddresses(AF_INET, flags, nullptr, all, &size)) return "";
    for (auto* a = all; a; a = a->Next) {
      // Only adapters that lead somewhere: this skips virtual ones.
      if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK || !a->FirstGatewayAddress || !a->FirstUnicastAddress) continue;
      char text[INET_ADDRSTRLEN];
      auto* in = reinterpret_cast<sockaddr_in*>(a->FirstUnicastAddress->Address.lpSockaddr);
      if (inet_ntop(AF_INET, &in->sin_addr, text, sizeof text)) return text;
    }
    return "";
  }
};

// ---------------------------------------------------------------- window and input

WinPlatform* g_platform;
Game* g_game;
double g_last;
WINDOWPLACEMENT g_placement{sizeof(WINDOWPLACEMENT)};
HMENU g_menu;

void frame() {
  static bool busy = false;
  if (busy || !g_game) return;
  busy = true;
  if (g_platform->socket) g_platform->socket->pump();
  if (IsIconic(g_platform->window)) {
    Sleep(16);
  } else {
    double t = g_platform->seconds();
    g_game->frame(float(t - g_last), g_platform->input);
    g_last = t;
    g_platform->input.endFrame();
  }
  busy = false;
}

// Scan codes, so WASD stays in place on every keyboard layout.
int keyFor(LPARAM l) {
  static const std::pair<int, Key> map[] = {
      {0x11, Key::W}, {0x1E, Key::A}, {0x1F, Key::S}, {0x20, Key::D}, {0x10, Key::Q}, {0x12, Key::E}, {0x21, Key::F}, {0x13, Key::R},
      {0x14, Key::T}, {0x39, Key::Space}, {0x1C, Key::Enter}, {0x11C, Key::Enter}, {0x01, Key::Escape}, {0x0F, Key::Tab}, {0x0E, Key::Backspace},
      {0x2A, Key::Shift}, {0x36, Key::Shift}, {0x148, Key::Up}, {0x150, Key::Down}, {0x14B, Key::Left}, {0x14D, Key::Right},
      {0x02, Key::N1}, {0x03, Key::N2}, {0x04, Key::N3}, {0x05, Key::N4}, {0x06, Key::N5}, {0x07, Key::N6}};
  int code = int((l >> 16) & 0x1FF);  // the ninth bit marks extended keys
  for (auto& [c, k] : map)
    if (c == code) return int(k);
  return -1;
}

void toggleFullScreen(HWND w) {
  LONG_PTR style = GetWindowLongPtrW(w, GWL_STYLE);
  if (style & WS_OVERLAPPEDWINDOW) {
    MONITORINFO m{};
    m.cbSize = sizeof m;
    GetWindowPlacement(w, &g_placement);
    GetMonitorInfoW(MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST), &m);
    SetWindowLongPtrW(w, GWL_STYLE, style & ~LONG_PTR(WS_OVERLAPPEDWINDOW));
    SetMenu(w, nullptr);
    SetWindowPos(w, HWND_TOP, m.rcMonitor.left, m.rcMonitor.top, m.rcMonitor.right - m.rcMonitor.left, m.rcMonitor.bottom - m.rcMonitor.top,
                 SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
  } else {
    SetWindowLongPtrW(w, GWL_STYLE, style | WS_OVERLAPPEDWINDOW);
    SetMenu(w, g_menu);
    SetWindowPlacement(w, &g_placement);
    SetWindowPos(w, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED);
  }
}

INT_PTR CALLBACK serverDialog(HWND d, UINT msg, WPARAM wp, LPARAM) {
  if (msg == WM_INITDIALOG) {
    SetDlgItemTextW(d, IDC_ADDRESS, wide(setting("server")).c_str());
    return TRUE;
  }
  if (msg != WM_COMMAND) return FALSE;
  if (LOWORD(wp) == IDOK) {
    wchar_t buf[512];
    GetDlgItemTextW(d, IDC_ADDRESS, buf, int(std::size(buf)));
    std::string url = utf8(buf);
    std::erase_if(url, [](char c) { return c == ' ' || c == '\t'; });
    if (!url.empty() && url.find("://") == std::string::npos) url = "ws://" + url + "/ws";
    setSetting("server", url);
    if (url.empty() && !g_platform->server.port) g_platform->server.start(openToNetwork());
    if (g_platform->socket) g_platform->socket->drop();  // the game reconnects by itself
  }
  if (LOWORD(wp) == IDOK || LOWORD(wp) == IDCANCEL) return EndDialog(d, 0), TRUE;
  return FALSE;
}

void command(HWND w, int id) {
  switch (id) {
    case ID_SERVER: DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(IDD_SERVER), w, serverDialog, 0); break;
    case ID_NETWORK:
      setSetting("openToNetwork", openToNetwork() ? "0" : "1");
      // Restarting the server ends any round in progress.
      g_platform->server.stop();
      g_platform->server.start(openToNetwork());
      break;
    case ID_FULLSCREEN: toggleFullScreen(w); break;
    case ID_QUIT: DestroyWindow(w); break;
  }
}

LRESULT CALLBACK windowProc(HWND w, UINT msg, WPARAM wp, LPARAM lp) {
  if (!g_platform) return DefWindowProcW(w, msg, wp, lp);
  Input& in = g_platform->input;
  auto point = [&] { in.mouseX = float(GET_X_LPARAM(lp)), in.mouseY = float(GET_Y_LPARAM(lp)); };
  switch (msg) {
    case WM_KEYDOWN: {
      if (wp == VK_F11 && !(lp & (1 << 30))) toggleFullScreen(w);
      int k = keyFor(lp);
      if (k < 0) return 0;
      // Key repeat only matters for deleting text.
      if (!(lp & (1 << 30)) || k == int(Key::Backspace)) in.pressed[k] = true;
      in.down[k] = true;
      return 0;
    }
    case WM_KEYUP: {
      int k = keyFor(lp);
      if (k >= 0) in.down[k] = false;
      return 0;
    }
    case WM_CHAR:
      if (wp >= 32 && wp < 127) in.text += char(wp);
      return 0;
    case WM_MOUSEMOVE: point(); return 0;
    case WM_LBUTTONDOWN:
      point();
      SetCapture(w);
      in.mouseDown = in.mousePressed = true;
      return 0;
    case WM_LBUTTONUP:
      point();
      ReleaseCapture();
      in.mouseDown = false;
      return 0;
    case WM_RBUTTONDOWN:
      point();
      in.rightPressed = true;
      return 0;
    case WM_MOUSEWHEEL: {
      static int travel = 0;  // precise wheels send fractions of a notch
      travel += GET_WHEEL_DELTA_WPARAM(wp);
      in.wheel += float(travel / WHEEL_DELTA);
      travel %= WHEEL_DELTA;
      return 0;
    }
    case WM_KILLFOCUS:
      // Keys released while another app has focus would otherwise stick.
      for (bool& d : in.down) d = false;
      in.mouseDown = false;
      return 0;
    case WM_INITMENUPOPUP:
      CheckMenuItem(g_menu, ID_NETWORK, openToNetwork() ? MF_CHECKED : MF_UNCHECKED);
      EnableMenuItem(g_menu, ID_NETWORK, g_platform->customServer().empty() ? MF_ENABLED : MF_GRAYED);
      return 0;
    case WM_COMMAND: command(w, LOWORD(wp)); return 0;
    // Windows runs its own message loop while a menu is open or the window is
    // being dragged. A timer keeps the game alive meanwhile.
    case WM_ENTERSIZEMOVE:
    case WM_ENTERMENULOOP: SetTimer(w, 1, 10, nullptr); return 0;
    case WM_EXITSIZEMOVE:
    case WM_EXITMENULOOP: KillTimer(w, 1); return 0;
    case WM_TIMER: frame(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_GETMINMAXINFO: {
      int dpi = int(GetDpiForWindow(w));
      reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {MulDiv(720, dpi, 96), MulDiv(480, dpi, 96)};
      return 0;
    }
    case WM_DPICHANGED: {
      auto* r = reinterpret_cast<RECT*>(lp);
      SetWindowPos(w, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(w, msg, wp, lp);
}

HWND createWindow(HINSTANCE instance) {
  WNDCLASSEXW c{};
  c.cbSize = sizeof c;
  c.lpfnWndProc = windowProc;
  c.hInstance = instance;
  c.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(IDI_APP));
  c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  c.lpszClassName = L"Mistlefoe";
  RegisterClassExW(&c);
  g_menu = LoadMenuW(instance, MAKEINTRESOURCEW(IDR_MENU));

  RECT area{};
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
  UINT dpi = GetDpiForSystem();
  RECT r{0, 0, MulDiv(1280, int(dpi), 96), MulDiv(800, int(dpi), 96)};
  AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, TRUE, 0, dpi);
  int aw = area.right - area.left, ah = area.bottom - area.top;
  int w = std::min<int>(r.right - r.left, aw), h = std::min<int>(r.bottom - r.top, ah);
  return CreateWindowExW(0, c.lpszClassName, L"Mistlefoe", WS_OVERLAPPEDWINDOW, area.left + (aw - w) / 2, area.top + (ah - h) / 2, w, h, nullptr, g_menu,
                         instance, nullptr);
}

int run(HINSTANCE instance, int show) {
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);
  WinPlatform platform;
  platform.window = createWindow(instance);
  if (!platform.window) return 1;
  g_platform = &platform;
  if (platform.customServer().empty()) platform.server.start(openToNetwork());
  ShowWindow(platform.window, show);

  bgfx::renderFrame();  // before init: render on this thread
  auto game = std::make_unique<Game>(platform);
  if (!game->init()) {
    MessageBoxW(platform.window, L"Mistlefoe could not start the graphics. It needs Direct3D 11.", L"Mistlefoe", MB_ICONERROR);
    return 1;
  }
  g_game = game.get();
  g_last = platform.seconds();
  for (;;) {
    MSG m;
    while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
      if (m.message == WM_QUIT) {
        // The window is gone, so leave without tearing the renderer down.
        g_game = nullptr;
        platform.server.stop();
        ExitProcess(0);
      }
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
    frame();
  }
}

}  // namespace
}  // namespace mf

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) { return mf::run(instance, show); }

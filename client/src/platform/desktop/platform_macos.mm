// macOS implementation of platform.h, and the app's entry point. The app carries
// its own copy of the game server and starts it unless told to use another one.
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#import <QuartzCore/CADisplayLink.h>

#include <arpa/inet.h>
#include <bgfx/bgfx.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cmath>

#include "game/game.h"
#include "platform/platform.h"

static NSString* ns(const std::string& s) {
  NSString* out = [NSString stringWithUTF8String:s.c_str()];
  return out ? out : @"";
}
static std::string str(NSString* s) { return s ? std::string(s.UTF8String) : std::string(); }
static NSUserDefaults* defaults() { return NSUserDefaults.standardUserDefaults; }

// ---------------------------------------------------------------- bundled server

static bool portFree(int port) {
  int fd = socket(AF_INET, SOCK_STREAM, 0);
  int on = 1;
  setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  sockaddr_in a{};
  a.sin_family = AF_INET, a.sin_port = htons(uint16_t(port)), a.sin_addr.s_addr = htonl(INADDR_ANY);
  bool ok = bind(fd, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0;
  close(fd);
  return ok;
}

@interface MFServer : NSObject
@property(readonly) int port;
- (void)startOpenToNetwork:(BOOL)open;
- (void)stop;
@end

@implementation MFServer {
  NSTask* _task;
  NSPipe* _lifeline;  // the server quits when this closes, even if the app crashes
}

- (void)startOpenToNetwork:(BOOL)open {
  NSString* bin = [NSBundle.mainBundle.resourcePath stringByAppendingPathComponent:@"server/bin/mistlefoe"];
  if (![NSFileManager.defaultManager isExecutableFileAtPath:bin]) return;  // a bare build: run the server yourself

  // Keep the same address between launches when possible, for invite links.
  int port = 4000;
  while (port < 4100 && !portFree(port)) port++;
  _port = port;

  NSURL* support = [[NSFileManager.defaultManager URLsForDirectory:NSApplicationSupportDirectory inDomains:NSUserDomainMask].firstObject
      URLByAppendingPathComponent:@"Mistlefoe"];
  [NSFileManager.defaultManager createDirectoryAtURL:support withIntermediateDirectories:YES attributes:nil error:nil];
  NSString* log = [support.path stringByAppendingPathComponent:@"server.log"];
  [NSFileManager.defaultManager createFileAtPath:log contents:nil attributes:nil];

  NSMutableDictionary* env = [NSProcessInfo.processInfo.environment mutableCopy];
  env[@"PORT"] = @(port).stringValue;
  env[@"BIND"] = open ? @"0.0.0.0" : @"127.0.0.1";
  env[@"DATA_DIR"] = [support.path stringByAppendingPathComponent:@"data"];
  env[@"RELEASE_TMP"] = [support.path stringByAppendingPathComponent:@"tmp"];  // the bundle is read-only
  env[@"RELEASE_DISTRIBUTION"] = @"none";
  env[@"EXIT_WITH_PARENT"] = @"1";
  env[@"ELIXIR_ERL_OPTIONS"] = @"+fnu";

  _task = [NSTask new];
  _task.executableURL = [NSURL fileURLWithPath:bin];
  _task.arguments = @[ @"start" ];
  _task.environment = env;
  _lifeline = [NSPipe pipe];
  _task.standardInput = _lifeline;
  NSFileHandle* out = [NSFileHandle fileHandleForWritingAtPath:log];
  _task.standardOutput = out;
  _task.standardError = out;
  NSError* error = nil;
  if (![_task launchAndReturnError:&error]) NSLog(@"Could not start the server: %@", error);
}

- (void)stop {
  if (_task.running) {
    [_task terminate];
    [_task waitUntilExit];
  }
  _task = nil;
  _lifeline = nil;
}
@end

// ---------------------------------------------------------------- websocket

namespace mf {
class MacSocket;
}

// Outlives the C++ socket if the system still has callbacks queued for it.
@interface MFSocketDelegate : NSObject <NSURLSessionWebSocketDelegate>
@property mf::MacSocket* owner;
- (void)closed;
@end

namespace mf {
class MacSocket : public Socket {
 public:
  MacSocket(NSURL* url, MacSocket** current) : current_(current) {
    *current_ = this;
    delegate_ = [MFSocketDelegate new];
    delegate_.owner = this;
    session_ = [NSURLSession sessionWithConfiguration:NSURLSessionConfiguration.ephemeralSessionConfiguration
                                             delegate:delegate_
                                        delegateQueue:NSOperationQueue.mainQueue];
    task_ = [session_ webSocketTaskWithURL:url];
    [task_ resume];
    receive(delegate_);
  }
  ~MacSocket() override {
    if (*current_ == this) *current_ = nullptr;
    delegate_.owner = nullptr;
    [task_ cancel];
    [session_ invalidateAndCancel];
  }
  void send(const std::string& text) override {
    [task_ sendMessage:[[NSURLSessionWebSocketMessage alloc] initWithString:ns(text)]
        completionHandler:^(NSError*){}];
  }
  void drop() { [task_ cancel]; }

 private:
  void receive(MFSocketDelegate* d) {
    NSURLSessionWebSocketTask* task = task_;
    [task receiveMessageWithCompletionHandler:^(NSURLSessionWebSocketMessage* m, NSError* error) {
      MacSocket* self = d.owner;
      if (!self) return;
      if (error) return [d closed];
      if (m.type == NSURLSessionWebSocketMessageTypeString && self->onMessage) self->onMessage(str(m.string));
      if (d.owner) self->receive(d);
    }];
  }
  MFSocketDelegate* delegate_;
  NSURLSession* session_;
  NSURLSessionWebSocketTask* task_;
  MacSocket** current_;
};
}  // namespace mf

@implementation MFSocketDelegate
- (void)URLSession:(NSURLSession*)s webSocketTask:(NSURLSessionWebSocketTask*)t didOpenWithProtocol:(NSString*)p {
  if (self.owner && self.owner->onOpen) self.owner->onOpen();
}
- (void)URLSession:(NSURLSession*)s webSocketTask:(NSURLSessionWebSocketTask*)t didCloseWithCode:(NSURLSessionWebSocketCloseCode)c reason:(NSData*)r {
  [self closed];
}
- (void)URLSession:(NSURLSession*)s task:(NSURLSessionTask*)t didCompleteWithError:(NSError*)e {
  [self closed];
}
- (void)closed {
  mf::MacSocket* owner = self.owner;
  if (!owner) return;
  self.owner = nullptr;  // report it once
  // The handler destroys the socket, so run a copy.
  if (auto f = owner->onClose) f();
}
@end

// ---------------------------------------------------------------- platform

namespace mf {

class MacPlatform : public Platform {
 public:
  Input input;
  CAMetalLayer* layer = nil;
  NSView* view = nil;
  MFServer* server = nil;
  MacSocket* socket = nullptr;
  std::string room;

  void* windowHandle() override { return (__bridge void*)layer; }
  void framebufferSize(int& w, int& h) override {
    NSSize s = [view convertSizeToBacking:view.bounds.size];
    w = int(s.width), h = int(s.height);
  }
  double seconds() override { return CACurrentMediaTime(); }
  std::string load(const std::string& k) override { return str([defaults() stringForKey:ns("game." + k)]); }
  void save(const std::string& k, const std::string& v) override { [defaults() setObject:ns(v) forKey:ns("game." + k)]; }
  std::string randomToken() override {
    uint8_t bytes[16];
    arc4random_buf(bytes, sizeof bytes);
    std::string out;
    for (uint8_t b : bytes) out += "0123456789abcdef"[b >> 4], out += "0123456789abcdef"[b & 15];
    return out;
  }
  void copyText(const std::string& t) override {
    [NSPasteboard.generalPasteboard clearContents];
    [NSPasteboard.generalPasteboard setString:ns(t) forType:NSPasteboardTypeString];
  }
  // Empty means the built-in server.
  std::string customServer() {
    const char* env = getenv("MISTLEFOE_SERVER");
    return env ? std::string(env) : str([defaults() stringForKey:@"server"]);
  }
  std::string serverUrl() override {
    std::string s = customServer();
    if (!s.empty()) return s;
    return "ws://127.0.0.1:" + std::to_string(server.port ? server.port : 4000) + "/ws";
  }
  std::string launchRoom() override { return room; }
  std::string inviteText(const std::string& code) override {
    NSURLComponents* c = [NSURLComponents componentsWithString:ns(serverUrl())];
    if (!customServer().empty()) {
      c.scheme = [c.scheme isEqualToString:@"wss"] ? @"https" : @"http";
    } else {
      std::string ip = networkAddress();
      if (![defaults() boolForKey:@"openToNetwork"] || ip.empty()) return code;  // nobody else can reach this Mac
      c.scheme = @"http";
      c.host = ns(ip);
    }
    c.path = @"/";
    c.query = ns("room=" + code);
    return str(c.string);
  }
  std::unique_ptr<Socket> connect(const std::string& url) override {
    NSURL* u = [NSURL URLWithString:ns(url)];
    if (!u || !([u.scheme isEqualToString:@"ws"] || [u.scheme isEqualToString:@"wss"])) return nullptr;
    return std::make_unique<MacSocket>(u, &socket);
  }
  bool audioAllowed() override { return true; }

 private:
  static std::string networkAddress() {
    std::string out;
    ifaddrs* all = nullptr;
    if (getifaddrs(&all)) return out;
    for (ifaddrs* i = all; i && out.empty(); i = i->ifa_next) {
      if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || (i->ifa_flags & IFF_LOOPBACK) || std::string(i->ifa_name).rfind("en", 0)) continue;
      char text[INET_ADDRSTRLEN];
      inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in*>(i->ifa_addr)->sin_addr, text, sizeof text);
      out = text;
    }
    freeifaddrs(all);
    return out;
  }
};

}  // namespace mf

// ---------------------------------------------------------------- window and input

static int keyFor(unsigned short code) {
  using mf::Key;
  static const std::pair<unsigned short, Key> map[] = {
      {13, Key::W}, {0, Key::A}, {1, Key::S}, {2, Key::D}, {12, Key::Q}, {14, Key::E}, {3, Key::F}, {15, Key::R},
      {17, Key::T}, {49, Key::Space}, {36, Key::Enter}, {76, Key::Enter}, {53, Key::Escape}, {48, Key::Tab}, {51, Key::Backspace},
      {126, Key::Up}, {125, Key::Down}, {123, Key::Left}, {124, Key::Right},
      {18, Key::N1}, {19, Key::N2}, {20, Key::N3}, {21, Key::N4}, {23, Key::N5}, {22, Key::N6}};
  for (auto& [c, k] : map)
    if (c == code) return int(k);
  return -1;
}

@interface MFView : NSView
@property mf::Input* input;
@end

@implementation MFView {
  double _scroll;
}
- (BOOL)acceptsFirstResponder { return YES; }
- (BOOL)acceptsFirstMouse:(NSEvent*)e { return YES; }
- (void)updateTrackingAreas {
  [super updateTrackingAreas];
  for (NSTrackingArea* a in self.trackingAreas) [self removeTrackingArea:a];
  [self addTrackingArea:[[NSTrackingArea alloc] initWithRect:NSZeroRect
                                                    options:NSTrackingMouseMoved | NSTrackingActiveInKeyWindow | NSTrackingInVisibleRect
                                                      owner:self
                                                   userInfo:nil]];
}
- (void)viewDidChangeBackingProperties {
  [super viewDidChangeBackingProperties];
  self.layer.contentsScale = self.window.backingScaleFactor;
}
- (void)keyDown:(NSEvent*)e {
  auto& in = *self.input;
  NSString* chars = e.characters;
  if (chars.length == 1) {
    unichar c = [chars characterAtIndex:0];
    if (c >= 32 && c < 127) in.text += char(c);
  }
  int k = keyFor(e.keyCode);
  if (k < 0) return;
  // Key repeat only matters for deleting text.
  if (!e.ARepeat || k == int(mf::Key::Backspace)) in.pressed[k] = true;
  in.down[k] = true;
}
- (void)keyUp:(NSEvent*)e {
  int k = keyFor(e.keyCode);
  if (k >= 0) self.input->down[k] = false;
}
- (void)flagsChanged:(NSEvent*)e {
  bool shift = e.modifierFlags & NSEventModifierFlagShift;
  size_t k = size_t(mf::Key::Shift);
  if (shift && !self.input->down[k]) self.input->pressed[k] = true;
  self.input->down[k] = shift;
}
- (void)point:(NSEvent*)e {
  NSPoint p = [self convertPoint:e.locationInWindow fromView:nil];
  NSPoint b = [self convertPointToBacking:p];
  NSSize size = [self convertSizeToBacking:self.bounds.size];
  self.input->mouseX = float(b.x), self.input->mouseY = float(size.height - b.y);
}
- (void)mouseMoved:(NSEvent*)e { [self point:e]; }
- (void)mouseDragged:(NSEvent*)e { [self point:e]; }
- (void)rightMouseDragged:(NSEvent*)e { [self point:e]; }
- (void)mouseDown:(NSEvent*)e {
  [self point:e];
  self.input->mouseDown = self.input->mousePressed = true;
}
- (void)mouseUp:(NSEvent*)e {
  [self point:e];
  self.input->mouseDown = false;
}
- (void)rightMouseDown:(NSEvent*)e {
  [self point:e];
  self.input->rightPressed = true;
}
- (void)scrollWheel:(NSEvent*)e {
  double d = e.scrollingDeltaY;
  if (d == 0) return;
  if (!e.hasPreciseScrollingDeltas) {
    self.input->wheel += d > 0 ? 1.0f : -1.0f;
    return;
  }
  // A trackpad sends many small moves: count one notch per stretch of travel.
  _scroll += d;
  if (std::fabs(_scroll) >= 24) self.input->wheel += _scroll > 0 ? 1.0f : -1.0f, _scroll = 0;
}
@end

@interface MFApp : NSObject <NSApplicationDelegate, NSWindowDelegate, NSMenuItemValidation>
@end

@implementation MFApp {
  mf::MacPlatform _platform;
  mf::Game* _game;
  NSWindow* _window;
  MFServer* _server;
  CADisplayLink* _link;
  double _last;
}

- (void)buildMenu {
  NSMenu* bar = [NSMenu new];
  NSMenu* app = [NSMenu new];
  [app addItemWithTitle:@"About Mistlefoe" action:@selector(orderFrontStandardAboutPanel:) keyEquivalent:@""];
  [app addItem:NSMenuItem.separatorItem];
  [app addItemWithTitle:@"Connect to Server…" action:@selector(chooseServer:) keyEquivalent:@""].target = self;
  [app addItemWithTitle:@"Let Others on My Network Join" action:@selector(toggleNetwork:) keyEquivalent:@""].target = self;
  [app addItem:NSMenuItem.separatorItem];
  [app addItemWithTitle:@"Hide Mistlefoe" action:@selector(hide:) keyEquivalent:@"h"];
  [app addItemWithTitle:@"Quit Mistlefoe" action:@selector(terminate:) keyEquivalent:@"q"];
  NSMenu* window = [[NSMenu alloc] initWithTitle:@"Window"];
  [window addItemWithTitle:@"Minimize" action:@selector(performMiniaturize:) keyEquivalent:@"m"];
  [window addItemWithTitle:@"Enter Full Screen" action:@selector(toggleFullScreen:) keyEquivalent:@"f"].keyEquivalentModifierMask =
      NSEventModifierFlagCommand | NSEventModifierFlagControl;
  for (NSMenu* m in @[ app, window ]) {
    NSMenuItem* item = [NSMenuItem new];
    item.submenu = m;
    [bar addItem:item];
  }
  NSApp.mainMenu = bar;
  NSApp.windowsMenu = window;
}

- (BOOL)validateMenuItem:(NSMenuItem*)item {
  if (item.action == @selector(toggleNetwork:)) {
    item.state = [defaults() boolForKey:@"openToNetwork"] ? NSControlStateValueOn : NSControlStateValueOff;
    return _platform.customServer().empty();
  }
  return YES;
}

- (void)chooseServer:(id)sender {
  NSAlert* alert = [NSAlert new];
  alert.messageText = @"Connect to a server";
  alert.informativeText = @"Enter an address such as ws://192.168.1.20:4000/ws, or leave it empty to use the server built into this app.";
  NSTextField* field = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 320, 24)];
  field.stringValue = [defaults() stringForKey:@"server"] ?: @"";
  alert.accessoryView = field;
  [alert addButtonWithTitle:@"Connect"];
  [alert addButtonWithTitle:@"Cancel"];
  alert.window.initialFirstResponder = field;
  if ([alert runModal] != NSAlertFirstButtonReturn) return;
  NSString* url = [field.stringValue stringByTrimmingCharactersInSet:NSCharacterSet.whitespaceCharacterSet];
  if (url.length && ![url containsString:@"://"]) url = [NSString stringWithFormat:@"ws://%@/ws", url];
  [defaults() setObject:url forKey:@"server"];
  if (!url.length && !_server.port) [_server startOpenToNetwork:[defaults() boolForKey:@"openToNetwork"]];
  if (_platform.socket) _platform.socket->drop();  // the game reconnects by itself
}

- (void)toggleNetwork:(id)sender {
  [defaults() setBool:![defaults() boolForKey:@"openToNetwork"] forKey:@"openToNetwork"];
  // Restarting the server ends any round in progress.
  [_server stop];
  [_server startOpenToNetwork:[defaults() boolForKey:@"openToNetwork"]];
}

- (void)applicationDidFinishLaunching:(NSNotification*)note {
  [self buildMenu];
  NSRect frame = NSMakeRect(0, 0, 1280, 800);
  _window = [[NSWindow alloc] initWithContentRect:frame
                                        styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskMiniaturizable |
                                                  NSWindowStyleMaskResizable
                                          backing:NSBackingStoreBuffered
                                            defer:NO];
  _window.title = @"Mistlefoe";
  _window.contentMinSize = NSMakeSize(720, 440);
  _window.collectionBehavior = NSWindowCollectionBehaviorFullScreenPrimary;
  _window.delegate = self;
  _window.releasedWhenClosed = NO;
  [_window center];
  [_window setFrameAutosaveName:@"main"];

  MFView* view = [[MFView alloc] initWithFrame:frame];
  view.input = &_platform.input;
  CAMetalLayer* layer = [CAMetalLayer layer];
  view.layer = layer;
  view.wantsLayer = YES;
  _window.contentView = view;
  layer.contentsScale = _window.backingScaleFactor;
  [_window makeFirstResponder:view];

  _server = [MFServer new];
  if (_platform.customServer().empty()) [_server startOpenToNetwork:[defaults() boolForKey:@"openToNetwork"]];
  _platform.server = _server;
  _platform.view = view;
  _platform.layer = layer;

  [_window makeKeyAndOrderFront:nil];
  [NSApp activate];

  bgfx::renderFrame();  // before init: render on this thread
  _game = new mf::Game(_platform);
  if (!_game->init()) {
    NSAlert* alert = [NSAlert new];
    alert.messageText = @"Mistlefoe could not start the graphics.";
    [alert runModal];
    [NSApp terminate:nil];
    return;
  }
  _last = _platform.seconds();
  _link = [view displayLinkWithTarget:self selector:@selector(frame:)];
  [_link addToRunLoop:NSRunLoop.mainRunLoop forMode:NSRunLoopCommonModes];
}

- (void)frame:(CADisplayLink*)link {
  @autoreleasepool {
    double t = _platform.seconds();
    _game->frame(float(t - _last), _platform.input);
    _last = t;
    _platform.input.endFrame();
  }
}

// Keys released while another app has focus would otherwise stick.
- (void)windowDidResignKey:(NSNotification*)note {
  for (bool& d : _platform.input.down) d = false;
  _platform.input.mouseDown = false;
}

- (BOOL)applicationShouldTerminateAfterLastWindowClosed:(NSApplication*)app { return YES; }
- (void)applicationWillTerminate:(NSNotification*)note { [_server stop]; }
@end

int main(int argc, const char** argv) {
  @autoreleasepool {
    NSApplication* app = NSApplication.sharedApplication;
    app.activationPolicy = NSApplicationActivationPolicyRegular;
    static MFApp* delegate;
    delegate = [MFApp new];
    app.delegate = delegate;
    [app run];
  }
  return 0;
}

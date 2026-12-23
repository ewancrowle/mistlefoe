#pragma once
#include <entt/entt.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "audio/audio.h"
#include "core/data.h"
#include "game/components.h"
#include "gfx/renderer.h"
#include "gfx/ui.h"
#include "net/client.h"
#include "platform/platform.h"
#include "world/village.h"

namespace mf {

constexpr int kColors = 10;
Rgb playerColor(int i);

class Game {
 public:
  explicit Game(Platform& p);
  bool init();
  void frame(float dt, const Input& in);

  // For apps the system can hide or hand a link while they run.
  void idle(float dt);  // instead of frame() while nothing is shown
  void silence(bool on) { audio_.suspend(on); }
  void disconnect() { net_.disconnect(); }
  void reconnect() { net_.reconnect(); }
  void invite(const std::string& code);
  bool atTitle() const { return !net_.inRoom() && screen_ == Screen::Title; }

 private:
  enum class Screen { Title, Browse, Create, Join, Shop, HowTo, Settings };
  struct Local {
    V3 pos;
    float vy = 0, yaw = 0, propYaw = 0, sinceSend = 0;
    bool grounded = true;
  };
  struct Target {  // what the pointer is on
    V3 point;
    int prop = -1;  // placed prop index
    bool any = false;
  };
  struct FrostField {
    V3 at;
    float radius, left;
  };
  struct FeedLine {
    std::string text;
    Color color;
    float age = 0;
  };
  struct ChatLine {
    std::string from, text;
    int color;
    bool team;
    float age = 0;
  };

  // scene.cpp
  void buildScene();
  void drawScene(float dt);
  void drawBody(const NetBody& b, Avatar& a, V3 pos, float yaw, const PlayerInfo* who);
  void drawShape(int prop, V3 pos, float yaw, float stretch, float lean, float flash, float frost);
  void burst(V3 at, int n, Rgb c, float speed, float size, float ttl, float gravity = 9, float glow = 0);
  void spawnText(V3 at, const std::string& s, Rgb c);
  float frostAt(V3 p) const;

  // game.cpp
  void bindNetwork();
  void handleEvent(const nlohmann::json& e);
  void applySnapshot(const std::vector<SnapRow>& rows);
  void controls(float dt);
  void walk(float dt);
  void updateEffects(float dt);
  void updateCamera(float dt);
  Target pick() const;
  void leaveRoom();
  void saveSettings();
  V3 bodyPosition(int id) const;
  bool seeking() const { return self_ && self_->role == Role::Seeker; }
  bool hiding() const { return self_ && self_->role == Role::Hider; }
  bool playing() const { return net_.phase == Phase::Hiding || net_.phase == Phase::Hunt; }
  bool blindfolded() const { return net_.inRoom() && net_.phase == Phase::Hiding && seeking(); }
  int ownProp() const;
  void toast(const std::string& s, Color c);
  void feed(const std::string& s, Color c);

  // screens.cpp
  void drawUi(float dt);
  void titleScreen();
  void browseScreen();
  void createScreen();
  void joinScreen();
  void shopPanel(float x, float y);
  void howToScreen();
  void settingsScreen();
  void hud(float dt);
  void worldLabels();
  void toolBar();
  void statusBox();
  void lobbyPanel();
  void resultsPanel();
  void pauseMenu();
  void scoreboard();
  void chatBox(float dt);
  void coinCounter(float x, float y);
  bool backButton(float x, float y);
  float modal(const std::string& title, float w, float h, Color cloth, float& x);
  static std::string statText(const Upgrade& u, int level);
  bool buyButton(const Upgrade& u, float x, float y, float w, float h);

  // touch.cpp: the same screens for phones and tablets
  void readTouch();
  void readPad(float dt);
  bool covered() const { return paused_ || shopOpen_ || settingsOpen_ || howOpen_ || peopleOpen_ || net_.phase == Phase::Results; }
  float viewMetres(float desktop) const;
  float sheet(const char* id, const std::string& title, float w, Color cloth, float& x, bool* back, float top = 0);
  void touchMenus();
  void touchTitle();
  void touchBrowse();
  void touchCreate();
  void touchJoin();
  void touchSettings(bool& open);
  void touchHowTo(bool& open);
  void touchShop(bool* back, float top = 0);
  void touchHud(float dt);
  void touchLobby(float mid);
  void touchPads(float dt);
  void touchTaunts();
  void touchPause();
  void touchPeople();
  void touchResults();
  void touchChat(float mid);

  Platform& platform_;
  Renderer renderer_;
  Ui ui_;
  Audio audio_;
  Village village_;
  Client net_;
  entt::registry reg_;
  Input in_;
  double now_ = 0, lastFrame_ = 0;

  std::vector<MeshId> propMesh_;
  MeshId player_ = -1, hat_ = -1, snowball_ = -1, spark_ = -1, note_ = -1, ring_ = -1, star_ = -1;

  Local me_;
  const PlayerInfo* self_ = nullptr;
  Camera cam_;
  float camYawTarget_ = kPi / 4, night_ = 0.2f, shake_ = 0, wash_ = 0;
  Rgb washColor_;
  Pulse pulse_;
  float pulseMax_ = 0;
  Target target_;
  std::vector<FrostField> frost_;
  float fireLeft_ = 0;
  Phase lastPhase_ = Phase::Lobby;
  int lastTick_ = 0;

  // Where the player points in the world: the mouse, or a finger that is not
  // busy with the joystick or a button.
  struct Pointer {
    float x = 0, y = 0;
    bool here = false, down = false, pressed = false;
  } pointer_;
  enum class Job { None, Ui, Stick, World };
  std::map<long, Job> jobs_;  // what each finger on the screen is doing
  struct Stick {
    bool on = false;
    V2 base, tip;  // UI units
    float x = 0, y = 0;  // -1 to 1, y up
  } stick_;
  // A controller, on devices that also have a touch screen. Whichever was used last leads.
  struct Pad {
    bool here = false, leads = false;
    bool choosing = false;  // the lobby's buttons have it
    bool aiming = false;    // the right stick has moved the aim away from straight ahead
    V2 aim;                 // from the player, in pixels
    float idle = 0, repeat = 0;
    int dx = 0, dy = 0;
  } pad_;
  bool peopleOpen_ = false, walked_ = false, threw_ = false, awake_ = false, invited_ = false;

  Screen screen_ = Screen::Title;
  std::string name_ = "Guest", token_, codeField_, roomField_, chatField_, invite_;
  int color_ = 0, createMax_ = 10, createBots_ = 4, pixel_ = 0, volume_ = 8, music_ = 5;
  bool createPublic_ = true, paused_ = false, shopOpen_ = false, taunting_ = false, chatting_ = false, settingsOpen_ = false;
  bool howOpen_ = false, seekTab_ = true;
  float refresh_ = 0, coinPulse_ = 0, copied_ = 0;
  int shownCoins_ = -1;
  std::vector<FeedLine> feed_;
  std::vector<ChatLine> chat_;
  std::string toast_;
  Color toastColor_{0xffffff};
  float toastAge_ = 9;
};

}  // namespace mf

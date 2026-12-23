#pragma once
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "core/math.h"
#include "platform/platform.h"

namespace mf {

enum class Phase { Lobby, Countdown, Hiding, Hunt, Results };
enum class Role { None, Hider, Seeker };

struct PlayerInfo {
  int id = 0, color = 0, earned = 0;
  std::string name;
  Role role = Role::None;
  bool host = false, bot = false, late = false;
};

struct RoomRow {
  std::string code, name, phase;
  int players = 0, max = 0, bots = 0;
};

struct SnapRow {
  int id;
  V3 pos;
  float yaw;
  int prop, flags;
};
enum SnapFlags { Frozen = 1, Stunned = 2, Boosted = 4, Chilled = 8 };

struct DecoyRow {
  int id;
  V3 pos;
  float yaw;
  int prop;
};

// Own condition. Times count down locally between updates.
struct Me {
  float hp = 100, hpMax = 100, warmth = 100;
  float cooldown[3] = {}, taunt = 0, frozen = 0, stunned = 0, chilled = 0, boost = 0;
  int earned = 0;
};

// Speaks the protocol of server/lib/mistlefoe/{socket,room}.ex and mirrors
// what the server says. Holds no opinions about presentation.
class Client {
 public:
  explicit Client(Platform& p) : platform_(p) {}
  void update(float dt);

  bool online() const { return online_; }
  bool inRoom() const { return selfId >= 0; }
  const PlayerInfo* self() const { return find(selfId); }
  const PlayerInfo* find(int id) const {
    auto it = players.find(id);
    return it == players.end() ? nullptr : &it->second;
  }
  int upgrade(const std::string& id) const {
    auto it = upgrades.find(id);
    return it == upgrades.end() ? 0 : it->second;
  }

  void identify(const std::string& token, const std::string& name, int color);
  void send(nlohmann::json j);
  void disconnect();  // until the next update()
  void reconnect() { retry_ = 0; }  // without the usual wait

  // --- mirrored state
  int coins = 0;
  std::map<std::string, int> upgrades;
  std::vector<RoomRow> rooms;
  int selfId = -1;
  std::string code, roomName;
  bool isPublic = false;
  bool chat = true;  // whether this server lets players chat
  int maxPlayers = 0;
  std::map<int, PlayerInfo> players;
  Phase phase = Phase::Lobby;
  float phaseLeft = 0, phaseTotal = 1;
  std::string winner;
  Me me;

  std::function<void(const std::vector<SnapRow>&)> onSnapshot;
  std::function<void(const std::vector<DecoyRow>&)> onDecoys;
  std::function<void(const nlohmann::json&)> onEvent;  // server "ev" messages
  std::function<void(V3, bool hard)> onFix;
  std::function<void()> onJoined, onLeft, onPhase;
  std::function<void(const std::string& from, int color, const std::string& text, bool team)> onChat;
  std::function<void(const std::string&)> onError;

 private:
  void receive(const std::string& text);
  void dropped();

  Platform& platform_;
  std::unique_ptr<Socket> socket_;
  bool online_ = false;
  float retry_ = 0, backoff_ = 0.5f;
  std::string hello_;
};

}  // namespace mf

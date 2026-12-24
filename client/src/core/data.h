#pragma once
#include <cstddef>
#include <string>
#include <vector>

#include "core/math.h"

namespace mf {

struct Blob {
  const unsigned char* data;
  size_t size;
};
Blob embedded(const char* name);

struct PropKind {
  std::string id, name;
  float r, h;
  int hp;
};

struct Taunt {
  std::string id, name;
  int coins;
  float loud, secs;
};

struct Upgrade {
  std::string id, name, desc, unit;
  bool seeker;
  int slot;  // 1..3 active tools, 0 always on
  int cost[3];
  float value[3];
  int cooldown[3];
};

// shared/game.json. The server reads the same file.
struct GameData {
  float half, radius, height, hiderSpeed, seekerSpeed, lobbySpeed, gravity, jump, boost;
  float shotRange, shotCooldown, morphRange, freezeRadius, stunRadius, radarRing, tauntCooldown;
  std::vector<PropKind> props;
  std::vector<Taunt> taunts;
  std::vector<Upgrade> upgrades;

  int propId(const std::string& id) const;
  const Upgrade* tool(bool seeker, int slot) const;
};

const GameData& gameData();

}  // namespace mf

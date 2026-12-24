#include "core/data.h"

#include <nlohmann/json.hpp>

namespace mf {

static GameData load() {
  Blob b = embedded("game.json");
  auto j = nlohmann::json::parse(b.data, b.data + b.size);
  GameData d;
  auto& p = j["player"];
  d.half = j["world_half"];
  d.radius = p["radius"];
  d.height = p["height"];
  d.hiderSpeed = p["hider_speed"];
  d.seekerSpeed = p["seeker_speed"];
  d.lobbySpeed = p["lobby_speed"];
  d.gravity = p["gravity"];
  d.jump = p["jump"];
  d.boost = j["boost"];
  d.shotRange = j["shot"]["range"];
  d.shotCooldown = j["shot"]["cooldown"];
  d.morphRange = j["morph_range"];
  d.freezeRadius = j["freeze_radius"];
  d.stunRadius = j["stun_radius"];
  d.radarRing = j["radar_ring"];
  d.tauntCooldown = j["taunt_cooldown"];
  for (auto& e : j["props"]) d.props.push_back({e["id"], e["name"], e["r"], e["h"], e["hp"]});
  for (auto& e : j["taunts"]) d.taunts.push_back({e["id"], e["name"], e["coins"], e["loud"], e["secs"]});
  for (auto& e : j["upgrades"]) {
    Upgrade u{e["id"], e["name"], e["desc"], e["unit"], e["role"] == "seeker", e["slot"], {}, {}, {}};
    for (int i = 0; i < 3; i++) {
      u.cost[i] = e["cost"][i];
      u.value[i] = e["value"][i];
      u.cooldown[i] = e["cooldown"][i];
    }
    d.upgrades.push_back(u);
  }
  return d;
}

const GameData& gameData() {
  static const GameData d = load();
  return d;
}

int GameData::propId(const std::string& id) const {
  for (size_t i = 0; i < props.size(); i++)
    if (props[i].id == id) return int(i);
  return -1;
}

const Upgrade* GameData::tool(bool seeker, int slot) const {
  for (auto& u : upgrades)
    if (u.seeker == seeker && u.slot == slot) return &u;
  return nullptr;
}

}  // namespace mf

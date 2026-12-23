#include "net/client.h"

namespace mf {

using nlohmann::json;

void Client::identify(const std::string& token, const std::string& name, int color) {
  hello_ = json{{"t", "hello"}, {"token", token}, {"name", name}, {"color", color}}.dump();
  if (online_) socket_->send(hello_);
}

void Client::send(json j) {
  if (online_) socket_->send(j.dump());
}

void Client::update(float dt) {
  auto fall = [dt](float& v) { v = std::max(0.0f, v - dt); };
  fall(phaseLeft);
  for (float& c : me.cooldown) fall(c);
  for (float* v : {&me.taunt, &me.frozen, &me.stunned, &me.chilled, &me.boost}) fall(*v);

  if (socket_ || hello_.empty()) return;
  retry_ -= dt;
  if (retry_ > 0) return;
  socket_ = platform_.connect(platform_.serverUrl());
  if (!socket_) {
    retry_ = backoff_ = std::min(backoff_ * 2, 8.0f);
    return;
  }
  socket_->onOpen = [this] {
    online_ = true;
    backoff_ = 0.5f;
    socket_->send(hello_);
  };
  socket_->onMessage = [this](const std::string& s) { receive(s); };
  socket_->onClose = [this] { dropped(); };
}

void Client::dropped() {
  bool was = inRoom();
  online_ = false;
  selfId = -1;
  players.clear();
  retry_ = backoff_ = std::min(backoff_ * 2, 8.0f);
  if (was && onLeft) onLeft();
  if (was && onError) onError("Lost the connection to the village");
  socket_.reset();
}

void Client::disconnect() {
  if (socket_) dropped();
}

static Phase phaseOf(const std::string& s) {
  if (s == "countdown") return Phase::Countdown;
  if (s == "hiding") return Phase::Hiding;
  if (s == "hunt") return Phase::Hunt;
  if (s == "results") return Phase::Results;
  return Phase::Lobby;
}

void Client::receive(const std::string& text) {
  json m = json::parse(text, nullptr, false);
  if (!m.is_object() || !m.contains("t")) return;
  const std::string t = m["t"];

  if (t == "s") {
    std::vector<SnapRow> rows;
    for (auto& r : m["s"]) rows.push_back({r[0], {r[1], r[2], r[3]}, r[4], r[5], r[6]});
    if (onSnapshot) onSnapshot(rows);
  } else if (t == "ev") {
    if (onEvent) onEvent(m);
  } else if (t == "me") {
    auto s = [&](const char* k) { return m[k].get<float>() / 1000; };
    me.hp = m["hp"], me.hpMax = m["hpmax"], me.warmth = m["warm"], me.earned = m["earned"];
    for (int i = 0; i < 3; i++) me.cooldown[i] = m["cd"][i].get<float>() / 1000;
    me.taunt = s("taunt"), me.frozen = s("frozen"), me.stunned = s("stunned"), me.chilled = s("chilled"), me.boost = s("boost");
  } else if (t == "roster") {
    players.clear();
    for (auto& p : m["p"]) {
      const std::string role = p["role"], first = p["first"];
      players[p["id"]] = {p["id"], p["c"], p["earned"], p["name"],
                          role == "hider" ? Role::Hider : role == "seeker" ? Role::Seeker : Role::None, p["host"], p["bot"], first == "late"};
    }
  } else if (t == "phase") {
    phase = phaseOf(m["phase"]);
    phaseLeft = m["left"].get<float>() / 1000;
    phaseTotal = std::max(1.0f, m["total"].get<float>() / 1000);
    winner = m["winner"].is_string() ? m["winner"].get<std::string>() : "";
    if (onPhase) onPhase();
  } else if (t == "decoys") {
    std::vector<DecoyRow> rows;
    for (auto& r : m["d"]) rows.push_back({r[0], {r[1], r[2], r[3]}, r[4], r[5]});
    if (onDecoys) onDecoys(rows);
  } else if (t == "fix") {
    if (onFix) onFix({m["p"][0], m["p"][1], m["p"][2]}, m.value("hard", false));
  } else if (t == "welcome" || t == "profile") {
    if (t == "welcome") chat = m.value("chat", true);
    coins = m["coins"];
    upgrades = m["ups"].get<std::map<std::string, int>>();
  } else if (t == "rooms") {
    rooms.clear();
    for (auto& r : m["rooms"]) rooms.push_back({r["code"], r["name"], r["phase"], r["n"], r["max"], r["bots"]});
  } else if (t == "joined") {
    selfId = m["id"], code = m["code"], roomName = m["name"], isPublic = m["public"], maxPlayers = m["max"];
    me = {};
    if (onJoined) onJoined();
  } else if (t == "left") {
    selfId = -1;
    players.clear();
    if (onLeft) onLeft();
  } else if (t == "chat") {
    if (onChat) onChat(m["from"], m["c"], m["m"], m["team"]);
  } else if (t == "error") {
    if (onError) onError(m["m"]);
  }
}

}  // namespace mf

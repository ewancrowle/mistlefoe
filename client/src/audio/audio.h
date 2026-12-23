#pragma once
#include <memory>

#include "core/math.h"

namespace mf {

enum class Sfx { Click, Throw, Splat, Hurt, Pop, Morph, Coin, Radar, Freeze, Stun, Dash, Cocoa, Bell, Tick, Win, Lose, Step, Deny, Start };

// Every sound is synthesised; there are no samples to load.
class Audio {
 public:
  Audio();
  ~Audio();
  void start();  // once the platform allows it
  void suspend(bool on);  // while the app is in the background
  void setVolume(float effects, float music);
  void setListener(V3 at, V3 right);
  void play(Sfx s, float volume = 1);
  void playAt(Sfx s, V3 pos, float loud = 18);
  void taunt(int index, V3 pos, float loud);
  void setMusic(bool on);  // a music box in the menu and lobby

 private:
  struct Impl;
  std::unique_ptr<Impl> d_;
};

}  // namespace mf

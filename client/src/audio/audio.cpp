#include "audio/audio.h"

#include <atomic>
#include <mutex>
#include <vector>

#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_ENGINE
#define MA_NO_NODE_GRAPH
#define MA_NO_RESOURCE_MANAGER
#define MINIAUDIO_IMPLEMENTATION
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include <miniaudio.h>
#pragma clang diagnostic pop

namespace mf {

namespace {
constexpr float kRate = 44100;

enum class Wave { Sine, Bell, Buzz, Square, Noise, Voice };

// One note: a pitch sweep through a waveform with an attack/decay envelope.
struct Note {
  Wave wave;
  float at, dur;     // seconds
  float f0, f1;      // Hz
  float vol;
  float cutoff = 1;  // one-pole low-pass, 0..1
};

struct Voice {
  Note n;
  float t = 0, phase = 0, lp = 0, lp2 = 0;
  float left = 1, right = 1;
};

float midi(float n) { return 440.0f * std::pow(2.0f, (n - 69) / 12); }

using Notes = std::vector<Note>;

void tune(Notes& out, Wave w, std::initializer_list<std::pair<float, float>> seq, float beat, float vol, float cutoff = 1) {
  float t = 0;
  for (auto [n, len] : seq) {
    if (n > 0) out.push_back({w, t, len * beat * (w == Wave::Bell ? 2.4f : 0.92f), midi(n), midi(n), vol, cutoff});
    t += len * beat;
  }
}

Notes effect(Sfx s) {
  Notes n;
  switch (s) {
    case Sfx::Click: n = {{Wave::Sine, 0, 0.05f, 900, 600, 0.25f}}; break;
    case Sfx::Throw: n = {{Wave::Noise, 0, 0.14f, 0, 0, 0.32f, 0.35f}, {Wave::Sine, 0, 0.12f, 420, 760, 0.12f}}; break;
    case Sfx::Splat: n = {{Wave::Noise, 0, 0.12f, 0, 0, 0.55f, 0.16f}, {Wave::Noise, 0.03f, 0.18f, 0, 0, 0.2f, 0.5f}}; break;
    case Sfx::Hurt: n = {{Wave::Square, 0, 0.09f, 520, 300, 0.2f, 0.5f}, {Wave::Square, 0.08f, 0.14f, 360, 170, 0.2f, 0.5f}}; break;
    case Sfx::Pop: n = {{Wave::Sine, 0, 0.12f, 260, 1100, 0.4f}, {Wave::Noise, 0, 0.1f, 0, 0, 0.3f, 0.5f}}; break;
    case Sfx::Morph: n = {{Wave::Sine, 0, 0.1f, 330, 660, 0.25f}, {Wave::Sine, 0.07f, 0.14f, 500, 990, 0.25f}, {Wave::Noise, 0, 0.16f, 0, 0, 0.14f, 0.3f}}; break;
    case Sfx::Coin: n = {{Wave::Bell, 0, 0.18f, midi(88), midi(88), 0.18f}, {Wave::Bell, 0.07f, 0.4f, midi(93), midi(93), 0.2f}}; break;
    case Sfx::Radar: n = {{Wave::Sine, 0, 0.9f, 1250, 1180, 0.25f}, {Wave::Sine, 0.32f, 0.9f, 1250, 1180, 0.12f}, {Wave::Bell, 0, 0.8f, 1900, 1900, 0.08f}}; break;
    case Sfx::Freeze: for (int i = 0; i < 7; i++) n.push_back({Wave::Bell, i * 0.035f, 0.5f, midi(96 - i * 2.0f), midi(95 - i * 2.0f), 0.11f}); n.push_back({Wave::Noise, 0, 0.5f, 0, 0, 0.18f, 0.6f}); break;
    case Sfx::Stun: n = {{Wave::Noise, 0, 0.45f, 0, 0, 0.6f, 0.22f}, {Wave::Sine, 0, 0.3f, 180, 60, 0.5f}, {Wave::Sine, 0.05f, 0.7f, 2400, 2300, 0.06f}}; break;
    case Sfx::Dash: n = {{Wave::Noise, 0, 0.35f, 0, 0, 0.3f, 0.45f}, {Wave::Sine, 0, 0.3f, 300, 1200, 0.18f}}; break;
    case Sfx::Cocoa: n = {{Wave::Sine, 0, 0.12f, 300, 480, 0.25f}, {Wave::Sine, 0.13f, 0.12f, 340, 520, 0.25f}, {Wave::Sine, 0.26f, 0.2f, 380, 640, 0.25f}}; break;
    case Sfx::Bell: n = {{Wave::Bell, 0, 3.2f, midi(55), midi(55), 0.5f}, {Wave::Bell, 0.9f, 3.2f, midi(51), midi(51), 0.5f}}; break;
    case Sfx::Tick: n = {{Wave::Square, 0, 0.04f, 1000, 900, 0.12f, 0.6f}}; break;
    case Sfx::Win: tune(n, Wave::Bell, {{72, .5f}, {76, .5f}, {79, .5f}, {84, 1}, {79, .5f}, {84, 2}}, 0.24f, 0.25f); break;
    case Sfx::Lose: tune(n, Wave::Bell, {{72, 1}, {70, 1}, {68, 1}, {67, 2}}, 0.26f, 0.22f); break;
    case Sfx::Step: n = {{Wave::Noise, 0, 0.05f, 0, 0, 0.1f, 0.12f}}; break;
    case Sfx::Deny: n = {{Wave::Square, 0, 0.1f, 190, 170, 0.14f, 0.4f}, {Wave::Square, 0.11f, 0.14f, 150, 140, 0.14f, 0.4f}}; break;
    case Sfx::Start: tune(n, Wave::Bell, {{67, .5f}, {67, .5f}, {72, 1.5f}}, 0.22f, 0.3f); break;
  }
  return n;
}

Notes tauntNotes(int k) {
  Notes n;
  switch (k) {
    case 0:  // sneeze
      n = {{Wave::Voice, 0, 0.22f, 330, 420, 0.3f}, {Wave::Voice, 0.24f, 0.14f, 420, 520, 0.3f}, {Wave::Noise, 0.42f, 0.2f, 0, 0, 0.8f, 0.55f}, {Wave::Voice, 0.42f, 0.22f, 520, 260, 0.45f}};
      break;
    case 1:  // jingle bells
      tune(n, Wave::Bell, {{76, 1}, {76, 1}, {76, 2}, {76, 1}, {76, 1}, {76, 2}}, 0.16f, 0.4f);
      break;
    case 2:  // goose
      n = {{Wave::Buzz, 0, 0.16f, 370, 300, 0.5f, 0.5f}, {Wave::Buzz, 0.24f, 0.34f, 430, 280, 0.6f, 0.5f}};
      break;
    case 3:  // ho ho ho
      for (int i = 0; i < 3; i++) {
        n.push_back({Wave::Noise, i * 0.42f, 0.07f, 0, 0, 0.2f, 0.2f});
        n.push_back({Wave::Voice, i * 0.42f + 0.05f, 0.3f, 150.0f - i * 10, 105.0f - i * 8, 0.8f});
      }
      break;
    case 4:  // kazoo: deck the halls
      tune(n, Wave::Buzz, {{79, 1.5f}, {77, .5f}, {76, 1}, {74, 1}, {72, 1}, {74, 1}, {76, 1}, {72, 1}, {74, .5f}, {76, .5f}, {77, .5f}, {74, .5f}, {76, 1.5f}, {74, .5f}, {72, 1}, {71, 1}, {72, 2}}, 0.19f, 0.34f, 0.42f);
      break;
    default:  // party cracker
      n = {{Wave::Noise, 0, 0.06f, 0, 0, 1.2f, 0.9f}, {Wave::Sine, 0, 0.1f, 200, 60, 0.9f}};
      for (int i = 0; i < 12; i++) n.push_back({Wave::Bell, 0.1f + i * 0.06f, 0.35f, midi(84 + (i * 5) % 14), midi(84 + (i * 5) % 14), 0.16f});
      n.push_back({Wave::Buzz, 0.15f, 0.7f, 500, 900, 0.28f, 0.5f});
  }
  return n;
}

// Public-domain carols, as (note, beats).
struct Carol { float beat; std::vector<std::pair<float, float>> notes; };
const std::vector<Carol>& carols() {
  static const std::vector<Carol> c = {
      // Silent Night
      {0.52f, {{79, 1.5f}, {81, .5f}, {79, 1}, {76, 3}, {79, 1.5f}, {81, .5f}, {79, 1}, {76, 3}, {86, 2}, {86, 1}, {83, 3}, {84, 2}, {84, 1}, {79, 3},
               {81, 2}, {81, 1}, {84, 1.5f}, {83, .5f}, {81, 1}, {79, 1.5f}, {81, .5f}, {79, 1}, {76, 3}, {86, 2}, {86, 1}, {89, 1.5f}, {86, .5f}, {83, 1}, {84, 3}, {88, 3},
               {84, 1.5f}, {79, .5f}, {76, 1}, {79, 1.5f}, {77, .5f}, {74, 1}, {72, 5}, {0, 4}}},
      // Good King Wenceslas
      {0.36f, {{79, 1}, {79, 1}, {79, 1}, {81, 1}, {79, 1}, {79, 1}, {74, 2}, {76, 1}, {74, 1}, {76, 1}, {78, 1}, {79, 2}, {79, 2}, {79, 1}, {79, 1}, {79, 1}, {81, 1}, {79, 1}, {79, 1}, {74, 2},
               {76, 1}, {74, 1}, {76, 1}, {78, 1}, {79, 2}, {79, 2}, {86, 1}, {84, 1}, {83, 1}, {81, 1}, {83, 1}, {81, 1}, {79, 2}, {76, 1}, {74, 1}, {76, 1}, {78, 1}, {79, 2}, {79, 2}, {0, 4}}},
      // O Christmas Tree
      {0.44f, {{74, 1}, {79, .75f}, {79, .25f}, {79, 1.5f}, {81, .5f}, {83, .75f}, {83, .25f}, {83, 1.5f}, {83, .5f}, {81, .5f}, {83, .5f}, {84, 1}, {78, 1}, {81, 1}, {79, 1.5f}, {0, .5f},
               {74, 1}, {79, .75f}, {79, .25f}, {79, 1.5f}, {81, .5f}, {83, .75f}, {83, .25f}, {83, 1.5f}, {83, .5f}, {81, .5f}, {83, .5f}, {84, 1}, {78, 1}, {81, 1}, {79, 2}, {0, 4}}},
  };
  return c;
}
}  // namespace

struct Audio::Impl {
  ma_device device{};
  bool started = false;
  std::mutex lock;  // the callback runs on its own thread outside the web
  std::vector<Voice> voices;
  float fx = 0.8f, music = 0.45f, musicGain = 0;
  bool musicOn = false;
  size_t carol = 0, note = 0;
  float nextNote = 0.6f, wind = 0, windLp = 0, windPhase = 0;
  uint32_t seed = 1;
  V3 ear, right{1, 0, 0};

  float noise() {
    seed = seed * 1664525 + 1013904223;
    return float(int32_t(seed)) / 2147483648.0f;
  }

  void add(const Notes& notes, float l, float r) {
    std::lock_guard g(lock);
    if (voices.size() > 96) return;
    for (auto& n : notes) voices.push_back({n, -n.at, 0, 0, 0, l, r});
  }

  float sample(Voice& v) {
    auto& n = v.n;
    float k = v.t / n.dur, f = lerp(n.f0, n.f1, k);
    v.phase += f / kRate;
    if (v.phase > 1) v.phase -= std::floor(v.phase);
    float p = v.phase * 2 * kPi, s = 0, env = std::min(1.0f, v.t / 0.006f) * (1 - k);
    switch (n.wave) {
      case Wave::Sine: s = std::sin(p); break;
      case Wave::Bell: {
        // Inharmonic partials that die away faster the higher they are.
        float e = std::exp(-4.0f * k);
        float t = v.t * 2 * kPi * f;
        s = std::sin(t) * e + 0.5f * std::sin(t * 2.76f) * e * e + 0.25f * std::sin(t * 5.4f) * e * e * e;
        env = std::min(1.0f, v.t / 0.002f) * (1 - k);
        break;
      }
      case Wave::Buzz: s = (2 * v.phase - 1) * 0.6f + (std::sin(p * 3) + std::sin(p * 5)) * 0.25f; env = std::min({1.0f, v.t / 0.02f, (n.dur - v.t) / 0.04f}); break;
      case Wave::Square: s = v.phase < 0.5f ? 1.0f : -1.0f; break;
      case Wave::Noise: s = noise(); break;
      case Wave::Voice: {
        // A pulse train shaped towards an "oh" with two broad formants.
        float h = 0;
        for (int i = 1; i <= 12; i++) {
          float hz = f * i, a = std::exp(-std::pow((hz - 430) / 210, 2.0f)) + 0.45f * std::exp(-std::pow((hz - 830) / 180, 2.0f));
          h += std::sin(p * i) * a;
        }
        s = h * 0.7f;
        env = std::min({1.0f, v.t / 0.03f, (n.dur - v.t) / 0.1f});
        break;
      }
    }
    if (n.cutoff < 1) {
      v.lp += (s - v.lp) * n.cutoff;
      v.lp2 += (v.lp - v.lp2) * n.cutoff;
      s = v.lp2 * 1.6f;
    }
    return s * env * n.vol;
  }

  void render(float* out, uint32_t frames) {
    std::lock_guard g(lock);
    for (uint32_t i = 0; i < frames; i++) {
      float dt = 1 / kRate;
      musicGain += ((musicOn ? 1.0f : 0.0f) - musicGain) * 0.00002f;
      nextNote -= dt;
      if (nextNote <= 0 && musicGain > 0.02f) {
        auto& c = carols()[carol];
        auto [n, len] = c.notes[note];
        if (n > 0) {
          float v = 0.16f * music;
          voices.push_back({{Wave::Bell, 0, 1.8f, midi(n), midi(n), v}, 0, 0, 0, 0, -0.9f, -0.75f});
          if (note % 3 == 0) voices.push_back({{Wave::Bell, 0, 2.2f, midi(n - 24), midi(n - 24), v * 0.8f}, 0, 0, 0, 0, -0.7f, -0.9f});
        }
        nextNote = len * c.beat;
        if (++note >= c.notes.size()) note = 0, carol = (carol + 1) % carols().size();
      } else if (nextNote <= 0) {
        nextNote = 0.1f;
      }
      float l = 0, r = 0;
      for (auto& v : voices) {
        if (v.t >= 0) {
          float s = sample(v);
          // Music voices carry negative gains and skip the effects volume.
          bool m = v.left < 0;
          l += s * (m ? -v.left * musicGain : v.left * fx);
          r += s * (m ? -v.right * musicGain : v.right * fx);
        }
        v.t += dt;
      }
      windPhase += dt * 0.11f;
      windLp += (noise() - windLp) * (0.012f + 0.008f * std::sin(windPhase * 2 * kPi));
      float w = windLp * 0.22f * fx;
      l += w, r += w;
      // Soft clip keeps a busy moment from crackling.
      out[i * 2] = l / (1 + std::fabs(l) * 0.6f);
      out[i * 2 + 1] = r / (1 + std::fabs(r) * 0.6f);
      if ((i & 63) == 0) std::erase_if(voices, [](const Voice& v) { return v.t >= v.n.dur; });
    }
  }

  // Volume and pan for a sound in the world.
  bool place(V3 pos, float loud, float& l, float& r) {
    V3 d = pos - ear;
    float dist = std::hypot(d.x, d.z);
    float g = clamp(1 - dist / (loud * 1.15f), 0, 1);
    if (g <= 0) return false;
    g = g * g * 0.85f + 0.12f * g;
    float pan = clamp(dot(d, right) / 9, -1, 1) * 0.8f;
    l = g * std::sqrt(0.5f * (1 - pan)) * 1.41f;
    r = g * std::sqrt(0.5f * (1 + pan)) * 1.41f;
    return true;
  }
};

Audio::Audio() : d_(new Impl) {}
Audio::~Audio() {
  if (d_->started) ma_device_uninit(&d_->device);
}

void Audio::start() {
  if (d_->started) return;
  ma_device_config c = ma_device_config_init(ma_device_type_playback);
  c.playback.format = ma_format_f32;
  c.playback.channels = 2;
  c.sampleRate = uint32_t(kRate);
  c.pUserData = d_.get();
  c.dataCallback = [](ma_device* dev, void* out, const void*, ma_uint32 frames) { static_cast<Impl*>(dev->pUserData)->render(static_cast<float*>(out), frames); };
  if (ma_device_init(nullptr, &c, &d_->device) != MA_SUCCESS) return;
  d_->started = ma_device_start(&d_->device) == MA_SUCCESS;
}

void Audio::suspend(bool on) {
  if (!d_->started) return;
  if (on) ma_device_stop(&d_->device);
  else ma_device_start(&d_->device);
}

void Audio::setVolume(float effects, float music) { d_->fx = effects, d_->music = music; }
void Audio::setListener(V3 at, V3 right) { d_->ear = at, d_->right = right; }
void Audio::setMusic(bool on) { d_->musicOn = on; }

void Audio::play(Sfx s, float volume) {
  if (d_->started) d_->add(effect(s), volume, volume);
}

void Audio::playAt(Sfx s, V3 pos, float loud) {
  float l, r;
  if (d_->started && d_->place(pos, loud, l, r)) d_->add(effect(s), l, r);
}

void Audio::taunt(int k, V3 pos, float loud) {
  float l, r;
  if (d_->started && d_->place(pos, loud, l, r)) d_->add(tauntNotes(k), l, r);
}

}  // namespace mf

// ================================================================================
// CORE - The sounds behind the easter egg
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         sound.h
// Purpose:      Note tables and timing for the hidden sound page: three washing
//               machine jingles, "Die Forelle" and a synthesised fart. Decides what
//               the speaker should be doing at a given moment; the platform layer
//               makes the noise. No hardware here, so the timing is unit tested.
// Source:       dpx_cyd_spkrtestr v0.6.2 (forelle.h, beeps.h, system_beeps.h and
//               playFart in main.cpp). Note values and gaps are the owner's, tuned
//               by ear there: change them there first.
// ================================================================================
#pragma once
#include <stdint.h>

enum SoundId { SND_NONE, SND_ON, SND_OFF, SND_SELECT, SND_FART, SND_FORELLE, SND_COUNT };
const char *soundName(SoundId id);
SoundId soundByName(const char *name);             // SND_NONE if unknown
uint32_t soundMs(SoundId id);                      // whole length; 0 for the fart (random)

static const uint8_t VOL_DUTY[4] = {8, 24, 64, 128};   // PWM duty of 256; 128 = loudest square wave

// Steps through a jingle. Call at() often; it says which tone belongs to `now`.
class SoundPlayer {
 public:
  SoundPlayer() : id_(SND_NONE), idx_(0), gap_(false), end_(0) {}
  void start(SoundId id, uint32_t now);
  void stop() { id_ = SND_NONE; }
  SoundId playing() const { return id_; }
  uint16_t at(uint32_t now);                       // Hz, 0 = silent. playing() turns NONE at the end
 private:
  SoundId id_; uint16_t idx_; bool gap_; uint32_t end_;
  void begin(uint16_t idx, uint32_t t0);
};

// One fart, sample by sample at 8 kHz, different for every seed.
class Fart {
 public:
  static const int RATE = 8000;
  explicit Fart(uint32_t seed);
  bool next(uint8_t &v, int vol);                  // 8-bit DAC value; false when it's over
 private:
  uint32_t rng_, n_, total_; int seg_; float f_, fEnd_, flut_, duty_, phase_, flutPhase_, jitter_; bool sputter_;
  float rnd(float lo, float hi);
};

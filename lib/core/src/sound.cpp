// File: sound.cpp -- see sound.h. PROJECT: dpx_cyd_wled_remote
#include "sound.h"
#include <math.h>
#include <string.h>

// {Hz, ms}, lengths include the silent tail. Measured from the owner's own machine.
struct Tone { uint16_t hz, ms; };
static const Tone ON[] = {{2217, 365}, {1760, 190}, {1480, 165}, {2217, 205}, {1760, 150}, {2637, 650}};
static const Tone OFF[] = {{2217, 360}, {2637, 180}, {1976, 180}, {2217, 180}, {1760, 180}, {1480, 600}};      // also ends the song
static const Tone SELECT[] = {{1760, 90}, {1976, 100}, {2637, 450}};
// {MIDI note, sixteenths}, 0 = rest. Schubert, "Die Forelle", as the machine plays it.
static const uint8_t FORELLE[][2] = {
  {88,2}, {93,2}, {93,2}, {97,2}, {97,2}, {93,4},
  {88,2}, {88,2}, {88,3}, {88,1}, {95,1}, {93,1},
  {92,1}, {90,1}, {88,4}, {0,2}, {88,2}, {93,2},
  {93,2}, {97,2}, {97,2}, {93,4}, {88,2}, {93,2},
  {92,2}, {90,1}, {92,1}, {93,2}, {87,2}, {88,4},
  {0,2}, {88,2}, {92,2}, {92,2}, {93,1}, {92,1},
  {90,1}, {92,1}, {93,4}, {88,2}, {93,2}, {92,2},
  {92,2}, {92,1}, {98,1}, {95,1}, {92,1}, {93,4},
  {0,2}, {93,2}, {90,2}, {90,2}, {90,2}, {93,2},
  {93,4}, {88,2}, {88,2}, {88,3}, {88,1}, {95,2},
  {92,2}, {93,4}, {0,2}, {93,2}, {92,1}, {90,1},
  {90,2}, {90,1}, {93,1}, {92,1}, {95,1}, {93,4},
  {88,2}, {88,2}, {88,3}, {88,1}, {95,2}, {92,2},
  {93,4},
};
static const int UNIT_MS = 150, GAP_MS = 30, CHIME_PAUSE_MS = 300;
#define LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))

static const char *const NAMES[SND_COUNT] = {"none", "on", "off", "select", "fart", "forelle"};
const char *soundName(SoundId id) { return NAMES[id]; }
SoundId soundByName(const char *n) { for (int i = 1; i < SND_COUNT; i++) if (!strcmp(n, NAMES[i])) return (SoundId)i; return SND_NONE; }

// Tone idx of a sound; false past the end.
static bool toneAt(SoundId id, int idx, Tone &t) {
  const Tone *s = ON; int n = 0;
  if (id == SND_ON) n = LEN(ON);
  else if (id == SND_OFF) { s = OFF; n = LEN(OFF); }
  else if (id == SND_SELECT) { s = SELECT; n = LEN(SELECT); }
  else if (id == SND_FORELLE) {
    if (idx < LEN(FORELLE)) {
      const int m = FORELLE[idx][0]; t.hz = m ? (uint16_t)(440.f * powf(2.f, (m - 69) / 12.f) + .5f) : 0; t.ms = FORELLE[idx][1] * UNIT_MS; return true;
    }
    idx -= LEN(FORELLE); if (!idx) { t.hz = 0; t.ms = CHIME_PAUSE_MS; return true; }
    idx--; s = OFF; n = LEN(OFF);
  }
  if (idx >= n) return false;
  t = s[idx]; return true;
}
uint32_t soundMs(SoundId id) { uint32_t ms = 0; Tone t; for (int i = 0; toneAt(id, i, t); i++) ms += t.ms; return ms; }

// A short silent tail keeps repeated notes apart.
static int gapOf(const Tone &t) { return !t.hz ? 0 : t.ms / 3 < GAP_MS ? t.ms / 3 : GAP_MS; }
void SoundPlayer::start(SoundId id, uint32_t now) { id_ = id; begin(0, now); }
void SoundPlayer::begin(uint16_t i, uint32_t t0) { Tone t; idx_ = i; gap_ = false; if (toneAt(id_, i, t)) end_ = t0 + t.ms - gapOf(t); else id_ = SND_NONE; }
uint16_t SoundPlayer::at(uint32_t now) {
  Tone t;
  // Phases chain from the schedule, not from `now`, so a late call doesn't stretch the tune.
  while (id_ != SND_NONE && (int32_t)(now - end_) >= 0) {
    toneAt(id_, idx_, t);
    if (!gap_ && gapOf(t)) { gap_ = true; end_ += gapOf(t); } else begin(idx_ + 1, end_);
  }
  if (id_ == SND_NONE || gap_) return 0;
  toneAt(id_, idx_, t); return t.hz;
}

// ─── Fart ───────────────────────────────────────────────────────────────────────
float Fart::rnd(float lo, float hi) { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return lo + (hi - lo) * (rng_ >> 8) / 16777216.f; }
Fart::Fart(uint32_t seed) : rng_(seed ? seed : 1), n_(0), seg_(0), phase_(0), flutPhase_(0), jitter_(0), sputter_(false) {
  for (int i = 0; i < 4; i++) rnd(0, 1);
  total_ = (uint32_t)(rnd(.9f, 1.6f) * RATE); f_ = rnd(95, 140); fEnd_ = rnd(50, 70); flut_ = rnd(18, 32); duty_ = rnd(.25f, .4f);
}
bool Fart::next(uint8_t &out, int vol) {
  static const float GAIN[4] = {.12f, .3f, .6f, 1.f};
  if (n_ >= total_) return false;
  const float t = (float)n_++ / total_;
  if (!seg_) {                                      // every 5 ms: wander, and later on, sputter
    seg_ = RATE / 200; jitter_ = (jitter_ + rnd(-6, 6)) * .85f;
    sputter_ = t > .55f && rnd(0, 1) < .18f + .4f * (t - .55f);
  }
  seg_--;
  phase_ += (f_ + (fEnd_ - f_) * t + jitter_) / RATE; if (phase_ >= 1) phase_ -= 1;
  flutPhase_ += flut_ / RATE; if (flutPhase_ >= 1) flutPhase_ -= 1;
  const float s = (phase_ < duty_ ? 1.f : -.45f) + rnd(-.35f, .35f);
  float env = t < .03f ? t / .03f : t > .8f ? (1 - t) / .2f : 1.f;
  env *= .55f + .45f * sinf(6.2831853f * flutPhase_); if (sputter_) env *= .05f;
  const int v = 128 + (int)(120.f * GAIN[vol & 3] * env * s);
  out = v < 0 ? 0 : v > 255 ? 255 : v; return true;
}

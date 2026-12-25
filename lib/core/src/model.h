// ================================================================================
// CORE - WLED model
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         model.h
// Purpose:      What we know about the light we're controlling (state, effects,
//               palettes, presets, live LED colours) plus the outgoing half: local
//               edits are applied here immediately, then merged into one compact
//               JSON command by takeCommand().
// Dependencies: json_sax.h, gfx.h (Rgb)
//
// OPTIMISTIC EDITS. WLED broadcasts its state up to a second after a change, so a
// slider that simply trusted broadcasts would jump back under your finger. Every
// locally edited field is "held" for HOLD_MS: broadcasts can't overwrite it.
// ================================================================================
#pragma once
#include "gfx.h"
#include "json_sax.h"
#include <string>
#include <vector>

// Many short strings in one allocation instead of hundreds (heap fragmentation).
class StrTab {
 public:
  void clear() { arena_.clear(); off_.clear(); }
  void add(const char *s) { off_.push_back((uint32_t)arena_.size()); arena_.append(s); arena_.push_back(0); }
  int  size() const { return (int)off_.size(); }
  const char *operator[](int i) const { return i >= 0 && i < size() ? arena_.c_str() + off_[i] : ""; }
  void swap(StrTab &o) { arena_.swap(o.arena_); off_.swap(o.off_); }
 private:
  std::string arena_; std::vector<uint32_t> off_;
};

struct Seg {
  uint8_t id, bri, fx, pal, sx, ix, c1, c2, c3, cct, lc;
  bool on, sel; uint16_t start, stop;
  uint8_t col[3][4];                               // r,g,b,w x (Fx, Bg, Cs)
  char name[24];
  Rgb rgbOf(int i) const { return rgb(col[i][0], col[i][1], col[i][2]); }
};

struct State {
  static const int MAX_SEG = 32;
  bool on, nl; uint8_t bri, nlDur, mainseg, nseg; int16_t ps, pl;
  Seg seg[MAX_SEG];
};

struct Info {
  char name[33], ver[20], mac[13], arch[12];
  int leds, fps, pwr, rssi, uptime, vid; bool live; char liveMode[16];
  uint8_t lc; int mw, mh; long pmt; int fxcount, palcount;
};

struct Preset { uint8_t id; bool playlist; };

enum Field { F_ON, F_BRI, F_FX, F_PAL, F_SX, F_IX, F_C1, F_C2, F_C3, F_CCT, F_COL0, F_COL1, F_COL2, F_SEL, F_NL, F_COUNT };

class Model {
 public:
  static const uint32_t HOLD_MS = 1600;
  static const int PAL_STOPS = 16, MAX_LIVE = 1024;

  State st; Info info;
  bool haveState;
  bool presetsKnown;                               // presets.json has been read for this light (empty is a valid answer)
  StrTab effects, fxdata, palettes, presetNames;
  std::vector<uint8_t> fxOrder;                    // display order: Solid, then A-Z
  std::vector<Preset> presets;                     // parallel to presetNames, by name
  std::vector<uint16_t> palStops;                  // PAL_STOPS 565 colours per palette
  std::vector<uint8_t> palKind;                    // 0 unknown, 1 fixed, 2 uses colour slots, 3 random
  uint16_t live[MAX_LIVE]; int liveW, liveH; uint32_t liveSeq;
  uint32_t stateRev, assetRev;                     // bump = something to redraw

  Model() { clear(); }
  void clear();

  // ── incoming ──
  bool onMessage(const char *json, size_t n, uint32_t now);   // WS text frame
  void onLive(const uint8_t *p, size_t n);                    // WS binary frame
  void finishEffects();                                       // build fxOrder
  void finishPresets();

  // ── what the UI shows ──
  int  curIndex() const;                           // first selected segment, else main
  Seg &cur() { return st.seg[curIndex()]; }
  const Seg &cur() const { return st.seg[curIndex()]; }
  bool allSelected() const;
  int  light() const { return info.lc ? info.lc : 1; }        // 1 RGB, 2 white, 4 CCT
  // Label of slider i (0 speed, 1 intensity, 2-4 custom) for effect fx; false = unused.
  bool sliderLabel(int fx, int i, char *out, size_t cap) const;
  char fxFlag(int fx) const;                       // 'a' audio reactive, '2' needs a matrix, 0
  void palettePreview(int pal, Rgb out[PAL_STOPS]) const;

  // ── local edits (all optimistic) ──
  void setOn(bool on, uint32_t now);
  void setBri(int v, uint32_t now);
  void setFx(int fx, uint32_t now);
  void setPal(int pal, uint32_t now);
  void setParam(int i, int v, uint32_t now);       // i as in sliderLabel()
  void setCct(int v, uint32_t now);
  void setColor(int slot, const uint8_t rgbw[4], uint32_t now);
  void setNightlight(bool on, int minutes, uint32_t now);
  void cycleSegment(uint32_t now);                 // all -> 1st -> 2nd -> ... -> all
  void applyPreset(int id, uint32_t now);
  // Save the light's current state as preset `id` (1..250) under `name`. Queued as its own
  // {"psave":..} command, sent after any pending edits so they are part of what gets saved.
  void savePreset(int id, const char *name);
  int  firstFreePreset() const;                    // lowest unused slot 1..250, or 0 when all are taken
  bool hasPreset(int id) const;
  bool held(Field f, uint32_t now) const { return heldAt_[f] && now - heldAt_[f] < HOLD_MS; }

  // Next command to send, or "" -- merges every edit since the last call.
  std::string takeCommand();
  bool commandPending() const { return dirty_ || preset_ > 0 || saveId_ > 0; }
  uint32_t lastEdit() const { return lastEdit_; }

 private:
  uint32_t heldAt_[F_COUNT]; uint32_t dirty_, lastEdit_; int preset_, saveId_; std::string saveName_;
  void edit(Field f, uint32_t now) { heldAt_[f] = now ? now : 1; dirty_ |= 1u << f; lastEdit_ = now; stateRev++; }
  template <class T> void eachSel(T fn) {
    bool any = false;
    for (int i = 0; i < st.nseg; i++) if (st.seg[i].sel) { fn(st.seg[i]); any = true; }
    if (!any && st.nseg) fn(cur());
  }
  void commit(const State &n, uint32_t now);
  std::string takeSave();
};

// Asset readers: feed them the HTTP body as it arrives.
class StringArrayReader : public JsonSax {         // /json/eff, /json/pal, /json/fxdata
 public: StrTab out;
 protected: void value(Type t, const char *s, long) { if (depth() == 1) out.add(t == STR ? s : ""); }
};
class PresetReader : public JsonSax {              // /presets.json
 public: StrTab names; std::vector<Preset> list;
  PresetReader() : id_(0), pl_(false), any_(false) { name_[0] = 0; }
 protected:
  void value(Type t, const char *s, long n); void begin(bool a); void end(bool a);
 private: int id_; bool pl_, any_; char name_[40];
};
class PaletteReader : public JsonSax {             // /json/palx?page=N
 public:
  Model *m; int pages;
  explicit PaletteReader(Model *mm) : m(mm), pages(0), n_(0), slots_(false), rnd_(false) {}
 protected:
  void value(Type t, const char *s, long n); void end(bool a);
 private: struct Stop { uint8_t p, r, g, b; } s_[24]; int n_; bool slots_, rnd_; uint8_t v_[4];
};

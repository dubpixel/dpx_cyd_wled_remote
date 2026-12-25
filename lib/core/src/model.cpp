// File: model.cpp -- see model.h. PROJECT: dpx_cyd_wled_remote
#include "model.h"
#include <algorithm>
#include <stdio.h>
#include <stdlib.h>

template <int N> static void cpy(char (&d)[N], const char *s) { strncpy(d, s, N - 1); d[N - 1] = 0; }
static int clampi(long v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : (int)v; }

void Model::clear() {
  memset(&st, 0, sizeof st); memset(&info, 0, sizeof info); memset(live, 0, sizeof live);
  memset(heldAt_, 0, sizeof heldAt_);
  st.ps = st.pl = -1; haveState = false;
  effects.clear(); fxdata.clear(); palettes.clear(); presetNames.clear();
  fxOrder.clear(); presets.clear(); palStops.clear(); palKind.clear();
  liveW = liveH = 0; liveSeq = 0; dirty_ = 0; preset_ = 0; saveId_ = 0; saveName_.clear(); presetsKnown = false; lastEdit_ = 0;
  stateRev++; assetRev++;
}

// ─── State + info ───────────────────────────────────────────────────────────────
// Accepts {"state":{..},"info":{..}} (what WLED broadcasts) and a bare state object.
class StateReader : public JsonSax {
 public:
  State s; Info i; bool gotState, gotInfo; int lcs[State::MAX_SEG], nlc;
  explicit StateReader(const Info &old) : i(old), gotState(false), gotInfo(false), nlc(0) {
    memset(&s, 0, sizeof s); s.ps = s.pl = -1; i.mw = i.mh = 0; i.live = false; i.liveMode[0] = 0;
  }
 protected:
  void value(Type t, const char *v, long n) {
    if (is(0, "info")) { infoValue(t, v, n); return; }
    int b = is(0, "state") ? 1 : 0, d = depth() - b;
    const char *k = key(b);
    if (d == 1) {
      if (!strcmp(k, "on")) { s.on = n; gotState = true; } else if (!strcmp(k, "bri")) s.bri = clampi(n, 0, 255);
      else if (!strcmp(k, "ps")) s.ps = n; else if (!strcmp(k, "pl")) s.pl = n;
      else if (!strcmp(k, "mainseg")) s.mainseg = clampi(n, 0, 255);
    } else if (d == 2 && !strcmp(k, "nl")) {
      if (is(b + 1, "on")) s.nl = n; else if (is(b + 1, "dur")) s.nlDur = clampi(n, 0, 255);
    } else if (d >= 3 && !strcmp(k, "seg")) {
      int x = index(b + 1);
      if (x < 0 || x >= State::MAX_SEG) return;
      if (x >= s.nseg) { s.nseg = x + 1; s.seg[x].id = x; s.seg[x].on = true; }
      segValue(s.seg[x], b, d, v, n);
    }
  }
  void segValue(Seg &g, int b, int d, const char *v, long n) {
    const char *k = key(b + 2); uint8_t u = clampi(n, 0, 255);
    if (d == 5 && !strcmp(k, "col")) { int c = index(b + 3), h = index(b + 4); if (c >= 0 && c < 3 && h >= 0 && h < 4) g.col[c][h] = u; return; }
    if (d != 3) return;
    if (!strcmp(k, "id")) g.id = u; else if (!strcmp(k, "on")) g.on = n; else if (!strcmp(k, "bri")) g.bri = u;
    else if (!strcmp(k, "fx")) g.fx = u; else if (!strcmp(k, "pal")) g.pal = u; else if (!strcmp(k, "sx")) g.sx = u;
    else if (!strcmp(k, "ix")) g.ix = u; else if (!strcmp(k, "c1")) g.c1 = u; else if (!strcmp(k, "c2")) g.c2 = u;
    else if (!strcmp(k, "c3")) g.c3 = u; else if (!strcmp(k, "sel")) g.sel = n; else if (!strcmp(k, "n")) cpy(g.name, v);
    else if (!strcmp(k, "start")) g.start = clampi(n, 0, 65535); else if (!strcmp(k, "stop")) g.stop = clampi(n, 0, 65535);
    // cct may be 0-255 or Kelvin (1900-10091), exactly as WLED accepts it
    else if (!strcmp(k, "cct")) g.cct = n > 255 ? clampi((n - 1900) / 32, 0, 255) : u;
  }
  void infoValue(Type, const char *v, long n) {
    gotInfo = true;
    const char *k = key(1), *k2 = key(2);
    if (depth() == 2) {
      if (!strcmp(k, "name")) cpy(i.name, v); else if (!strcmp(k, "ver")) cpy(i.ver, v);
      else if (!strcmp(k, "mac")) cpy(i.mac, v); else if (!strcmp(k, "arch")) cpy(i.arch, v);
      else if (!strcmp(k, "live")) i.live = n; else if (!strcmp(k, "lm")) cpy(i.liveMode, v);
      else if (!strcmp(k, "vid")) i.vid = n; else if (!strcmp(k, "uptime")) i.uptime = n;
      else if (!strcmp(k, "fxcount")) i.fxcount = n; else if (!strcmp(k, "palcount")) i.palcount = n;
    } else if (depth() == 3) {
      if (!strcmp(k, "leds")) {
        if (!strcmp(k2, "count")) i.leds = n; else if (!strcmp(k2, "fps")) i.fps = n;
        else if (!strcmp(k2, "pwr")) i.pwr = n; else if (!strcmp(k2, "lc")) i.lc = clampi(n, 0, 255);
      } else if (!strcmp(k, "wifi") && !strcmp(k2, "rssi")) i.rssi = n;
      else if (!strcmp(k, "fs") && !strcmp(k2, "pmt")) i.pmt = n;
    } else if (depth() == 4 && !strcmp(k, "leds")) {
      if (!strcmp(k2, "matrix")) { if (is(3, "w")) i.mw = n; else if (is(3, "h")) i.mh = n; }
      else if (!strcmp(k2, "seglc") && nlc < State::MAX_SEG) lcs[nlc++] = n;
    }
  }
};

bool Model::onMessage(const char *json, size_t n, uint32_t now) {
  // ~2.5 KB: heap, not the 8 KB Arduino loop stack.
  StateReader *r = new StateReader(info);
  bool ok = r->feed(json, n) && r->done();
  if (ok && r->gotInfo) info = r->i;
  if (ok && r->gotState) {
    for (int k = 0; k < r->s.nseg; k++) r->s.seg[k].lc = k < r->nlc ? r->lcs[k] : info.lc;
    commit(r->s, now);
  }
  bool got = ok && r->gotState;
  delete r;
  return got;
}

void Model::commit(const State &n, uint32_t now) {
  State old = st; st = n;
  if (haveState) {                                 // keep whatever the finger just did
    if (held(F_ON, now)) st.on = old.on;
    if (held(F_BRI, now)) st.bri = old.bri;
    if (held(F_NL, now)) { st.nl = old.nl; st.nlDur = old.nlDur; }
    for (int i = 0; i < st.nseg; i++) for (int j = 0; j < old.nseg; j++) if (old.seg[j].id == st.seg[i].id) {
      Seg &a = st.seg[i]; const Seg &o = old.seg[j];
      if (held(F_SEL, now)) a.sel = o.sel;
      if (!o.sel && j != curIndex()) continue;     // edits only ever touch selected segments
      if (held(F_FX, now)) a.fx = o.fx;   if (held(F_PAL, now)) a.pal = o.pal;
      if (held(F_SX, now)) a.sx = o.sx;   if (held(F_IX, now)) a.ix = o.ix;
      if (held(F_C1, now)) a.c1 = o.c1;   if (held(F_C2, now)) a.c2 = o.c2;
      if (held(F_C3, now)) a.c3 = o.c3;   if (held(F_CCT, now)) a.cct = o.cct;
      for (int c = 0; c < 3; c++) if (held((Field)(F_COL0 + c), now)) memcpy(a.col[c], o.col[c], 4);
    }
  }
  haveState = true; stateRev++;
}

void Model::onLive(const uint8_t *p, size_t n) {
  if (n < 5 || p[0] != 'L') return;
  size_t pos = p[1] == 2 ? 4 : 2; int w, h;
  int cnt = (int)((n - pos) / 3);
  if (p[1] == 2) { w = p[2]; h = p[3]; if (!w || !h) return; } else { w = cnt; h = 1; }
  if (cnt > MAX_LIVE) cnt = MAX_LIVE;
  if (h > 1 && w * h > cnt) h = cnt / w;
  if (h < 1) return;
  if (h == 1) w = cnt;
  for (int i = 0; i < w * h; i++) { const uint8_t *c = p + pos + i * 3; live[i] = to565(rgb(c[0], c[1], c[2])); }
  liveW = w; liveH = h; liveSeq++;
}

// ─── Assets ─────────────────────────────────────────────────────────────────────
struct FxLess { const StrTab &t; explicit FxLess(const StrTab &s) : t(s) {}
  bool operator()(uint8_t a, uint8_t b) const { return strcasecmp(t[a], t[b]) < 0; } };

void Model::finishEffects() {
  fxOrder.clear();
  for (int i = 1; i < effects.size() && i < 256; i++) {
    const char *n = effects[i];
    if (!*n || !strcmp(n, "RSVD") || n[0] == '-') continue;    // reserved slots
    if (fxFlag(i) == '2' && !info.mw) continue;                // 2D-only on a plain strip
    fxOrder.push_back(i);
  }
  std::sort(fxOrder.begin(), fxOrder.end(), FxLess(effects));
  if (effects.size()) fxOrder.insert(fxOrder.begin(), 0);
  assetRev++;
}

void Model::finishPresets() {
  std::vector<int> o; for (int i = 0; i < (int)presets.size(); i++) o.push_back(i);
  struct L { const std::vector<Preset> &p; bool operator()(int a, int b) const { return p[a].id < p[b].id; } } l = {presets};
  std::sort(o.begin(), o.end(), l);
  StrTab t; std::vector<Preset> p;
  for (size_t i = 0; i < o.size(); i++) { t.add(presetNames[o[i]]); p.push_back(presets[o[i]]); }
  presetNames.swap(t); presets.swap(p); assetRev++;
}

void PresetReader::begin(bool) { if (depth() == 1) { id_ = atoi(key(0)); name_[0] = 0; pl_ = any_ = false; } }
void PresetReader::value(Type t, const char *s, long) {
  if (depth() >= 2) any_ = true;
  if (depth() == 2 && t == STR && is(1, "n")) { strncpy(name_, s, sizeof name_ - 1); name_[sizeof name_ - 1] = 0; }
  if (depth() >= 3 && is(1, "playlist") && is(2, "ps")) pl_ = true;
}
void PresetReader::end(bool) {
  // Slot 0 is WLED's scratch entry; {} is a deleted preset.
  if (depth() != 1 || id_ < 1 || id_ > 250 || !any_) return;
  if (!name_[0]) snprintf(name_, sizeof name_, "Preset %d", id_);
  Preset p = {(uint8_t)id_, pl_}; list.push_back(p); names.add(name_);
}

void PaletteReader::value(Type t, const char *s, long n) {
  if (depth() == 1 && is(0, "m")) { pages = n + 1; return; }
  if (!is(0, "p")) return;
  if (depth() == 3 && t == STR && n_ < 24) {        // "r" random, "c1".."c3" colour slots
    if (*s == 'r') rnd_ = true; else slots_ = true;
    Stop q = {(uint8_t)(s[1] ? s[1] - '1' : 0), 0, 0, 0}; s_[n_++] = q;
  } else if (depth() == 4) {
    int i = index(3); if (i >= 0 && i < 4) v_[i] = clampi(n, 0, 255);
    if (i == 3 && n_ < 24) { Stop q = {v_[0], v_[1], v_[2], v_[3]}; s_[n_++] = q; }
  }
}
void PaletteReader::end(bool) {
  if (depth() != 2 || !is(0, "p")) return;          // one palette finished
  int id = atoi(key(1));
  if (n_ && id >= 0 && id < 256) {
    const int K = Model::PAL_STOPS;
    if ((int)m->palKind.size() <= id) { m->palKind.resize(id + 1, 0); m->palStops.resize((id + 1) * K, 0); }
    m->palKind[id] = rnd_ ? 3 : slots_ ? 2 : 1;
    for (int i = 0; i < K; i++) {
      uint16_t &o = m->palStops[id * K + i];
      if (slots_) { o = s_[i * n_ / K].p; continue; }  // store slot number, resolved when drawn
      int x = i * 255 / (K - 1), j = 0;
      while (j < n_ - 1 && s_[j + 1].p <= x) j++;
      const Stop &a = s_[j], &b = s_[j + 1 < n_ ? j + 1 : j]; int span = b.p - a.p;
      int f = span > 0 && x > a.p ? (x - a.p) * 256 / span : 0;
      o = to565(mix(rgb(a.r, a.g, a.b), rgb(b.r, b.g, b.b), f > 256 ? 256 : f));
    }
  }
  n_ = 0; slots_ = rnd_ = false;
}

static Rgb from565(uint16_t v) { return rgb((v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31); }

void Model::palettePreview(int pal, Rgb out[PAL_STOPS]) const {
  int k = pal >= 0 && pal < (int)palKind.size() ? palKind[pal] : 0;
  for (int i = 0; i < PAL_STOPS; i++) {
    if (k == 0) out[i] = 0x30343C;
    else if (k == 3) out[i] = hsv(i / (float)PAL_STOPS, .55f, .85f);
    else if (k == 2) out[i] = cur().rgbOf(palStops[pal * PAL_STOPS + i] % 3);
    else out[i] = from565(palStops[pal * PAL_STOPS + i]);
  }
}

// fxdata: "Speed,Intensity,C1,C2,C3,O1..;colours;palette;flags;defaults". An empty
// label hides the control, "!" means the stock name, no data at all means no sliders.
bool Model::sliderLabel(int fx, int i, char *out, size_t cap) const {
  static const char *const DEF[] = {"Speed", "Intensity", "Custom 1", "Custom 2", "Custom 3"};
  if (i < 0 || i > 4 || !cap) return false;
  if (fx >= fxdata.size()) { snprintf(out, cap, "%s", DEF[i]); return i < 2; }   // not loaded yet
  const char *p = fxdata[fx];
  for (int k = 0; k < i; k++) { while (*p && *p != ',' && *p != ';') p++; if (*p != ',') return false; p++; }
  const char *e = p; while (*e && *e != ',' && *e != ';') e++;
  if (e == p) return false;
  if (*p == '!') snprintf(out, cap, "%s", DEF[i]); else snprintf(out, cap, "%.*s", (int)(e - p), p);
  return true;
}
char Model::fxFlag(int fx) const {
  const char *p = fxdata[fx];
  for (int k = 0; k < 3; k++) { while (*p && *p != ';') p++; if (!*p) return 0; p++; }
  bool d1 = false, d2 = false, au = false;
  for (; *p && *p != ';'; p++) { if (*p == '1' || *p == '0') d1 = true; if (*p == '2') d2 = true; if (*p == 'v' || *p == 'f') au = true; }
  return d2 && !d1 ? '2' : au ? 'a' : 0;
}

// ─── Selection ──────────────────────────────────────────────────────────────────
int Model::curIndex() const {
  for (int i = 0; i < st.nseg; i++) if (st.seg[i].sel) return i;
  for (int i = 0; i < st.nseg; i++) if (st.seg[i].id == st.mainseg) return i;
  return 0;
}
bool Model::allSelected() const { for (int i = 0; i < st.nseg; i++) if (!st.seg[i].sel) return false; return true; }

void Model::cycleSegment(uint32_t now) {
  if (st.nseg < 2) return;
  int next = allSelected() ? 0 : curIndex() + 1;
  for (int i = 0; i < st.nseg; i++) st.seg[i].sel = next >= st.nseg || i == next;
  // The held edits belong to the segments that were selected a moment ago.
  for (int f = F_FX; f <= F_COL2; f++) heldAt_[f] = 0;
  edit(F_SEL, now);
}

// ─── Local edits ────────────────────────────────────────────────────────────────
void Model::setOn(bool on, uint32_t now) { st.on = on; edit(F_ON, now); }
void Model::setBri(int v, uint32_t now) {
  st.bri = clampi(v, 1, 255);                      // 0 would mean "off"; that's the power button's job
  if (!st.on) { st.on = true; edit(F_ON, now); }
  edit(F_BRI, now);
}
void Model::setFx(int fx, uint32_t now) {
  eachSel([fx](Seg &s) { s.fx = fx; });
  // fxdef makes WLED load the effect's own defaults, so let the answer update these.
  heldAt_[F_SX] = heldAt_[F_IX] = heldAt_[F_C1] = heldAt_[F_C2] = heldAt_[F_C3] = heldAt_[F_PAL] = 0;
  dirty_ &= ~(1u << F_SX | 1u << F_IX | 1u << F_C1 | 1u << F_C2 | 1u << F_C3 | 1u << F_PAL);
  edit(F_FX, now);
}
void Model::setPal(int p, uint32_t now) { eachSel([p](Seg &s) { s.pal = p; }); edit(F_PAL, now); }
void Model::setCct(int v, uint32_t now) { v = clampi(v, 0, 255); eachSel([v](Seg &s) { s.cct = v; }); edit(F_CCT, now); }
void Model::setParam(int i, int v, uint32_t now) {
  v = clampi(v, 0, i == 4 ? 31 : 255);             // custom 3 is only 5 bits in WLED
  eachSel([i, v](Seg &s) { (i == 0 ? s.sx : i == 1 ? s.ix : i == 2 ? s.c1 : i == 3 ? s.c2 : s.c3) = v; });
  edit((Field)(F_SX + i), now);
}
void Model::setColor(int slot, const uint8_t c[4], uint32_t now) {
  eachSel([slot, c](Seg &s) { memcpy(s.col[slot], c, 4); });
  edit((Field)(F_COL0 + slot), now);
}
void Model::setNightlight(bool on, int m, uint32_t now) { st.nl = on; if (m > 0) st.nlDur = clampi(m, 1, 255); edit(F_NL, now); }
void Model::applyPreset(int id, uint32_t now) {
  // Everything is about to change; stop defending old edits.
  memset(heldAt_, 0, sizeof heldAt_); dirty_ = 0; preset_ = id; st.ps = id; lastEdit_ = now; stateRev++;
}

bool Model::hasPreset(int id) const { for (size_t i = 0; i < presets.size(); i++) if (presets[i].id == id) return true; return false; }
int Model::firstFreePreset() const {
  // Never reuse a slot that holds anything: a free slot is one presets.json doesn't list (or lists as {}).
  for (int id = 1; id <= 250; id++) if (!hasPreset(id)) return id;
  return 0;
}
void Model::savePreset(int id, const char *name) { saveId_ = id; saveName_ = name; }
std::string Model::takeSave() {
  // psave with no "o" = "snapshot the live state"; ib/sb are the WLED UI's own defaults
  // (include brightness, save segment bounds). WLED caps the name at 32 bytes.
  std::string o = "{\"psave\":" + std::to_string(saveId_) + ",\"n\":\"";
  for (size_t i = 0; i < saveName_.size() && i < 32; i++) {
    const unsigned char ch = saveName_[i];
    if (ch == '"' || ch == '\\') { o += '\\'; o += (char)ch; }
    else if (ch < 0x20) o += ' ';
    else o += (char)ch;
  }
  o += "\",\"ib\":true,\"sb\":true}"; saveId_ = 0; saveName_.clear(); return o;
}

std::string Model::takeCommand() {
  char b[96]; std::string o;
  if (preset_ > 0) { snprintf(b, sizeof b, "{\"ps\":%d}", preset_); preset_ = 0; return b; }
  if (!dirty_ || !haveState) { dirty_ = 0; return saveId_ > 0 ? takeSave() : ""; }
  const uint32_t d = dirty_; dirty_ = 0;
  o = "{";
  #define ADD(...) do { snprintf(b, sizeof b, __VA_ARGS__); if (o[o.size() - 1] != '{') o += ','; o += b; } while (0)
  if (d & 1u << F_ON) ADD("\"on\":%s", st.on ? "true" : "false");
  if (d & 1u << F_BRI) ADD("\"bri\":%d", st.bri);
  if (d & 1u << F_NL) ADD("\"nl\":{\"on\":%s,\"dur\":%d}", st.nl ? "true" : "false", st.nlDur ? st.nlDur : 60);
  const uint32_t segBits = d & ~(1u << F_ON | 1u << F_BRI | 1u << F_NL);
  if (segBits && st.nseg) {
    const Seg &s = cur(); std::string body = "{"; o.swap(body);
    if (d & 1u << F_FX) ADD("\"fx\":%d,\"fxdef\":true", s.fx);
    if (d & 1u << F_PAL) ADD("\"pal\":%d", s.pal);
    if (d & 1u << F_SX) ADD("\"sx\":%d", s.sx);
    if (d & 1u << F_IX) ADD("\"ix\":%d", s.ix);
    if (d & 1u << F_C1) ADD("\"c1\":%d", s.c1);
    if (d & 1u << F_C2) ADD("\"c2\":%d", s.c2);
    if (d & 1u << F_C3) ADD("\"c3\":%d", s.c3);
    if (d & 1u << F_CCT) ADD("\"cct\":%d", s.cct);
    if (d & (7u << F_COL0)) {                      // [] leaves a slot alone
      std::string c = "\"col\":[";
      for (int i = 0; i < 3; i++) {
        if (d & 1u << (F_COL0 + i)) { snprintf(b, sizeof b, "[%d,%d,%d,%d]", s.col[i][0], s.col[i][1], s.col[i][2], s.col[i][3]); c += b; }
        else c += "[]";
        c += i < 2 ? "," : "]";
      }
      if (o.size() > 1) o += ','; o += c;
    }
    std::string fields = o.substr(1); o.swap(body);
    bool any = false; for (int i = 0; i < st.nseg; i++) any |= st.seg[i].sel;
    std::string seg;
    if (d & 1u << F_SEL) {
      // Selection and edits together: address every segment explicitly.
      seg = "[";
      for (int i = 0; i < st.nseg; i++) {
        snprintf(b, sizeof b, "%s{\"id\":%d,\"sel\":%s", i ? "," : "", st.seg[i].id, st.seg[i].sel ? "true" : "false");
        seg += b; if (st.seg[i].sel && !fields.empty()) { seg += ','; seg += fields; }
        seg += '}';
      }
      seg += ']';
    } else if (any) seg = "{" + fields + "}";      // no id = "all selected segments"
    else { snprintf(b, sizeof b, "{\"id\":%d,", s.id); seg = b + fields + "}"; }
    if (o.size() > 1) o += ',';
    o += "\"seg\":" + seg;
  }
  #undef ADD
  return o + "}";
}

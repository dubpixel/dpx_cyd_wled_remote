// File: ui.cpp -- see ui.h. PROJECT: dpx_cyd_wled_remote
#include "ui.h"
#include "touchcal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

// ─── Look ───────────────────────────────────────────────────────────────────────
// Neutral everything. The only colour on screen is the colour of your light.
static const Rgb BG = 0x000000, PANEL = 0x181C21, PANEL_HI = 0x293039, TEXT = 0xF4F1EA, DIM = 0x8D929C, FAINT = 0x3A3F49;
static const int NAV_Y = 198, NAV_H = 42;
static const Rect R_BRI(72, 146, 240, 42), R_POWER(4, 138, 62, 58);
static const Rect R_SEG(238, 0, 82, 36), R_NIGHT(172, 0, 66, 36);
static const int WASH_Y = 38, WASH_H = 104;
static const int WCX = 94, WCY = 104, WR = 84;
static const int PAD = 12;

// Black or white, whichever reads on c.
static Rgb inkOn(Rgb c) { return (c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255) > 1180 ? BG : TEXT; }
// Sound page buttons, by SoundId: two by two, then the song across the bottom.
static Rect soundRect(int id) { return id == SND_FORELLE ? Rect(8, 172, 304, 60) : Rect(id % 2 == 0 ? 164 : 8, id > 2 ? 110 : 48, 148, 56); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static int   clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

const char *Ui::screenName(Screen s) {
  static const char *const N[] = {"splash", "wifi", "keys", "lights", "settings", "calib", "sounds", "home", "color", "effects", "palettes", "presets", "ambient"};
  return N[s];
}

Ui::Ui(App &a) : app_(a), m_(a.model), scr_(SPLASH), back_(HOME), enteredAt_(0), now_(0), stripY_(0), inPass_(false),
  touching_(false), moved_(false), swallow_(false), sx_(0), sy_(0), tx_(0), ty_(0), downAt_(0), lastTouch_(0), lastMove_(0), grab_(G_NONE),
  off_(0), vel_(0), rowH_(40), rows_(0), viewY_(0), viewH_(1), liveSeen_(0), animAt_(0), bandAt_(0), bandPaints_(0), accent_(TEXT),
  slot_(0), hue_(0), sat_(0), val_(1), page_(0), keyUse_(KEY_PASS), keyPage_(0), shift_(false), keyDown_(-1),
  scanning_(false), scanFailed_(false), eggs_(0), vol_(3), sndSeen_(0), eggAt_(0), sndAt_(0), calStep_(0), calWait_(false), stateSeen_(0), assetSeen_(0), devSeen_(0), onlineSeen_(false), wifiSeen_(-1), asleep_(false) {
  memset(col_, 0, sizeof col_); memset(shown_, 0, sizeof shown_); memset(blur1_, 0, sizeof blur1_); memset(blur2_, 0, sizeof blur2_); memset(listPos_, 0, sizeof listPos_);
}
void Ui::begin() { enteredAt_ = lastTouch_ = plat::ms(); plat::flip(app_.set.flip); const std::string v = plat::kvGet("vol"); if (v.size() == 1 && v[0] >= '0' && v[0] <= '3') vol_ = v[0] - '0'; plat::soundVolume(vol_); invalidate(); }

void Ui::go(Screen s) {
  listPos_[scr_] = off_;
  // The wizard runs with the picture unflipped (see below); put the user's setting back on every way out.
  if (scr_ == CALIB && s != CALIB) plat::flip(app_.set.flip);
  scr_ = s; enteredAt_ = now_; vel_ = 0; grab_ = G_NONE; swallow_ = touching_; off_ = 0; rows_ = 0; page_ = 0;
  // No automatic scan on Wi-Fi: on real hardware it left the screen stuck and the UI crawling (issue #1).
  // The corner button scans on demand; until then the list is just the "type the name" row.
  if (s == LIGHTS) app_.search();
  // Targets are drawn and read unflipped: the raw digitiser never mirrors, so flipped targets would save an
  // inverted calibration (issue #9).
  if (s == CALIB) { calStep_ = 0; calWait_ = true; plat::flip(false); plat::calibration(""); }
  if (s == COLOR) syncColor();
  invalidate();
  tick();                                           // sizes the list for the new screen
  if (s == EFFECTS) { for (size_t i = 0; i < m_.fxOrder.size(); i++) if (m_.fxOrder[i] == m_.cur().fx) reveal(i); }
  else if (s == PALETTES) reveal(m_.cur().pal);
  else off_ = clampf(listPos_[s], 0, maxOff());
}

// ─── Live light ─────────────────────────────────────────────────────────────────
// 160 columns eased toward the latest frame, plus two blurred copies: light spreads
// as it travels down the wall, so lower rows sample blurrier columns.
bool Ui::stepLight() {
  bool moving = false;
  const bool lit = app_.online() && m_.st.on && m_.liveW;
  for (int i = 0; i < 160; i++) {
    int t[3] = {0, 0, 0};
    if (scr_ == SPLASH) {
      float p = (now_ - enteredAt_) / 1500.f; Rgb c = hsv(i / 220.f + p * .5f, .85f, clampf(p * 3 - i / 160.f, 0, 1));
      t[0] = c >> 16 & 255; t[1] = c >> 8 & 255; t[2] = c & 255;
    } else if (lit) {
      // Matrices collapse to column averages here; matrix() shows the real pixels.
      int x = i * m_.liveW / 160, n = m_.liveH;
      for (int y = 0; y < n; y++) { uint16_t v = m_.live[y * m_.liveW + x]; t[0] += (v >> 11) * 33 >> 2; t[1] += (v >> 5 & 63) * 65 >> 4; t[2] += (v & 31) * 33 >> 2; }
      if (n > 1) for (int k = 0; k < 3; k++) t[k] /= n;
    }
    for (int k = 0; k < 3; k++) {
      int d = (t[k] << 6) - col_[i][k];
      if (d > 24 || d < -24) { col_[i][k] += d * 2 / 5; moving = true; } else if (d) { col_[i][k] = t[k] << 6; moving = true; }
    }
  }
  if (!moving) return false;
  for (int k = 0; k < 3; k++) for (int pass = 0; pass < 2; pass++) {
    const int R = pass ? 22 : 5; uint8_t (*o)[3] = pass ? blur2_ : blur1_; int sum = 0;
    for (int i = -R; i <= R; i++) sum += col_[clampi(i, 0, 159)][k];
    for (int i = 0; i < 160; i++) { o[i][k] = (sum / (2 * R + 1)) >> 6; sum += col_[clampi(i + R + 1, 0, 159)][k] - col_[clampi(i - R, 0, 159)][k]; }
  }
  return true;
}
// Should the Home band be repainted now? A repaint costs ~90 ms on the board, longer than the 33 ms
// animation tick, so a running effect would keep loop() busy painting (issue #7). While the colours are still
// easing, repaint at most every 66 ms and only if some column has moved by 3+ levels since the last paint.
// Once they have settled (moving == false) one final repaint lands the exact target, so drift under the
// threshold is never left on glass.
bool Ui::bandDue(bool moving) {
  int worst = 0;
  for (int i = 0; i < 160; i++) for (int k = 0; k < 3; k++) { const int d = abs(col_[i][k] - shown_[i][k]); if (d > worst) worst = d; }
  if (moving && (now_ - bandAt_ < 66 || worst < 3 << 6)) return false;
  if (!worst) return false;
  memcpy(shown_, col_, sizeof shown_); bandAt_ = now_; bandPaints_++;
  return true;
}
// Accent = what the light is showing right now, lifted until it reads on black. With
// an effect running it drifts along with the LEDs. True if it moved noticeably.
bool Ui::refreshAccent() {
  Rgb c = 0;
  if (app_.online()) {
    // Vividest of five wide-blurred samples: averaging a rainbow gives mud.
    float best = 0;
    if (m_.st.on) for (int i = 16; i < 160; i += 32) { Rgb q = rgb(blur2_[i][0], blur2_[i][1], blur2_[i][2]); float h, a, v; toHsv(q, h, a, v); if (v > .04f && v * (a + .2f) > best * 1.15f) { best = v * (a + .2f); c = q; } }
    const Seg &g = m_.cur();
    if (m_.cur().fx == 0 || !c) c = g.rgbOf(0);     // Solid: exact, not sampled
    if (!c) c = g.col[0][3] ? 0xFFE2B8 : g.rgbOf(1);
  }
  float h, s, v; toHsv(c, h, s, v);
  c = v < .05f ? TEXT : hsv(h, fminf(s, .82f), fmaxf(v, .92f));
  int d = 0; for (int k = 0; k < 24; k += 8) d += abs((int)(c >> k & 255) - (int)(accent_ >> k & 255));
  if (d < 40 && (d == 0 || m_.cur().fx)) return false;
  accent_ = m_.cur().fx && d < 500 ? mix(accent_, c, 128) : c;
  return true;
}
void Ui::wash(Gfx &g, int y, int h, int gain) {
  Rect r = g.clipped(0, y, UI_W, h);
  for (int j = r.y; j < r.y + r.h; j++) {
    const float t = (j - y + 1) / (float)h;
    const int k = (int)(gain * expf(-2.0f * t) * (1 - t * t)), w = clampi((int)(t * 3.2f * 256), 0, 511);
    const uint8_t (*b)[3] = blur1_;
    for (int i = r.x; i < r.x + r.w; i++) {
      int c = i >> 1, v[3];
      for (int n = 0; n < 3; n++) {
        int a = w < 256 ? ((col_[c][n] >> 6) * (256 - w) + b[c][n] * w) >> 8 : (b[c][n] * (512 - w) + blur2_[c][n] * (w - 256)) >> 8;
        v[n] = a * k >> 8;
      }
      g.pxDither(i, j, v[0], v[1], v[2]);
    }
  }
}
void Ui::filament(Gfx &g, int y, int h) {
  Rect r = g.clipped(0, y, UI_W, h); if (r.empty()) return;
  for (int i = r.x; i < r.x + r.w; i++) { Rgb c = mix(liveAt(i >> 1), 0xFFFFFF, 26); if (!liveAt(i >> 1)) c = PANEL; g.rect(i, y, 1, h, c); }
}
void Ui::matrix(Gfx &g, const Rect &r) {
  const int w = m_.liveW, h = m_.liveH, c = clampi(fminf(r.w / (float)w, r.h / (float)h), 1, 24);
  const int nx = clampi(w, 1, r.w / c), ny = clampi(h, 1, r.h / c), x0 = r.x + (r.w - nx * c) / 2, y0 = r.y + (r.h - ny * c) / 2;
  const bool lit = app_.online() && m_.st.on;
  for (int j = 0; j < ny; j++) { if (!g.visible(Rect(x0, y0 + j * c, nx * c, c))) continue;
    for (int i = 0; i < nx; i++) { uint16_t v = lit ? m_.live[(j * h / ny) * w + i * w / nx] : 0;
      Rgb q = v ? rgb((v >> 11) * 33 >> 2, (v >> 5 & 63) * 65 >> 4, (v & 31) * 33 >> 2) : 0x0C0D10;
      if (c >= 6) g.round(x0 + i * c, y0 + j * c, c - 1, c - 1, c / 4, q); else g.rect(x0 + i * c, y0 + j * c, c > 2 ? c - 1 : c, c > 2 ? c - 1 : c, q); } }
}

// ─── Per-loop logic ─────────────────────────────────────────────────────────────
void Ui::setList(int rows, int rowH, int y, int h) { rows_ = rows; rowH_ = rowH; viewY_ = y; viewH_ = h; if (grab_ != G_LIST && !vel_) off_ = clampf(off_, 0, maxOff()); }
void Ui::reveal(int row) { off_ = clampf(row * rowH_ - (viewH_ - rowH_) / 2.f, 0, maxOff()); }
void Ui::railTo(int y) { off_ = clampf((y - viewY_ - 14) / (float)(viewH_ - 28), 0, 1) * maxOff(); vel_ = 0; dirty_ = dirty_.unite(Rect(0, viewY_, UI_W, viewH_)); }

void Ui::lightOutput() {
  int v = 255;
  if (app_.set.autoDim) { int a = plat::ambient(); if (a >= 0) v = 40 + a * 215 / 255; }
  if (scr_ == AMBIENT) v = v * 45 / 100;
  plat::backlight(v);
  int s[3] = {0, 0, 0};
  if (app_.set.rearLed && app_.online() && m_.st.on) for (int k = 0; k < 3; k++) { for (int i = 0; i < 160; i += 8) s[k] += blur2_[i][k]; s[k] /= 20; }
  plat::rearLed(rgb(s[0], s[1], s[2]));
}

void Ui::tick() {
  now_ = plat::ms();
  // What size is this screen's list right now?
  const int fxn = (int)m_.fxOrder.size();
  switch (scr_) {
    case WIFI:     setList((int)aps_.size() + (scanning_ ? 0 : 1), 42, 44, 196); break;
    case LIGHTS:   setList((int)app_.devices.size(), 48, 44, 152); break;
    case SETTINGS: setList(9, 42, 44, 196); break;
    case EFFECTS:  setList(fxn, 38, 8, 188); break;
    case PALETTES: setList(m_.palettes.size(), 46, 8, 188); break;
    case PRESETS:  setList(((int)m_.presets.size() + 2) / 2, 56, 8, 188)   /* +1 tile: Save current */; break;
    default: break;
  }

  if (vel_ != 0 && grab_ != G_LIST) {               // flick
    static uint32_t last = 0; float dt = clampf(now_ - last, 1, 40); last = now_;
    off_ += vel_ * dt; vel_ *= powf(.9965f, dt);
    if (off_ < 0 || off_ > maxOff()) { off_ = clampf(off_, 0, maxOff()); vel_ = 0; }
    if (fabsf(vel_) < .02f) vel_ = 0;
    dirty_ = dirty_.unite(Rect(0, viewY_, UI_W, viewH_));
  }

  if (now_ - animAt_ >= 33) {
    animAt_ = now_;
    const bool moving = stepLight();
    if (scr_ == HOME) { if (bandDue(moving)) dirty_ = dirty_.unite(Rect(0, WASH_Y, UI_W, R_BRI.y + R_BRI.h - WASH_Y)); }
    else if (moving) {
      if (scr_ == SPLASH || scr_ == AMBIENT) invalidate();
      else if (tabs()) dirty_ = dirty_.unite(Rect(0, 0, UI_W, 5));
    }
    lightOutput();
    static uint32_t at = 0;
    if (tabs() && now_ - at > 300) { at = now_; if (refreshAccent()) invalidate(); }
  }

  // Anything new to show?
  if (stateSeen_ != m_.stateRev) { stateSeen_ = m_.stateRev; refreshAccent(); if (scr_ == COLOR && grab_ == G_NONE) syncColor(); if (tabs()) invalidate(); }
  if (assetSeen_ != m_.assetRev) { assetSeen_ = m_.assetRev; if (tabs()) invalidate(); }
  if (devSeen_ != app_.deviceRev) { devSeen_ = app_.deviceRev; if (scr_ == LIGHTS || scr_ == HOME) invalidate(); }
  if (onlineSeen_ != app_.online()) { onlineSeen_ = app_.online(); refreshAccent(); if (tabs()) invalidate(); }
  if (toastSeen_ != app_.toast) { toastSeen_ = app_.toast; invalidate(); }
  if (!app_.toast.empty() && (int32_t)(now_ - app_.toastUntil) > 0) app_.toast.clear();
  if (wifiSeen_ != (int)plat::wifiState()) { wifiSeen_ = plat::wifiState(); invalidate();
    // Joined while setting up (by touch or over serial): move on.
    if (wifiSeen_ == plat::WIFI_UP && (scr_ == WIFI || scr_ == KEYS)) { const bool fresh = app_.current.empty(); go(fresh ? LIGHTS : HOME); if (fresh) back_ = SPLASH; }
  }
  if (scr_ == LIGHTS) app_.pollDevices();
  if (sndSeen_ != (int)plat::soundPlaying()) { sndSeen_ = plat::soundPlaying(); sndAt_ = now_; if (scr_ == SOUNDS) invalidate(); }
  if (scr_ == SOUNDS && sndSeen_) {                 // creep the progress line along
    static uint32_t at = 0; if (now_ - at > 100) { at = now_; dirty_ = dirty_.unite(soundRect(sndSeen_)); }
  }

  if (scr_ == WIFI && scanning_ && plat::wifiScanDone(aps_)) {
    scanning_ = false; scanFailed_ = plat::wifiScanFailed();
    // Size the list again: it was sized at the top of this tick while scanning_ was still true, and
    // setList() never repaints, so without this the glass kept the header only until the next touch (issue #1).
    setList((int)aps_.size() + 1, 42, 44, 196); invalidate();
  }
  if (scr_ == SPLASH && now_ - enteredAt_ > 1900) {
    const bool fresh = app_.current.empty();
    // No network saved: go straight to typing its name. Choosing from a list needs a scan, and the
    // scan misbehaved on real hardware (issue #1); Cancel still reaches the Wi-Fi screen.
    if (app_.ssid().empty() && plat::wifiState() != plat::WIFI_UP) openKeys(KEY_SSID, ""); else go(fresh ? LIGHTS : HOME);
    if (fresh) back_ = SPLASH;
  }
  // A fresh unit that found exactly one light has already connected to it.
  if (scr_ == LIGHTS && back_ == SPLASH && app_.online()) { back_ = HOME; go(HOME); }

  if (scr_ == CALIB) {                              // hold each target; average on release
    int x, y; static long ax = 0, ay = 0; static int n = 0; const bool t = plat::rawTouch(x, y);
    if (calWait_) { if (!t) { calWait_ = false; n = 0; ax = ay = 0; } }
    else if (t) { ax += x; ay += y; n++; }
    else if (n >= 5) {
      calRaw_[calStep_][0] = ax / n; calRaw_[calStep_][1] = ay / n; n = 0; ax = ay = 0; invalidate();
      if (++calStep_ == 4) {
        // Targets sit 24 px in from each corner: TL, TR, BL, BR. Extrapolate to the edges.
        int v[4];
        plat::log("[TOUCH] wizard raw TL %d,%d TR %d,%d BL %d,%d BR %d,%d", calRaw_[0][0], calRaw_[0][1], calRaw_[1][0], calRaw_[1][1], calRaw_[2][0], calRaw_[2][1], calRaw_[3][0], calRaw_[3][1]);
        if (!touchcal::fromRaw(calRaw_, UI_W, UI_H, 24, v)) { plat::log("[TOUCH] wizard rejected"); app_.say("That didn't line up. Try again."); plat::calibration(plat::kvGet("cal")); go(SETTINGS); }
        else { char b[48]; snprintf(b, sizeof b, "%d,%d,%d,%d", v[0], v[1], v[2], v[3]);
               plat::log("[TOUCH] wizard saved %s", b);
               plat::kvSet("cal", b); plat::calibration(b); app_.say("Touch calibrated"); go(SETTINGS); }
      }
    } else n = 0;
    // Opened by accident, or the digitiser is dead: back out with the old calibration.
    if (t) lastTouch_ = now_;
    if (scr_ == CALIB && now_ - lastTouch_ > 15000) { plat::calibration(plat::kvGet("cal")); go(SETTINGS); }
  }

  if (tabs() && !touching_ && app_.set.sleepS && now_ - lastTouch_ > app_.set.sleepS * 1000u && app_.online()) { back_ = scr_; go(AMBIENT); }
}

bool Ui::nextStrip(Rect &r) {
  if (!inPass_) {
    strip_ = dirty_.clip(Rect(0, 0, UI_W, UI_H)); dirty_ = Rect();
    if (strip_.empty()) return false;
    inPass_ = true; stripY_ = strip_.y;
  }
  const int h = STRIP_PX / strip_.w;
  if (stripY_ >= strip_.y + strip_.h) { inPass_ = false; return false; }
  r = Rect(strip_.x, stripY_, strip_.w, clampi(strip_.y + strip_.h - stripY_, 0, h));
  stripY_ += r.h;
  return true;
}

// ─── Touch ──────────────────────────────────────────────────────────────────────
void Ui::touch(bool down, int x, int y) {
  now_ = plat::ms();
  if (scr_ == CALIB) return;                        // the wizard reads the raw digitiser
  if (down) {
    lastTouch_ = now_;
    if (!touching_) { touching_ = true; moved_ = false; swallow_ = false; sx_ = tx_ = x; sy_ = ty_ = y; downAt_ = lastMove_ = now_; press(x, y); }
    else if (!swallow_ && (x != tx_ || y != ty_)) {
      if (!moved_ && (abs(x - sx_) > 8 || abs(y - sy_) > 8)) moved_ = true;
      drag(x, y); tx_ = x; ty_ = y; lastMove_ = now_;
    }
  } else if (touching_) {
    if (!swallow_) release(tx_, ty_);
    touching_ = false; grab_ = G_NONE;
  }
}

static int paramGrabX(int x) { return x >= 253 ? 1 : 0; }

void Ui::press(int x, int y) {
  if (scr_ == AMBIENT) { go(back_); return; }       // first touch only wakes
  if (scr_ == SPLASH) return;
  grab_ = G_NONE;
  const bool stopped = fabsf(vel_) > .12f; vel_ = 0;   // creeping to a halt looks stopped: that tap is a tap
  const bool on = app_.online();
  if (scr_ == HOME && on) {
    if (Rect(R_BRI.x - 6, R_BRI.y - 4, R_BRI.w + 14, R_BRI.h + 8).has(x, y)) { grab_ = G_BRI; drag(x, y); }
    else if (y >= WASH_Y && y < R_BRI.y - 4) grab_ = G_WASH;
  } else if (scr_ == COLOR && on) {
    float dx = x - WCX, dy = y - WCY;
    if (dx * dx + dy * dy <= (WR + 8) * (WR + 8) && m_.light() & 1) { grab_ = G_WHEEL; drag(x, y); }
    else if (x >= 190 && y >= 58 && y < 102) { grab_ = G_VAL; drag(x, y); }
    else if (x >= 190 && y >= 102 && y < 146 && m_.light() & 2) { grab_ = G_WHITE; drag(x, y); }
    else if (x >= 190 && y >= 146 && y < 192 && m_.light() & 4) { grab_ = G_CCT; drag(x, y); }
  } else if (scr_ == EFFECTS && x >= 188 && on && y < NAV_Y) {
    const int i = paramGrabX(x), n = paramCount();
    if (y >= 28 && y < (n > 2 ? 162 : 192) && page_ * 2 + i < n) { grab_ = i ? G_PARAM1 : G_PARAM0; drag(x, y); }
  } else if (scr_ == KEYS) { grab_ = G_KEY; keyDown_ = keyAt(x, y); invalidate(); }
  if (grab_ == G_NONE && rows_ && y >= viewY_ && y < viewY_ + viewH_) {
    if ((scr_ == EFFECTS && x >= 158 && x < 188) || (scr_ == PALETTES && x >= 290)) { grab_ = G_RAIL; railTo(y); }
    else if (scr_ != EFFECTS || x < 158) { grab_ = G_LIST; if (stopped) moved_ = true; }   // a touch that halts a flick isn't a tap
  }
}

void Ui::drag(int x, int y) {
  const int hv = clampi((x - 200) * 255 / 104, 0, 255);
  switch (grab_) {
    case G_BRI: m_.setBri(1 + clampi(x - R_BRI.x - 8, 0, R_BRI.w - 16) * 254 / (R_BRI.w - 16), now_); break;
    case G_WHEEL: pickWheel(x, y); break;
    case G_VAL: val_ = hv / 255.f; pushColor(); break;
    case G_WHITE: { uint8_t c[4]; memcpy(c, m_.cur().col[slot_], 4); c[3] = hv; m_.setColor(slot_, c, now_); break; }
    case G_CCT: m_.setCct(hv, now_); break;
    case G_PARAM0: case G_PARAM1: {
      const int n = paramCount(), i = page_ * 2 + (grab_ == G_PARAM1), top = 34, bot = n > 2 ? 156 : 186, p = paramAt(i), mx = p == 4 ? 31 : 255;
      m_.setParam(p, (bot - clampi(y, top, bot)) * mx / (bot - top), now_); break; }
    case G_RAIL: railTo(y); break;
    case G_LIST:
      if (moved_) {
        float dt = clampf(now_ - lastMove_, 4, 80), v = (ty_ - y) / dt;
        vel_ = vel_ * .55f + v * .45f; off_ = clampf(off_ + ty_ - y, 0, maxOff());
        dirty_ = dirty_.unite(Rect(0, viewY_, UI_W, viewH_));
      }
      break;
    case G_KEY: { int k = keyAt(x, y); if (k != keyDown_) { keyDown_ = k; invalidate(); } break; }
    default: break;
  }
}

void Ui::release(int x, int y) {
  const Grab g = grab_; grab_ = G_NONE;
  if (g == G_KEY) { int k = keyDown_; keyDown_ = -1; invalidate(); if (k >= 0) { plat::click(false); keyPress(keyCode(k)); } return; }
  if (g == G_LIST) {
    if (now_ - lastMove_ > 90) vel_ = 0;            // finger stopped before lifting
    if (moved_) return;
  }
  if (g == G_WASH && moved_ && abs(x - sx_) > 50 && abs(x - sx_) > 2 * abs(y - sy_)) { nextPreset(x < sx_ ? 1 : -1); return; }
  if (g == G_NONE || g == G_LIST || g == G_WASH) { if (!moved_) { vel_ = 0; plat::click(false); tap(x, y); } }
  else { plat::click(false); if (scr_ == COLOR) syncColor(); }
}

void Ui::nextPreset(int dir) {
  const int n = (int)m_.presets.size(); if (!n) return;
  int i = -1; for (int k = 0; k < n; k++) if (m_.presets[k].id == m_.st.ps) i = k;
  i = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
  m_.applyPreset(m_.presets[i].id, now_); app_.say(m_.presetNames[i]);
}

static const Rgb SWATCH[8] = {0xFF1800, 0xFF7A00, 0xFFC400, 0x18E03A, 0x00D0FF, 0x1030FF, 0xB000FF, 0xFFD8A8};

void Ui::tap(int x, int y) {
  if (tabs() && y >= NAV_Y) { Screen s = (Screen)(HOME + clampi(x / 64, 0, 4)); if (s != scr_) go(s); return; }
  const bool on = app_.online();
  const int row = rows_ ? rowAt(y) : -1;
  switch (scr_) {
    case HOME:
      if (!on) { back_ = HOME; go(y > 90 && plat::wifiState() != plat::WIFI_UP ? WIFI : LIGHTS); }
      else if (R_POWER.has(x, y)) m_.setOn(!m_.st.on, now_);
      else if (R_SEG.has(x, y) && m_.st.nseg > 1) m_.cycleSegment(now_);
      else if (y < R_NIGHT.h && (m_.st.nseg > 1 ? R_NIGHT.has(x, y) : x >= 264)) { m_.setNightlight(!m_.st.nl, 0, now_); char b[48]; snprintf(b, sizeof b, "Fading out over %d min", m_.st.nlDur ? m_.st.nlDur : 60); app_.say(m_.st.nl ? b : "Sleep timer off"); }
      else if (y < WASH_Y) { back_ = HOME; go(LIGHTS); }
      else if (y >= 84 && y < 114 && x < 210) go(EFFECTS);
      else if (y >= 114 && y < 142 && x < 210) go(PALETTES);
      break;
    case COLOR:
      if (on && x >= 190 && y < 56) { slot_ = clampi((x - 194) / 40, 0, 2); syncColor(); invalidate(); }
      else if (on && x >= 190 && y >= 116 && y < 192 && !(m_.light() & 6)) {
        Rgb c = SWATCH[clampi((x - 196) / 30, 0, 3) + (y >= 154 ? 4 : 0)]; toHsv(c, hue_, sat_, val_); pushColor(); invalidate();
      }
      break;
    case EFFECTS:
      if (x >= 188 && y >= 164 && paramCount() > 2) { page_ = (page_ + 1) % ((paramCount() + 1) / 2); invalidate(); }
      else if (on && row >= 0 && x < 158) { m_.setFx(m_.fxOrder[row], now_); page_ = 0; }
      break;
    case PALETTES: if (on && row >= 0) m_.setPal(row, now_); break;
    case PRESETS: {                                  // tile 0 is "Save current", presets follow
      int i = row * 2 + (x >= 160) - 1;
      if (on && row >= 0 && i == -1) newPresetName();
      else if (on && row >= 0 && i < (int)m_.presets.size()) m_.applyPreset(m_.presets[i].id, now_);
      break;
    }
    case LIGHTS:
      if (y < 44) { if (x < 60 && !app_.current.empty()) go(HOME); else if (x > 250) go(SETTINGS); else { app_.search(); } }
      else if (y >= 200) { if (x < 107) app_.powerAll(false); else if (x < 213) app_.powerAll(true); else openKeys(KEY_HOST, ""); }
      else if (row >= 0) { std::string h = app_.devices[row].host; if (x > 246) app_.power(h, !app_.devices[row].on); else { if (h != app_.current) app_.select(h); go(HOME); } }
      break;
    case SETTINGS: if (y < 44) { if (x < 160) go(LIGHTS); } else if (row >= 0) tapSettings(row); break;
    case SOUNDS: tapSounds(x, y); break;
    case WIFI:
      if (y < 44) { if (x < 60 && !app_.ssid().empty()) go(SETTINGS); else if (x > 220 && !scanning_ && plat::wifiState() != plat::WIFI_UP) { scanning_ = true; scanFailed_ = false; aps_.clear(); plat::wifiScanStart(); invalidate(); tick(); } }
      else if (row >= 0 && row < (int)aps_.size()) { ssid_ = aps_[row].ssid; if (aps_[row].locked) openKeys(KEY_PASS, ""); else { app_.joinWifi(ssid_, ""); invalidate(); } }
      else if (row >= 0) openKeys(KEY_SSID, "");
      break;
    default: break;
  }
}

void Ui::wake() { lastTouch_ = now_; }

std::string Ui::settingValue(int r) const {
  char b[40];
  switch (r) {
    case 0: return app_.ssid().empty() ? "Not set" : app_.ssid();
    case 1: if (!app_.set.sleepS) return "Never"; snprintf(b, sizeof b, app_.set.sleepS < 60 ? "%d sec" : "%d min", app_.set.sleepS < 60 ? app_.set.sleepS : app_.set.sleepS / 60); return b;
    case 8: return "v" FW_VERSION_STR;
    default: return "";
  }
}
void Ui::tapSettings(int r) {
  Settings &s = app_.set;
  switch (r) {
    case 0: go(WIFI); return;
    case 1: s.sleepS = s.sleepS == 15 ? 45 : s.sleepS == 45 ? 120 : s.sleepS == 120 ? 600 : s.sleepS == 600 ? 0 : 15; break;
    case 2: s.rearLed = !s.rearLed; break;
    case 3: s.click = !s.click; if (s.click) plat::click(true); break;
    case 4: s.autoDim = !s.autoDim; break;
    case 5: s.flip = !s.flip; plat::flip(s.flip); break;
    case 6: go(CALIB); return;
    case 7: plat::screenTest(); break;
    default:
      if (now_ - eggAt_ > 900) eggs_ = 0;
      eggAt_ = now_; if (++eggs_ >= 3) { eggs_ = 0; app_.toast.clear(); go(SOUNDS); return; }
      app_.say(plat::localIp().empty() ? "No network" : "IP " + plat::localIp()); return;
  }
  app_.saveSettings(); invalidate();
}

// ─── Colour editor ──────────────────────────────────────────────────────────────
void Ui::syncColor() {
  float h, s, v; toHsv(m_.cur().rgbOf(slot_), h, s, v);
  // Black and grey have no hue; keep the marker where the user left it.
  if (v > 0) { if (s > 0) hue_ = h; sat_ = s; }
  val_ = v;
}
void Ui::pushColor() {
  Rgb c = hsv(hue_, sat_, val_); uint8_t o[4] = {(uint8_t)(c >> 16), (uint8_t)(c >> 8), (uint8_t)c, m_.cur().col[slot_][3]};
  m_.setColor(slot_, o, now_);
}
void Ui::pickWheel(int x, int y) {
  float dx = x - WCX, dy = y - WCY; hue_ = atan2f(dy, dx) / 6.2831853f; if (hue_ < 0) hue_ += 1;
  sat_ = clampf(sqrtf(dx * dx + dy * dy) / WR, 0, 1); if (sat_ < .06f) sat_ = 0;
  if (val_ < .04f) val_ = 1;                        // choosing a colour on black should show it
  pushColor();
}
int Ui::paramCount() const { int n = 0; char b[4]; for (int i = 0; i < 5; i++) n += m_.sliderLabel(m_.cur().fx, i, b, sizeof b); return n; }
int Ui::paramAt(int k) const { char b[4]; for (int i = 0; i < 5; i++) if (m_.sliderLabel(m_.cur().fx, i, b, sizeof b) && !k--) return i; return 0; }

// ─── Keyboard ───────────────────────────────────────────────────────────────────
// Codes above 255 are actions. Rows are strings so the layout is readable here.
enum { K_SHIFT = 256, K_BACK, K_PAGE, K_OK, K_CANCEL };
static const char *const ROWS[3][3] = {{"qwertyuiop", "asdfghjkl", "zxcvbnm"}, {"1234567890", "-/:;()$&@", ".,?!'\"#"}, {"[]{}#%^*+=", "_\\|~<>`$&", ".,?!'\"@"}};
// Name the preset after the effect that is playing: it is what the user will want to recognise it by,
// and one tap on Save is then enough. Cut to WLED's 32-byte limit without splitting a UTF-8 character.
void Ui::newPresetName() {
  if (!app_.online()) { app_.say("Light not reachable"); return; }
  std::string n = m_.effects.size() ? m_.effects[m_.cur().fx] : "";
  if (n.size() > 32) { n.resize(32); while (!n.empty() && ((unsigned char)n[n.size() - 1] & 0xC0) == 0x80) n.erase(n.size() - 1); }
  openKeys(KEY_PRESET, n);
}
void Ui::openKeys(KeyUse u, const std::string &t) { keyUse_ = u; text_ = t; shift_ = false; keyPage_ = u == KEY_HOST ? 1 : 0; keyDown_ = -1; go(KEYS); }
int Ui::keyCount() const { return 10 + 9 + 9 + 4; }
// Geometry: a slim entry field on top, then 4 rows (3 letter rows + the action row) that fill the
// rest of the 240 px screen exactly. Rows are as tall as the space allows because a fingertip
// needs ~9 mm and this panel is ~5.5 px/mm; width is capped by 10 keys across 320 px.
static const int KB_FIELD_H = 32;                              // entry field strip at the top
static const int KB_ROW_H = (UI_H - KB_FIELD_H) / 4;           // 52
Rect Ui::keyRect(int k) const {
  const int y0 = KB_FIELD_H, h = KB_ROW_H;
  if (k < 10) return Rect(k * 32, y0, 32, h);
  if (k < 19) return Rect(16 + (k - 10) * 32, y0 + h, 32, h);
  if (k == 19) return Rect(0, y0 + 2 * h, 48, h);
  if (k < 27) return Rect(48 + (k - 20) * 32, y0 + 2 * h, 32, h);
  if (k == 27) return Rect(272, y0 + 2 * h, 48, h);
  const int y = y0 + 3 * h, b = UI_H - y;     // action row takes whatever is left (no gap)
  return k == 28 ? Rect(0, y, 64, b) : k == 29 ? Rect(64, y, 60, b) : k == 30 ? Rect(124, y, 112, b) : Rect(236, y, 84, b);
}
int Ui::keyCode(int k) const {
  int c;
  if (k < 10) c = ROWS[keyPage_][0][k]; else if (k < 19) c = ROWS[keyPage_][1][k - 10];
  else if (k == 19) return K_SHIFT; else if (k < 27) c = ROWS[keyPage_][2][k - 20];
  // Naming a preset swaps Cancel and 123: Cancel directly under Shift was hit by mistake (issue #2),
  // and here it would throw away the typed name.
  else if (keyUse_ == KEY_PRESET && (k == 28 || k == 29)) return k == 28 ? K_PAGE : K_CANCEL;
  else return k == 27 ? K_BACK : k == 28 ? K_CANCEL : k == 29 ? K_PAGE : k == 30 ? (int)' ' : (int)K_OK;
  return shift_ && !keyPage_ && c >= 'a' && c <= 'z' ? c - 32 : c;
}
int Ui::keyAt(int x, int y) const { for (int k = 0; k < keyCount(); k++) if (keyRect(k).has(x, y)) return k; return -1; }
void Ui::keyPress(int c) {
  if (c < 256) { if (text_.size() < (keyUse_ == KEY_PRESET ? 32u : 63u)) text_ += (char)c; shift_ = false; }
  else if (c == K_BACK) { if (!text_.empty()) text_.erase(text_.size() - 1); }
  else if (c == K_SHIFT) { if (keyPage_) keyPage_ = 3 - keyPage_; else shift_ = !shift_; }
  else if (c == K_PAGE) keyPage_ = keyPage_ ? 0 : 1;
  else if (c == K_CANCEL) { go(keyUse_ == KEY_HOST ? LIGHTS : keyUse_ == KEY_PRESET ? PRESETS : WIFI); return; }
  else if (c == K_OK && !text_.empty()) {
    if (keyUse_ == KEY_PRESET) { std::string n = text_; go(PRESETS); app_.savePreset(n); }
    else if (keyUse_ == KEY_HOST) { go(LIGHTS); app_.addManual(text_); }
    else if (keyUse_ == KEY_SSID) { ssid_ = text_; openKeys(KEY_PASS, ""); }
    else { std::string p = text_; go(WIFI); app_.joinWifi(ssid_, p); }
    return;
  }
  invalidate();
}

// ─── Drawing: shared pieces ─────────────────────────────────────────────────────
void Ui::draw(Gfx &g) {
  g.clear(BG);
  switch (scr_) {
    case SPLASH: drawSplash(g); break;   case WIFI: drawWifi(g); break;         case KEYS: drawKeys(g); break;
    case LIGHTS: drawLights(g); break;   case SETTINGS: drawSettings(g); break; case CALIB: drawCalib(g); break;
    case SOUNDS: drawSounds(g); break;
    case HOME: drawHome(g); break;       case COLOR: drawColor(g); break;       case EFFECTS: drawEffects(g); break;
    case PALETTES: drawPalettes(g); break; case PRESETS: drawPresets(g); break; case AMBIENT: drawAmbient(g); break;
  }
  if (tabs()) { if (scr_ != HOME) filament(g, 0, 4); drawNav(g); }
  drawToast(g);
}
void Ui::drawToast(Gfx &g) {
  if (app_.toast.empty()) return;
  int w = textWidth(FONT_S, app_.toast.c_str()) + 28; if (w > 304) w = 304;
  const int x = (UI_W - w) / 2;
  g.round(x - 2, 154, w + 4, 36, 18, BG); g.round(x, 156, w, 32, 16, TEXT);
  g.text(FONT_S, UI_W / 2, 164, app_.toast.c_str(), BG, CENTER, w - 24);
}
static void iconFor(Gfx &g, int tab, int cx, int cy, Rgb c) {
  switch (tab) {
    case 0: g.line(cx - 9, cy - 5, cx + 9, cy - 5, 3, c); for (int i = -1; i < 2; i++) g.line(cx + i * 5, cy + 1, cx + i * 9, cy + 7, 2, c); break;  // lamp
    case 1: g.ring(cx, cy, 9, 2.4f, c); g.circle(cx + 3.5f, cy - 2.5f, 2.6f, c); break;                                                             // wheel
    case 2: { static const int8_t H[5] = {4, 8, 5, 9, 3}; for (int i = 0; i < 5; i++) g.line(cx - 9 + i * 4.5f, cy - H[i] + 1, cx - 9 + i * 4.5f, cy + H[i] - 1, 2.4f, c); break; }
    case 3: for (int i = 0; i < 4; i++) g.round(cx - 11 + i * 6, cy - 8, 5, 16, 1, c, 255 - i * 58); break;                                          // swatches
    default: for (int i = 0; i < 4; i++) g.round(cx - 9 + (i & 1) * 10, cy - 9 + (i >> 1) * 10, 8, 8, 2, c); break;                                 // tiles
  }
}
void Ui::drawNav(Gfx &g) {
  if (!g.visible(Rect(0, NAV_Y, UI_W, NAV_H))) return;
  static const char *const L[] = {"Light", "Color", "Effects", "Palettes", "Presets"};
  g.rect(0, NAV_Y, UI_W, NAV_H, 0x0C0D10);
  for (int i = 0; i < 5; i++) {
    const bool a = scr_ == HOME + i; const int cx = i * 64 + 32;
    if (a) g.rect(i * 64 + 14, NAV_Y, 36, 2, accent_);
    iconFor(g, i, cx, NAV_Y + 14, a ? accent_ : 0x6E737E);
    g.text(FONT_S, cx, NAV_Y + 25, L[i], a ? TEXT : 0x7C818C, CENTER);
  }
}
void Ui::header(Gfx &g, const char *t, bool back) {
  if (back) { g.line(22, 14, 14, 22, 2.6f, TEXT); g.line(14, 22, 22, 30, 2.6f, TEXT); }
  g.text(FONT_M, back ? 38 : PAD, 11, t, TEXT, LEFT, 200);
}
void Ui::toggle(Gfx &g, int x, int y, bool on) {
  g.round(x, y, 48, 26, 13, on ? accent_ : PANEL_HI); g.circle(x + (on ? 35 : 13), y + 13, 9.5f, on ? BG : DIM);
}
void Ui::button(Gfx &g, const Rect &r, const char *l, bool lit) {
  g.round(r.x, r.y, r.w, r.h, 9, lit ? accent_ : PANEL_HI); g.text(FONT_S, r.x + r.w / 2, r.y + r.h / 2 - 8, l, lit ? inkOn(accent_) : TEXT, CENTER, r.w - 8);
}
void Ui::hslider(Gfx &g, const Rect &r, const Rgb *st, int n, float v) {
  g.gradient(r.x, r.y, r.w, r.h, r.h / 2, st, n);
  const float x = r.x + 8 + v * (r.w - 16); g.round(x - 5, r.y - 3, 10, r.h + 6, 5, BG); g.round(x - 3, r.y - 2, 6, r.h + 4, 3, TEXT);
}
void Ui::vslider(Gfx &g, const Rect &r, const char *label, int v, int mx) {
  g.text(FONT_S, r.x + r.w / 2, 9, label, DIM, CENTER, r.w + 2);
  g.round(r.x, r.y, r.w, r.h, 10, PANEL);
  const int top = r.y + r.h - 8 - v * (r.h - 14) / mx;
  Rect k = Rect(0, top, UI_W, r.y + r.h - top);
  g.setClip(k); g.round(r.x, r.y, r.w, r.h, 10, accent_, 205); g.noClip();
  g.rect(r.x, top, r.w, 3, TEXT);
  char b[8]; snprintf(b, sizeof b, "%d", mx == 31 ? v : (v * 100 + 127) / 255);
  const bool low = v * 4 < mx; g.text(FONT_M, r.x + r.w / 2, low ? top - 24 : r.y + r.h - 28, b, low ? TEXT : inkOn(accent_), CENTER);
}
void Ui::rail(Gfx &g, int x, const char *bub) {
  if (maxOff() <= 0) return;
  g.round(x + 5, viewY_ + 6, 4, viewH_ - 12, 2, PANEL_HI);
  const int y = viewY_ + 14 + (int)(off_ / maxOff() * (viewH_ - 28));
  g.round(x + 2, y - 14, 10, 28, 5, grab_ == G_RAIL ? accent_ : DIM);
  if (grab_ == G_RAIL && bub && *bub) { char c[2] = {(char)(*bub >= 'a' && *bub <= 'z' ? *bub - 32 : *bub), 0};
    const int by = clampi(y - 26, viewY_, viewY_ + viewH_ - 52); g.round(x - 62, by, 52, 52, 26, accent_); g.text(FONT_L, x - 36, by + 8, c, inkOn(accent_), CENTER); }
}
void Ui::empty(Gfx &g, const char *a, const char *b) { g.text(FONT_M, UI_W / 2, 78, a, TEXT, CENTER, 300); g.text(FONT_S, UI_W / 2, 106, b, DIM, CENTER, 300); }

// ─── Drawing: screens ───────────────────────────────────────────────────────────
void Ui::drawSplash(Gfx &g) {
  filament(g, 84, 5); wash(g, 89, 151, 235);
  g.text(FONT_L, 160, 34, "dubpixel", TEXT, CENTER); g.text(FONT_S, 160, 214, "WLED remote", DIM, CENTER);
}

void Ui::drawHome(Gfx &g) {
  const bool on = app_.online();
  // name, with a chevron: it opens the list of lights
  const char *nm = app_.current.empty() ? "No light yet" : app_.currentName();
  const int maxN = on ? (m_.st.nseg > 1 ? 136 : 200) : 280, e = g.text(FONT_M, PAD, 9, nm, TEXT, LEFT, maxN);
  g.line(e + 9, 17, e + 13, 21, 2, DIM); g.line(e + 13, 21, e + 17, 17, 2, DIM);
  if (!on) {
    const plat::WifiState w = plat::wifiState();
    filament(g, WASH_Y, 5); wash(g, WASH_Y + 5, WASH_H - 5, 235);
    char b[80]; const char *t = "Looking for the light"; snprintf(b, sizeof b, "Tap to pick a different one");
    if (w == plat::WIFI_JOINING) { t = "Joining Wi-Fi"; snprintf(b, sizeof b, "%s", app_.ssid().c_str()); }
    else if (w != plat::WIFI_UP) { t = "Wi-Fi is down"; snprintf(b, sizeof b, "Can't join %s. Tap to fix.", app_.ssid().c_str()); }
    else if (app_.current.empty()) { t = "Choose a light"; snprintf(b, sizeof b, "Tap to see what's on this network"); }
    g.text(FONT_L, 160, 88, t, TEXT, CENTER, 300); g.text(FONT_S, 160, 128, b, DIM, CENTER, 300);
    return;
  }
  const Seg &s = m_.cur();
  if (m_.st.nseg > 1) {
    char b[28]; if (m_.allSelected()) snprintf(b, sizeof b, "All %d", m_.st.nseg); else if (s.name[0]) snprintf(b, sizeof b, "%s", s.name); else snprintf(b, sizeof b, "Seg %d", s.id);
    g.round(242, 6, 72, 26, 13, PANEL_HI); g.text(FONT_S, 278, 11, b, TEXT, CENTER, 62);
  }
  // moon: sleep timer
  const int mx = m_.st.nseg > 1 ? 218 : 294; const Rgb mc = m_.st.nl ? accent_ : FAINT;
  g.circle(mx, 19, 9, mc); g.circle(mx + 4.5f, 16, 7.5f, BG);

  if (m_.liveH > 1) matrix(g, Rect(0, WASH_Y, UI_W, 48)); else { filament(g, WASH_Y, 5); wash(g, WASH_Y + 5, WASH_H - 5, 235); }
  g.text(FONT_L, PAD, 84, m_.effects.size() ? m_.effects[s.fx] : "", TEXT, LEFT, 196);
  g.text(FONT_S, PAD, 119, m_.palettes[s.pal], 0xC4C7CD, LEFT, 196);
  char b[8]; snprintf(b, sizeof b, "%d", (m_.st.bri * 100 + 127) / 255);
  if (m_.st.on) { int px = UI_W - PAD - textWidth(FONT_M, "%"); g.text(FONT_M, px, 116, "%", 0xC4C7CD); g.text(FONT_XL, px - 2, 78, b, TEXT, RIGHT); }
  else g.text(FONT_L, UI_W - PAD, 98, "Off", DIM, RIGHT);

  // power
  g.circle(36, 167, 24, m_.st.on ? accent_ : PANEL_HI); const Rgb ic = m_.st.on ? inkOn(accent_) : TEXT;
  g.ringGap(36, 168, 11, 2.8f, 6, ic); g.line(36, 156, 36, 166, 2.8f, ic);
  // brightness: the filled part IS the light, live
  g.round(R_BRI.x, R_BRI.y, R_BRI.w, R_BRI.h, 13, PANEL);
  const int fw = 16 + (R_BRI.w - 16) * m_.st.bri / 255; Rgb st[20];
  for (int i = 0; i < 20; i++) { int c = i * 159 / 19; st[i] = m_.st.on ? mix(rgb(blur1_[c][0], blur1_[c][1], blur1_[c][2]), accent_, 90) : FAINT; }
  g.setClip(Rect(R_BRI.x, R_BRI.y, fw, R_BRI.h)); g.gradient(R_BRI.x, R_BRI.y, R_BRI.w, R_BRI.h, 13, st, 20); g.noClip();
  g.round(R_BRI.x + fw - 9, R_BRI.y + 9, 4, R_BRI.h - 18, 2, m_.st.on ? TEXT : DIM);
}

void Ui::drawColor(Gfx &g) {
  if (!app_.online()) { empty(g, "Not connected", "Pick a light on the Light tab"); return; }
  const int lc = m_.light(); const Seg &s = m_.cur();
  if (lc & 1) {
    g.wheel(WCX, WCY, WR);
    const float a = hue_ * 6.2831853f, x = WCX + cosf(a) * sat_ * WR, y = WCY + sinf(a) * sat_ * WR;
    g.circle(x, y, 12, BG); g.circle(x, y, 10.5f, TEXT); g.circle(x, y, 8, hsv(hue_, sat_, 1));
  } else { g.text(FONT_M, WCX, 84, "White only", TEXT, CENTER); g.text(FONT_S, WCX, 110, "This light has no colour", DIM, CENTER, 176); }
  // the three colour slots an effect can use
  static const char *const N[] = {"1", "2", "3"};
  for (int i = 0; i < 3; i++) {
    const int x = 196 + i * 40; Rgb c = s.rgbOf(i); if (!c && s.col[i][3]) c = mix(0, 0xFFE2B8, s.col[i][3]);
    if (i == slot_) g.round(x - 3, 9, 40, 42, 11, TEXT);
    g.round(x - 1, 11, 36, 38, 9, BG); g.round(x, 12, 34, 36, 8, c ? c : PANEL);
    g.text(FONT_S, x + 17, 21, N[i], c ? inkOn(c) : DIM, CENTER);
  }
  Rgb vs[2] = {0x101114, hsv(hue_, sat_, 1)};
  g.text(FONT_S, 196, 58, "Level", DIM); hslider(g, Rect(196, 77, 114, 18), vs, 2, val_);
  if (lc & 2) { Rgb w[2] = {0x101114, 0xFFF4E6}; g.text(FONT_S, 196, 102, "White", DIM); hslider(g, Rect(196, 121, 114, 18), w, 2, s.col[slot_][3] / 255.f); }
  if (lc & 4) { Rgb w[3] = {0xFFA040, 0xFFE8CF, 0xBFD8FF}; g.text(FONT_S, 196, 146, "Warmth", DIM); hslider(g, Rect(196, 165, 114, 18), w, 3, s.cct / 255.f); }
  if (!(lc & 6)) for (int i = 0; i < 8; i++) g.round(196 + (i & 3) * 30, 118 + (i >> 2) * 36, 25, 31, 7, SWATCH[i]);
}

void Ui::drawEffects(Gfx &g) {
  if (!app_.online() || !m_.fxOrder.size()) { empty(g, app_.online() ? "Loading effects" : "Not connected", app_.online() ? "" : "Pick a light on the Light tab"); return; }
  g.setClip(Rect(0, viewY_, 160, viewH_));
  const int first = (int)off_ / rowH_;
  for (int r = first; r < rows_ && r < first + viewH_ / rowH_ + 2; r++) {
    const int y = viewY_ + r * rowH_ - (int)off_, id = m_.fxOrder[r]; const bool a = id == m_.cur().fx;
    if (!g.visible(Rect(0, y, 160, rowH_))) continue;
    if (a) g.round(4, y + 1, 152, rowH_ - 2, 9, accent_);
    const char f = m_.fxFlag(id);
    g.text(FONT_M, PAD, y + 8, m_.effects[id], a ? inkOn(accent_) : TEXT, LEFT, f == 'a' ? 118 : 138);
    if (f == 'a') { g.circle(139, y + 24, 3.5f, a ? inkOn(accent_) : DIM); g.line(142, y + 23, 142, y + 12, 1.8f, a ? inkOn(accent_) : DIM); g.line(142, y + 12, 147, y + 14, 1.8f, a ? inkOn(accent_) : DIM); }  // audio-reactive
  }
  g.noClip();
  const int mid = clampi((int)((off_ + viewH_ / 2) / rowH_), 0, rows_ - 1);
  const int n = paramCount(); const Seg &s = m_.cur();
  if (!n) { g.text(FONT_S, 254, 82, "Nothing to", DIM, CENTER); g.text(FONT_S, 254, 99, "adjust here", DIM, CENTER); }
  for (int i = 0; i < 2 && page_ * 2 + i < n; i++) {
    const int p = paramAt(page_ * 2 + i), v = p == 0 ? s.sx : p == 1 ? s.ix : p == 2 ? s.c1 : p == 3 ? s.c2 : s.c3; char b[24]; m_.sliderLabel(s.fx, p, b, sizeof b);
    vslider(g, Rect(192 + i * 64, 28, 58, n > 2 ? 134 : 164), b, v, p == 4 ? 31 : 255);
  }
  if (n > 2) { char b[32]; snprintf(b, sizeof b, "More %d/%d", page_ + 1, (n + 1) / 2); button(g, Rect(192, 166, 122, 28), b, false); }
  rail(g, 164, m_.effects[m_.fxOrder[mid]]);
}

void Ui::drawPalettes(Gfx &g) {
  if (!app_.online() || !m_.palettes.size()) { empty(g, app_.online() ? "Loading palettes" : "Not connected", app_.online() ? "" : "Pick a light on the Light tab"); return; }
  g.setClip(Rect(0, viewY_, UI_W, viewH_));
  const int first = (int)off_ / rowH_;
  for (int r = first; r < rows_ && r < first + viewH_ / rowH_ + 2; r++) {
    const int y = viewY_ + r * rowH_ - (int)off_; const bool a = r == m_.cur().pal;
    if (!g.visible(Rect(0, y, UI_W, rowH_))) continue;
    Rgb st[Model::PAL_STOPS]; m_.palettePreview(r, st);
    if (a) g.round(6, y + 18, 284, 26, 10, TEXT);
    g.gradient(a ? 9 : 8, y + (a ? 21 : 20), a ? 278 : 280, a ? 20 : 22, a ? 8 : 9, st, Model::PAL_STOPS);
    const char *nm = m_.palettes[r]; if (*nm == '*') nm += 2;     // WLED marks its dynamic palettes with "* "
    g.text(FONT_S, PAD, y + 1, nm, a ? TEXT : DIM, LEFT, 270);
  }
  g.noClip(); rail(g, 300, 0);
}

void Ui::drawPresets(Gfx &g) {
  if (!app_.online()) { empty(g, "Not connected", "Pick a light on the Light tab"); return; }
  g.setClip(Rect(0, viewY_, UI_W, viewH_));
  const int first = (int)off_ / rowH_;
  // Tile 0 saves what the light is doing now as a new preset; the presets follow it.
  for (int t = first * 2; t < (int)m_.presets.size() + 1 && t < (first + viewH_ / rowH_ + 2) * 2; t++) {
    const int x = t & 1 ? 163 : 8, y = viewY_ + (t / 2) * rowH_ - (int)off_;
    if (t == 0) {
      g.round(x, y, 149, 50, 11, PANEL);
      g.line(x + 16, y + 25, x + 30, y + 25, 2.4f, accent_); g.line(x + 23, y + 18, x + 23, y + 32, 2.4f, accent_);
      g.text(FONT_M, x + 40, y + 14, "Save current", TEXT, LEFT, 104);
      continue;
    }
    const int i = t - 1; const bool a = m_.presets[i].id == m_.st.ps;
    g.round(x, y, 149, 50, 11, a ? accent_ : PANEL);
    const bool pl = m_.presets[i].playlist; const Rgb c = a ? inkOn(accent_) : TEXT;
    if (pl) { g.line(x + 14, y + 19, x + 14, y + 31, 2, c); g.line(x + 14, y + 19, x + 22, y + 25, 2, c); g.line(x + 14, y + 31, x + 22, y + 25, 2, c); }
    g.text(FONT_M, x + (pl ? 32 : 12), y + 14, m_.presetNames[i], c, LEFT, pl ? 108 : 126);
  }
  if (m_.presetsKnown && !m_.presets.size()) g.text(FONT_S, UI_W / 2, 84, "No presets on this light yet", DIM, CENTER, 300);
  g.noClip();
}

void Ui::drawLights(Gfx &g) {
  header(g, "Lights", !app_.current.empty());
  g.text(FONT_S, 252, 14, app_.searching() ? "Searching" : "Search", app_.searching() ? DIM : TEXT, RIGHT);
  for (int i = 0; i < 3; i++) { g.line(278, 15 + i * 7, 302, 15 + i * 7, 2, DIM); g.circle(284 + (i * 7) % 12, 15.5f + i * 7, 3.6f, TEXT); }
  if (app_.devices.empty()) empty(g, app_.searching() ? "Looking for lights" : "No lights found", app_.searching() ? "This takes a few seconds" : "Same Wi-Fi? You can add one by IP");
  g.setClip(Rect(0, viewY_, UI_W, viewH_));
  for (int r = 0; r < (int)app_.devices.size(); r++) {
    const Device &d = app_.devices[r]; const int y = viewY_ + r * rowH_ - (int)off_; const bool cur = d.host == app_.current;
    if (!g.visible(Rect(0, y, UI_W, rowH_))) continue;
    g.round(6, y + 1, 308, rowH_ - 5, 11, PANEL);
    if (cur) g.round(6, y + 11, 4, rowH_ - 25, 2, accent_);
    const bool off = d.polledAt && !d.answering;
    g.text(FONT_M, 20, y + 4, d.label(), off ? DIM : TEXT, LEFT, 220);
    g.text(FONT_S, 20, y + 24, off ? "Not answering" : d.host.c_str(), DIM, LEFT, 220);
    if (!off) toggle(g, 256, y + 9, d.known && d.on);
  }
  g.noClip();
  button(g, Rect(6, 204, 98, 32), "All off", false); button(g, Rect(111, 204, 98, 32), "All on", false); button(g, Rect(216, 204, 98, 32), "Add by IP", false);
}

void Ui::drawSettings(Gfx &g) {
  static const char *const L[] = {"Wi-Fi", "Ambient mode after", "Back light follows LEDs", "Tap sound", "Dim in the dark", "Flip screen", "Calibrate touch", "Screen test", "Version"};
  header(g, "Settings", true);
  g.setClip(Rect(0, viewY_, UI_W, viewH_));
  for (int r = 0; r < rows_; r++) {
    const int y = viewY_ + r * rowH_ - (int)off_; if (!g.visible(Rect(0, y, UI_W, rowH_))) continue;
    g.text(FONT_M, PAD, y + 9, L[r], TEXT); g.rect(PAD, y + rowH_ - 1, UI_W - 2 * PAD, 1, 0x1C1F25);
    if (r >= 2 && r <= 5) toggle(g, 260, y + 7, r == 2 ? app_.set.rearLed : r == 3 ? app_.set.click : r == 4 ? app_.set.autoDim : app_.set.flip);
    else if (r == 6 || r == 7) { g.line(298, y + 15, 304, y + 21, 2, DIM); g.line(304, y + 21, 298, y + 27, 2, DIM); }
    else g.text(FONT_S, 308, y + 12, settingValue(r).c_str(), DIM, RIGHT, r ? 110 : 200);
  }
  g.noClip();
}

// ─── Sounds (hidden: three quick taps on Settings > Version) ────────────────────
void Ui::tapSounds(int x, int y) {
  if (y < 44) {
    if (x < 160) go(SETTINGS);
    else if (x > 220) { vol_ = (vol_ + 1) & 3; plat::soundVolume(vol_); plat::kvSet("vol", std::string(1, (char)('0' + vol_))); invalidate(); }
    return;
  }
  for (int id = 1; id < SND_COUNT; id++) if (soundRect(id).has(x, y)) plat::sound(plat::soundPlaying() == id ? SND_NONE : (SoundId)id);
}
void Ui::drawSounds(Gfx &g) {
  static const char *const L[SND_COUNT][2] = {{"", ""}, {"On", "power on"}, {"Off", "power off"}, {"Select", "select beep"}, {"Fart", "never the same twice"}, {"Die Forelle", "the washing machine song"}};
  header(g, "Sounds", true);
  g.rect(254, 18, 5, 8, TEXT); for (int i = 0; i < 8; i++) g.rect(259 + i, 17 - i * 3 / 4, 1, 10 + i * 3 / 4 * 2, TEXT);
  for (int i = 0; i < 4; i++) g.rect(276 + i * 8, 26 - i * 4, 5, 4 + i * 4, i <= vol_ ? TEXT : FAINT);
  for (int id = 1; id < SND_COUNT; id++) {
    const Rect r = soundRect(id); if (!g.visible(r)) continue;
    const bool on = id == sndSeen_; const Rgb ink = on ? inkOn(accent_) : TEXT; const int cx = r.x + r.w / 2;
    g.round(r.x, r.y, r.w, r.h, 11, on ? accent_ : PANEL_HI);
    g.text(FONT_M, cx, r.y + 8, L[id][0], ink, CENTER); g.text(FONT_S, cx, r.y + 31, L[id][1], on ? ink : DIM, CENTER, r.w - 12);
    const uint32_t ms = soundMs((SoundId)id); if (on && ms) g.rect(r.x + 12, r.y + r.h - 6, (int)(clampf((now_ - sndAt_) / (float)ms, 0, 1) * (r.w - 24)), 2, ink);
  }
}

void Ui::drawWifi(Gfx &g) {
  header(g, "Choose your Wi-Fi", !app_.ssid().empty());
  if (scanning_) { empty(g, "Scanning", "This takes a few seconds"); return; }
  // Scanning while joined drops the live connection (and the scan itself fails), so don't offer it then.
  if (plat::wifiState() != plat::WIFI_UP) g.text(FONT_S, 308, 14, "Scan", TEXT, RIGHT);
  g.setClip(Rect(0, viewY_, UI_W, viewH_));
  for (int r = 0; r < rows_; r++) {
    const int y = viewY_ + r * rowH_ - (int)off_; if (!g.visible(Rect(0, y, UI_W, rowH_))) continue;
    g.rect(PAD, y + rowH_ - 1, UI_W - 2 * PAD, 1, 0x1C1F25);
    if (r == (int)aps_.size()) { g.text(FONT_M, PAD, y + 9, aps_.empty() ? "Type the network name" : "Hidden network", DIM); continue; }
    const plat::Ap &a = aps_[r]; const bool mine = a.ssid == app_.ssid();
    g.text(FONT_M, PAD, y + 9, a.ssid.c_str(), mine ? accent_ : TEXT, LEFT, 180);
    const plat::WifiState w = plat::wifiState();
    if (mine && w != plat::WIFI_OFF) g.text(FONT_S, 270, y + 12, w == plat::WIFI_JOINING ? "Joining" : w == plat::WIFI_UP ? "Connected" : "Wrong password?", DIM, RIGHT);
    const int bars = a.rssi > -55 ? 4 : a.rssi > -67 ? 3 : a.rssi > -78 ? 2 : 1;
    for (int i = 0; i < 4; i++) g.rect(286 + i * 6, y + 26 - i * 4, 4, 4 + i * 4, i < bars ? TEXT : FAINT);
  }
  g.noClip();
  // A failed scan must not look like an empty room: say so, under the "type the name" row.
  if (scanFailed_ && aps_.empty()) g.text(FONT_S, PAD, viewY_ + rowH_ + 10, "Scan failed. Tap Scan to try again.", DIM, LEFT, UI_W - 2 * PAD);
}

void Ui::drawKeys(Gfx &g) {
  const std::string t = keyUse_ == KEY_PRESET ? "Name for the new preset" : keyUse_ == KEY_HOST ? "IP address of the light" : keyUse_ == KEY_SSID ? "Network name" : "Password for " + ssid_;
  // The prompt lives inside the field as placeholder text so the header can stay slim; it gives
  // way to the typed text, which is what matters while typing.
  g.round(8, 2, 304, KB_FIELD_H - 4, 9, PANEL);
  if (text_.empty()) g.text(FONT_S, 18, 8, t.c_str(), DIM, LEFT, 270);
  // Long text shows its tail; that's the end being typed.
  size_t s = 0; while (textWidth(FONT_M, text_.c_str() + s) > 280) s++;
  const int e = g.text(FONT_M, 18, 5, text_.c_str() + s, TEXT); g.rect(e + 2, 6, 2, 20, accent_);
  for (int k = 0; k < keyCount(); k++) {
    const Rect r = keyRect(k); if (!g.visible(r)) continue;
    const int c = keyCode(k); const bool dn = k == keyDown_, act = c > 255, go = c == K_OK && !text_.empty();
    g.round(r.x + 2, r.y + 2, r.w - 4, r.h - 4, 6, dn || go || (c == K_SHIFT && shift_) ? accent_ : act ? PANEL : PANEL_HI);
    const Rgb ink = dn || go || (c == K_SHIFT && shift_) ? inkOn(accent_) : TEXT; const int cx = r.x + r.w / 2, cy = r.y + r.h / 2; char b[2] = {(char)c, 0};
    const char *l = c == K_OK ? (keyUse_ == KEY_PRESET ? "Save" : keyUse_ == KEY_PASS ? "Join" : keyUse_ == KEY_HOST ? "Add" : "Next") : c == K_CANCEL ? "Cancel" : c == K_PAGE ? (keyPage_ ? "abc" : "123") : c == ' ' ? "space" : 0;
    if (l) g.text(FONT_S, cx, cy - 8, l, c == ' ' ? DIM : ink, CENTER);
    else if (c == K_BACK) { g.line(cx - 9, cy, cx + 9, cy, 2.2f, ink); g.line(cx - 9, cy, cx - 3, cy - 6, 2.2f, ink); g.line(cx - 9, cy, cx - 3, cy + 6, 2.2f, ink); }
    else if (c == K_SHIFT) { if (keyPage_) g.text(FONT_S, cx, cy - 8, keyPage_ == 1 ? "#+=" : "123", ink, CENTER);
      else { g.line(cx, cy - 8, cx, cy + 8, 2.2f, ink); g.line(cx, cy - 8, cx - 6, cy - 2, 2.2f, ink); g.line(cx, cy - 8, cx + 6, cy - 2, 2.2f, ink); } }
    else g.text(FONT_M, cx, cy - 11, b, ink, CENTER);
  }
  // Your fingertip covers the key, so show it above.
  if (keyDown_ >= 0 && keyCode(keyDown_) < 256 && keyCode(keyDown_) != ' ') {
    const Rect r = keyRect(keyDown_); const int x = clampi(r.x - 6, 0, UI_W - 44); char b[2] = {(char)keyCode(keyDown_), 0};
    // Top-row keys sit just under the slim field, so there is no room above them: clamp to the
    // screen edge and let the popup overlap the key's top (the key's own letter stays visible).
    const int py = r.y - 50 < 0 ? 0 : r.y - 50;
    g.round(x, py, 44, 46, 10, TEXT); g.text(FONT_L, x + 22, py + 5, b, BG, CENTER);
  }
}

void Ui::drawCalib(Gfx &g) {
  if (calStep_ > 3) return;
  const int x = calStep_ & 1 ? UI_W - 24 : 24, y = calStep_ & 2 ? UI_H - 24 : 24;
  g.text(FONT_M, 160, 92, "Press and hold the target", TEXT, CENTER); char b[24]; snprintf(b, sizeof b, "%d of 4", calStep_ + 1); g.text(FONT_S, 160, 120, b, DIM, CENTER);
  g.ring(x, y, 14, 2, accent_); g.line(x - 20, y, x + 20, y, 1.4f, TEXT); g.line(x, y - 20, x, y + 20, 1.4f, TEXT);
}

void Ui::drawAmbient(Gfx &g) {
  if (m_.liveH > 1) { matrix(g, Rect(0, 20, UI_W, 200)); return; }
  filament(g, 0, 6); wash(g, 6, UI_H - 6, 245);
}

// ================================================================================
// CORE - User interface
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         ui.h
// Purpose:      Every screen, all touch handling, and the dirty-rectangle bookkeeping
//               that keeps a 55 MHz SPI panel feeling like a phone.
// Dependencies: app.h, gfx.h
//
// Host loop:    ui.touch(...); ui.tick(); while (ui.nextStrip(r)) { Gfx g(buf, r);
//               ui.draw(g); push buf to the panel at r; }
//
// draw() paints the whole current screen through the clip window it is given, so a
// screen has exactly one description of itself and can't half-update.
// ================================================================================
#pragma once
#include "app.h"
#include "gfx.h"

static const int UI_W = 320, UI_H = 240;

class Ui {
 public:
  enum Screen { SPLASH, WIFI, KEYS, LIGHTS, SETTINGS, CALIB, SOUNDS, HOME, COLOR, EFFECTS, PALETTES, PRESETS, AMBIENT };
  static const int STRIP_PX = UI_W * 24;           // size of the caller's buffer, in pixels

  explicit Ui(App &a);
  void begin();
  uint32_t bandPaints() const { return bandPaints_; }   // Home band repaints so far (diagnostic, shown by `state`)
  void touch(bool down, int x, int y);             // feed every loop, screen coordinates
  void tick();
  bool nextStrip(Rect &r);                         // next piece of screen to repaint
  void draw(Gfx &g);
  void invalidate() { dirty_ = Rect(0, 0, UI_W, UI_H); }
  void go(Screen s);
  Screen screen() const { return scr_; }
  bool scanFailed() const { return scanFailed_; }
  static const char *screenName(Screen s);
  bool animating() const { return touching_ || vel_ != 0 || scr_ == AMBIENT; }

 private:
  App &app_; Model &m_; Screen scr_, back_; uint32_t enteredAt_, now_;
  Rect dirty_, strip_; int stripY_; bool inPass_;

  // touch
  bool touching_, moved_, swallow_; int sx_, sy_, tx_, ty_; uint32_t downAt_, lastTouch_, lastMove_;
  enum Grab { G_NONE, G_BRI, G_WHEEL, G_VAL, G_WHITE, G_CCT, G_PARAM0, G_PARAM1, G_PARAM2, G_LIST, G_RAIL, G_WASH, G_KEY } grab_;
  void press(int x, int y); void drag(int x, int y); void release(int x, int y); void tap(int x, int y);

  // scrolling list, shared by every list screen
  float off_, vel_; int rowH_, rows_, viewY_, viewH_; float listPos_[AMBIENT + 1];
  void setList(int rows, int rowH, int y, int h);
  float maxOff() const { float v = (float)rows_ * rowH_ - viewH_; return v > 0 ? v : 0; }
  int  rowAt(int y) const { int r = (int)((y - viewY_ + off_) / rowH_); return y >= viewY_ && y < viewY_ + viewH_ && r >= 0 && r < rows_ ? r : -1; }
  void reveal(int row);
  void railTo(int y);

  // live light
  int16_t col_[160][3]; uint8_t blur1_[160][3], blur2_[160][3]; uint32_t liveSeen_, animAt_, bandAt_; int16_t shown_[160][3]; uint32_t bandPaints_;
  bool bandDue(bool moving);
  Rgb accent_; bool stepLight(); bool refreshAccent();
  void wash(Gfx &g, int y, int h, int gain);
  void filament(Gfx &g, int y, int h);
  void matrix(Gfx &g, const Rect &r);
  Rgb liveAt(int x) const { return rgb(col_[x][0] >> 6, col_[x][1] >> 6, col_[x][2] >> 6); }

  // colour editor
  int slot_; float hue_, sat_, val_; int page_;
  void syncColor(); void pushColor(); void pickWheel(int x, int y);

  // keyboard
  enum KeyUse { KEY_PASS, KEY_HOST, KEY_SSID, KEY_PRESET } keyUse_; std::string text_, ssid_; int keyPage_; bool shift_; int keyDown_;
  void openKeys(KeyUse u, const std::string &initial);
  int  keyAt(int x, int y) const; Rect keyRect(int k) const; int keyCode(int k) const; int keyCount() const;
  void keyPress(int code);

  std::vector<plat::Ap> aps_; bool scanning_, scanFailed_;
  int eggs_, vol_, sndSeen_; uint32_t eggAt_, sndAt_;    // the sound page is hidden behind Settings > Version
  int calStep_; int calRaw_[4][2]; bool calWait_;
  uint32_t stateSeen_, assetSeen_, devSeen_; bool onlineSeen_; std::string toastSeen_; int wifiSeen_; bool asleep_;

  void drawSplash(Gfx &g); void drawWifi(Gfx &g); void drawKeys(Gfx &g); void drawLights(Gfx &g); void drawSettings(Gfx &g);
  void drawCalib(Gfx &g); void drawHome(Gfx &g); void drawColor(Gfx &g); void drawEffects(Gfx &g); void drawPalettes(Gfx &g);
  void drawPresets(Gfx &g); void drawAmbient(Gfx &g); void drawSounds(Gfx &g); void tapSounds(int x, int y); void drawNav(Gfx &g); void drawToast(Gfx &g);
  void header(Gfx &g, const char *title, bool back);
  void vslider(Gfx &g, const Rect &r, const char *label, int v, int max);
  void hslider(Gfx &g, const Rect &r, const Rgb *stops, int n, float v);
  void toggle(Gfx &g, int x, int y, bool on);
  void button(Gfx &g, const Rect &r, const char *label, bool lit);
  void rail(Gfx &g, int x, const char *bubble);
  void empty(Gfx &g, const char *a, const char *b);
  void tapSettings(int row); std::string settingValue(int row) const;
  void nextPreset(int dir); void newPresetName(); int paramCount() const; int paramAt(int i) const;
  void wake(); void lightOutput();
  bool tabs() const { return scr_ >= HOME && scr_ <= PRESETS; }
};

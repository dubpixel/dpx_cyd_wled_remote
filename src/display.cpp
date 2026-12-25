// ================================================================================
// FIRMWARE - Display & Touch Driver
// ================================================================================
// TFT_eSPI blits + XPT2046 touch on its own SPI bus
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         display.cpp
// Purpose:      Init, backlight PWM, screen test, strip blits, touch filtering.
//               Everything TFT_eSPI and XPT2046 lives here — nothing bleeds into
//               main.cpp or other modules.
// Dependencies: TFT_eSPI ^2.5.33, XPT2046_Touchscreen (GitHub HEAD)
//               config.h for all pin and dimension constants
//
// CRITICAL — read before touching this file:
//   • All TFT_eSPI config comes from -D build flags in platformio.ini, NOT from
//     User_Setup.h. Do not add driver or pin settings here.
//   • Touch is on HSPI (its own bus). See the touch section below.
//   • Rotation is runtime only (setRotation). There is no build flag for it.
//
// ================================================================================

#include "display.h"
#include "config.h"
#include "touchcal.h"
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>
#include <math.h>

// ─── Display Driver Initialization ────────────────────────────────────────────────
//
// TFT_eSPI is configured ENTIRELY via build flags in platformio.ini. Nothing here
// or in User_Setup.h affects it. The library's User_Setup.h search depends on
// include-path order, which changes as you add libraries, so it silently picks up
// different config in different compilation units. Build flags are the only way to
// guarantee every file sees the same thing.
//
// Two things that are NOT set here, and where they actually live:
//
//   Display IC (ST7789 vs ILI9341_2) -> platformio.ini, and READ THE COMMENT THERE.
//   The same part number ships with either IC. You cannot tell which you have from
//   the board, the listing, or the silk screen -- you flash one and look at the
//   edges. Wrong pick = permanent strip of corruption down the right/bottom.
//
//   Rotation -> setRotation() below, at runtime. TFT_eSPI has no rotation build
//   flag; if you see -DTFT_ROTATION anywhere it is doing nothing.
//
// SPI frequency is in platformio.ini (55MHz, proven on CYD). Drop it to 40 or 27MHz
// if you get flicker or torn frames -- but only after confirming the driver is right,
// since driver-mismatch corruption looks similar and will not respond to it.

static void touchTask(void *);
struct TouchEv { bool down; int16_t x, y; };
static QueueHandle_t touchQ;
static TFT_eSPI tft;

// Touch gets its own SPI peripheral. The display owns the global SPI object
// (VSPI, bound in main.cpp); the XPT2046 is on entirely different pins. See the
// touch section of config.h for why this is not optional.
static SPIClass touchSPI(HSPI);
static XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

void displayInit() {
  Serial.println("[DISP] TFT init...");
  tft.init();
  // Rotation 3 = landscape, 320x240 drawable (VIEW_W x VIEW_H in config.h).
  // The panel itself is portrait 240x320; rotation swaps it. Draw against
  // VIEW_W/VIEW_H, never SCREEN_W/SCREEN_H.
  // 0 = portrait, 1 = landscape, 2 = portrait flipped, 3 = landscape flipped.
  tft.setRotation(3);
  tft.fillScreen(TFT_BLACK);
  Serial.println("[DISP] TFT OK");

  // Backlight control via PWM on TFT_BL (GPIO 21)
  // ledcSetup(channel, frequency, resolution)
  // ledcAttachPin(GPIO, channel)
  // ledcWrite(channel, brightness 0-255)
  Serial.println("[DISP] Backlight setup...");
  ledcSetup(0, 5000, 8);           // Channel 0, 5kHz PWM, 8-bit depth
  ledcAttachPin(TFT_BL, 0);        // Attach backlight GPIO to channel 0
  displaySetBrightness(0);         // Dark until the first frame is drawn
  Serial.println("[DISP] Backlight OK");

  // XPT2046 touch controller on its own SPI bus -- NOT the display's.
  // touch.begin() with no argument binds to the global SPI object, which points
  // at the display's pins, and then silently never reads the digitiser.
  touchSPI.begin(TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(3);            // Never changes; see displayFlip()
  displayCalibration("");
  Serial.printf("[DISP] Touch on own SPI (clk=%d miso=%d mosi=%d cs=%d irq=%d)\n",
    TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS, TOUCH_IRQ);

  touchQ = xQueueCreate(24, sizeof(TouchEv));
  xTaskCreatePinnedToCore(touchTask, "touch", 3072, nullptr, 3, nullptr, 1);

  Serial.println("[DISP] Initialized");
}

void displaySetBrightness(uint8_t val) {
  // PWM value: 0 = off, 255 = max brightness
  ledcWrite(0, val);
}

void displayDiagnostic() {
  displaySetBrightness(255);
  // Boot-time hardware check. Run this on a fresh board BEFORE writing any UI --
  // it is how you tell whether you picked the right display driver.
  //
  // WHAT YOU SHOULD SEE: four solid quadrants filling the whole panel edge to
  // edge -- red top-left, green top-right, blue bottom-left, yellow bottom-right,
  // then white "Display OK" text.
  //
  // WHAT A WRONG DRIVER LOOKS LIKE: the quadrants render, but a band of noise or
  // frozen garbage sits along the right edge, the bottom edge, or both, and stays
  // there. Go swap the driver in platformio.ini. It is not wiring, not SPI
  // frequency, not rotation -- those fail differently (blank screen, torn frames,
  // sideways image). Edge band = driver.
  //
  // WHAT SWAPPED COLOURS LOOK LIKE: red and blue quadrants trade places -> you
  // need TFT_RGB_ORDER=TFT_BGR. Everything photo-negative -> toggle
  // TFT_INVERSION_OFF / TFT_INVERSION_ON. Both flags are on the ILI9341_2 branch
  // in platformio.ini already.

  Serial.println("[DISP] Running diagnostic...");

  // Quadrants sized from VIEW_* so this stays correct if you change rotation.
  const int hw = VIEW_W / 2;
  const int hh = VIEW_H / 2;

  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0,  0,  hw, hh, TFT_RED);
  tft.fillRect(hw, 0,  hw, hh, TFT_GREEN);
  tft.fillRect(0,  hh, hw, hh, TFT_BLUE);
  tft.fillRect(hw, hh, hw, hh, TFT_YELLOW);
  delay(1500);

  // Text test: verify fonts and rendering
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Display OK", 50, 100, 4);
  delay(700);

  Serial.println("[DISP] Diagnostic complete");
}

// ─── Strip blits ────────────────────────────────────────────────────────────────
static bool flipped = false;

void displayFlip(bool f) { flipped = f; tft.setRotation(f ? 1 : 3); }

void displayPush(int x, int y, int w, int h, const uint16_t *px) {
  tft.setSwapBytes(true);                           // renderer is little-endian, panel is big
  tft.pushImage(x, y, w, h, const_cast<uint16_t *>(px));
}

// ─── Touch ──────────────────────────────────────────────────────────────────────
// The XPT2046 always stays in rotation 3, whatever the picture does, so one stored
// calibration is valid both ways up; flipping is done on the final coordinates.
static int calX0, calX1, calY0, calY1;

void displayCalibration(const std::string &v) {
  calX0 = TOUCH_X_MIN_DEFAULT; calX1 = TOUCH_X_MAX_DEFAULT; calY0 = TOUCH_Y_MIN_DEFAULT; calY1 = TOUCH_Y_MAX_DEFAULT;
  // Only an ordered, in-range set is trusted: a calibration saved with the picture flipped (issue #9) has
  // min > max, which would mirror every tap. Anything else falls back to the defaults.
  int w[4]; const bool saved = touchcal::parse(v, w);
  if (saved) { calX0 = w[0]; calX1 = w[1]; calY0 = w[2]; calY1 = w[3]; }
  Serial.printf("[TOUCH] cal x %d..%d y %d..%d (%s)%s\n", calX0, calX1, calY0, calY1, saved ? "saved" : "default",
                !saved && !v.empty() ? "  stored value rejected: " : ""); if (!saved && !v.empty()) Serial.println(v.c_str());
}

static bool readRaw(int &x, int &y) {
  if (!touch.touched()) return false;
  TS_Point p = touch.getPoint(); x = p.x; y = p.y;
  // A dead or unplugged digitiser reads all zeros (or all ones), which the library
  // turns into maximum pressure: a finger that never lifts. Glass never reads at the
  // ADC's end stops, so anything there is not a touch. (QEMU behaves this way too.)
  return x > 30 && x < 4065 && y > 30 && y < 4065;
}

static volatile uint32_t rawNow = 0;                // bit 31 = touched, x in 30..16, y in 15..0

// Resistive panels lie at both ends of a press: the first contact and the lift-off
// report positions tens of pixels away. So: require two consecutive samples before
// announcing a touch, report one sample late (the lift-off sample is never seen),
// and ride out single-sample dropouts so a drag doesn't break into taps.
static bool filterTouch(int &x, int &y) {
  static int n = 0, miss = 0, px[3], py[3]; static float sx, sy; static bool down = false;
  int rx, ry;
  const bool hit = readRaw(rx, ry);
  rawNow = hit ? (uint32_t)rx << 16 | (uint32_t)ry | 0x80000000u : 0;
  if (hit) {
    int tx = (rx - calX0) * VIEW_W / (calX1 - calX0), ty = (ry - calY0) * VIEW_H / (calY1 - calY0);
    if (flipped) { tx = VIEW_W - 1 - tx; ty = VIEW_H - 1 - ty; }
    tx = constrain(tx, 0, VIEW_W - 1); ty = constrain(ty, 0, VIEW_H - 1);
    px[2] = px[1]; py[2] = py[1]; px[1] = px[0]; py[1] = py[0]; px[0] = tx; py[0] = ty;
    miss = 0; if (n < 100) n++;
    if (n == 3) { sx = px[1]; sy = py[1]; down = true; }
    else if (n > 3) {
      // Steady finger: heavy smoothing. Fast finger: follow it.
      const float d = fabsf(px[1] - sx) + fabsf(py[1] - sy), k = d > 14 ? .8f : d > 4 ? .45f : .15f;
      sx += (px[1] - sx) * k; sy += (py[1] - sy) * k;
    }
  } else if (++miss > 2) { n = 0; down = false; }
  x = (int)(sx + .5f); y = (int)(sy + .5f);
  return down;
}

// Sampling runs in its own task. A full repaint blocks the main loop for ~40 ms; a
// quick tap would slip between two loops if they did the sampling. The digitiser is
// on its own SPI bus, so this never contends with the display.
static void touchTask(void *) {
  bool was = false; TickType_t t = xTaskGetTickCount();
  for (;;) {
    int x, y; const bool d = filterTouch(x, y);
    if (d || was) {
      TouchEv e = {d, (int16_t)x, (int16_t)y};
      // Never drop a transition: make room by discarding the oldest sample.
      if (xQueueSend(touchQ, &e, 0) != pdTRUE) { TouchEv old; xQueueReceive(touchQ, &old, 0); xQueueSend(touchQ, &e, 0); }
    }
    was = d; vTaskDelayUntil(&t, pdMS_TO_TICKS(8));
  }
}

// One event per call: the newest position, but stopping at every press and release.
bool displayTouch(int &x, int &y, bool &more) {
  static TouchEv cur = {false, 0, 0}; TouchEv e;
  // `more` is in/out: inside, it means "this call already consumed an event". It must start false on
  // every call. Left at the caller's previous value (true while draining), a press or release queued
  // behind other samples was never consumed and the caller's do/while spun forever: the first tap on
  // the keyboard locked the board (issue #1).
  more = false;
  while (xQueuePeek(touchQ, &e, 0) == pdTRUE) {
    const bool edge = e.down != cur.down;
    if (edge && more) break;                         // `more` = we already moved this call
    xQueueReceive(touchQ, &cur, 0); more = true;
    if (edge) break;
  }
  more = uxQueueMessagesWaiting(touchQ) > 0;
  x = cur.x; y = cur.y;
  return cur.down;
}

bool displayTouchRaw(int &x, int &y) { const uint32_t r = rawNow; x = r >> 16 & 0x7FFF; y = r & 0xFFFF; return r >> 31; }

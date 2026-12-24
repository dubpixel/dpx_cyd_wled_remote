// ================================================================================
// FIRMWARE - Display & Touch Driver
// ================================================================================
// TFT_eSPI render + XPT2046 touch on its own SPI bus
// ================================================================================
// PROJECT: dpx-cyd-template
// ================================================================================
//
// File:         display.cpp
// Purpose:      Init, backlight PWM, boot diagnostic, render loop, touch polling.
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
#include <TFT_eSPI.h>
#include <XPT2046_Touchscreen.h>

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
  displaySetBrightness(255);       // Max brightness initially
  Serial.println("[DISP] Backlight OK");

  // XPT2046 touch controller on its own SPI bus -- NOT the display's.
  // touch.begin() with no argument binds to the global SPI object, which points
  // at the display's pins, and then silently never reads the digitiser.
  touchSPI.begin(TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
  touch.begin(touchSPI);
  touch.setRotation(3);            // Match display rotation
  Serial.printf("[DISP] Touch on own SPI (clk=%d miso=%d mosi=%d cs=%d irq=%d)\n",
    TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS, TOUCH_IRQ);

  Serial.println("[DISP] Initialized");
}

void displaySetBrightness(uint8_t val) {
  // PWM value: 0 = off, 255 = max brightness
  ledcWrite(0, val);
}

void displayDiagnostic() {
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
  delay(2000);

  // Text test: verify fonts and rendering
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Display OK", 50, 100, 4);
  delay(1000);

  Serial.println("[DISP] Diagnostic complete");
}

void displayUpdate() {
  // Main display render function. Call this whenever content changes
  // or on a timer (e.g., every 100ms for animations).

  tft.fillScreen(TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(10, 10);
  tft.println("CYD Template");

  tft.setTextSize(1);
  tft.setCursor(10, 50);
  tft.print("Uptime: ");
  tft.print(millis() / 1000);
  tft.println("s");

  // Add your content rendering here
}

bool displayHandleTouch() {
  // Check if screen was touched; return true if handled
  if (!touch.tirqTouched() || !touch.touched()) return false;

  TS_Point p = touch.getPoint();
  // p.x, p.y are raw touch coordinates (must be calibrated per unit)

  Serial.printf("[TOUCH] x=%d, y=%d\n", p.x, p.y);
  return true;
}

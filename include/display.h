// ================================================================================
// FIRMWARE - Display & Touch Interface
// ================================================================================
// Public API for the CYD display and XPT2046 touch controller
// ================================================================================
// PROJECT: dpx-cyd-template
// ================================================================================
//
// File:         display.h
// Purpose:      Declares the five functions that everything outside display.cpp
//               needs. Implementation lives in display.cpp; internal state
//               (TFT_eSPI, SPIClass, XPT2046_Touchscreen) is not exposed here.
// Dependencies: TFT_eSPI, XPT2046_Touchscreen (via display.cpp)
//
// ================================================================================

#pragma once
#include <cstdint>

// ─── displayInit() ───────────────────────────────────────────────────────────────
//
// Full hardware bring-up: TFT_eSPI init, rotation, backlight PWM, and XPT2046
// touch controller on its own HSPI bus.
//
// Call order matters:
//   1. SPI.begin() in main.cpp BEFORE displayInit() — TFT_eSPI needs the display
//      SPI bus (VSPI) already initialised.
//   2. displayInit() — inits display, backlight, then touch on its own HSPI bus.
//   3. displayDiagnostic() — optional but strongly recommended on first flash.
//
// Sets rotation to 3 (landscape 320x240). Change tft.setRotation() and
// touch.setRotation() inside if you want portrait or a different orientation —
// they must match. There is no build flag for rotation; it is runtime only.
void displayInit();

// ─── displaySetBrightness(val) ───────────────────────────────────────────────────
//
// Set backlight brightness via LEDC PWM on TFT_BL.
//
// val: 0 = off, 255 = max.
//
// The backlight GPIO is set per build environment in platformio.ini (GPIO 21
// standard, GPIO 27 on some "2USB"/R2 variants). displayInit() attaches the
// LEDC channel; call this any time after that.
void displaySetBrightness(uint8_t val);

// ─── displayDiagnostic() ─────────────────────────────────────────────────────────
//
// Boot-time hardware self-test. Run this immediately after displayInit() on any
// new board or after changing the driver configuration.
//
// Draws four solid quadrants (red TL, green TR, blue BL, yellow BR), pauses 2 s,
// then shows white "Display OK" text.
//
// What you should see vs. what each failure means:
//
//   Four clean quadrants edge-to-edge          → driver correct, done
//   Band of static/corruption right or bottom  → wrong DRIVER (swap ST7789/ILI9341)
//   Every quadrant colour bit-flipped          → INVERSION wrong (TFT_INVERSION_OFF)
//   Only red and blue swapped                  → RGB order wrong (TFT_RGB_ORDER)
//
// This is the fastest way to identify which of the three display config traps
// you've hit. Do not guess; run the diagnostic and read the output.
void displayDiagnostic();

// ─── displayUpdate() ─────────────────────────────────────────────────────────────
//
// Main render function. Redraws the screen with current application state.
//
// In the template this clears to black and prints a minimal status string.
// Replace the body with your actual UI.
//
// Typical call pattern (from loop()):
//   if (now - lastRender >= 100) { displayUpdate(); lastRender = now; }
//
// The display is not double-buffered; complex scenes may flicker. Minimise
// full-screen clears (fillScreen) and prefer region-level updates where possible.
void displayUpdate();

// ─── displayHandleTouch() ────────────────────────────────────────────────────────
//
// Poll XPT2046 for touch activity and dispatch if touched.
//
// Returns true if a touch event was processed, false otherwise.
//
// Uses tirqTouched() (IRQ line) as a cheap pre-filter before calling touched(),
// which does a full SPI read. The IRQ pin (TOUCH_IRQ, GPIO 36) is input-only
// and cannot be driven; leave it as an input.
//
// Raw coordinates from getPoint() are in digitiser units, not pixels. Resistive
// panels vary per unit — run a calibration pass and map against your VIEW_W/VIEW_H
// before using these for hit testing. See TOUCH_X/Y_MIN/MAX_DEFAULT in config.h
// for measured starting points.
bool displayHandleTouch();

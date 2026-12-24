// ================================================================================
// FIRMWARE - Application Entry Point
// ================================================================================
// CYD template starter — display + touch working, BLE/WiFi stubs ready to fill in
// ================================================================================
// PROJECT: dpx-cyd-template
// ================================================================================
//
// File:         main.cpp
// Purpose:      setup() / loop() orchestration. One file calls everything else;
//               all subsystem logic lives in its own module.
// Dependencies: display.cpp / display.h, health.cpp / health.h, config.h
//
// ================================================================================

// ─── CYD Template — modular starter, display + touch working, BLE/WiFi stubbed ──
//
// Panel is 240x320 native; rotation 3 gives you 320x240 landscape to draw on.
//
// FIRST FLASH ON A NEW BOARD: watch the boot diagnostic. Four clean quadrants edge
// to edge means the display driver is right. A band of corruption down the right or
// bottom edge means it isn't — go swap ST7789 / ILI9341_2 in platformio.ini. The
// same part number ships with either IC and you cannot tell them apart by looking,
// so flashing is the test. See README "Read This First".
//
// The other trap, already handled in display.cpp: the touch controller is on its own
// SPI bus, not the display's. Bare touch.begin() compiles, boots, logs "Touch OK",
// and silently never reads the digitiser.
//
// Also pre-solved: SPIFFS linker stub (src/spiffs.c) for TFT_eSPI 2.5.33's
// unconditional #include <SPIFFS.h>; all TFT_eSPI config via build flags so it can't
// vary per compilation unit.

#include <Arduino.h>
#include <SPI.h>
#include "config.h"
#include "display.h"
#include "health.h"

void setup() {
  Serial.begin(SERIAL_BAUD);
  delay(500);  // Wait for USB-to-serial chip to stabilize

  Serial.println("\n\n=== BOOT START ===");
  Serial.printf("FW Version: %s\n", FW_VERSION);
  // Reset reason + heap reserve. FIRST, before anything allocates: the reserve
  // only helps if it's taken while the heap is still one clean block.
  healthBoot();
  Serial.flush();

  // ─── Display + Touch ──────────────────────────────────────────────────────
  Serial.println("[1/3] Display + Touch...");
  Serial.flush();
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);  // Init SPI bus
  delay(50);
  displayInit();                                  // Init display, backlight, touch
  Serial.println("  Display diagnostic running...");
  Serial.flush();
  displayDiagnostic();                            // Test all 4 quadrants for corruption
  Serial.println("  Diagnostic OK");
  Serial.flush();

  // ─── BLE (stub for now) ───────────────────────────────────────────────────
  Serial.println("[2/3] BLE...");
  Serial.flush();
  Serial.println("  BLE scanner would initialize here");
  Serial.println("  Add: #include <NimBLEDevice.h>, call bleInit()");
  // When you write bleInit(), do these from day one (AGENTS.md gotcha 7):
  //   scan->setMaxResults(0);   // else NimBLE keeps EVERY device heard on the
  //                             // heap until the next scan -> bad_alloc abort
  //   scan->setInterval(BLE_SCAN_INTERVAL_UNITS);
  //   scan->setWindow(BLE_SCAN_WINDOW_UNITS);    // ~30% duty, Wi-Fi needs air
  //   NimBLEDevice::addIgnored(addr) for adverts you know aren't yours, from
  //   onResult(), so NimBLE stops allocating for them at all (bounded ring).
  //   A scan watchdog: isScanning() has been seen to never go false.
  Serial.flush();

  // ─── WiFi (stub for now) ──────────────────────────────────────────────────
  Serial.println("[3/3] WiFi...");
  Serial.flush();
  Serial.println("  WiFi / AsyncWebServer would initialize here");
  Serial.println("  Add: #include <AsyncWebServer.h>, call wifiInit()");
  // When you write wifiInit(): call healthLogWifi() on connect and on every
  // disconnect (with the event's reason code), and feed real "configured" /
  // "online" into healthUpdate() below so the network watchdog can act.
  Serial.flush();

  Serial.println("\n=== BOOT SUCCESS ===\n");
  Serial.flush();
}

void loop() {
  static uint32_t lastDisplayUpdate = 0;
  uint32_t now = millis();

  // Serial commands: 's' = full health status. Add your own here.
  while (Serial.available()) {
    if (Serial.read() == 's') healthPrintStatus();
  }

  // Heartbeat + network watchdog + optional nightly reboot.
  // netConfigured / netOnline are false until you add networking -- then pass
  // "have credentials" and "STA up AND app session (MQTT) connected".
  const bool netConfigured = false;
  const bool netOnline     = false;
  healthUpdate(now, netConfigured, netOnline);

  // Process touch input
  if (displayHandleTouch()) {
    Serial.println("[MAIN] Touch handled");
  }

  // Update display at ~10 Hz (every 100ms) or on-demand
  if (now - lastDisplayUpdate >= 100) {
    displayUpdate();
    lastDisplayUpdate = now;
  }

  // BLE / WiFi update calls would go here
  // bleUpdate();
  // wifiUpdate();

  delay(50);
}

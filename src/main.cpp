// ================================================================================
// FIRMWARE - Application Entry Point
// ================================================================================
// WLED remote for the Cheap Yellow Display
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         main.cpp
// Purpose:      setup() / loop() orchestration only. The app lives in lib/core and
//               knows nothing about Arduino; this file feeds it touches and pushes
//               the strips it paints to the panel.
// Dependencies: lib/core, display.cpp, platform_esp32.cpp, health.cpp, config.h
//
// ================================================================================
#include <Arduino.h>
#include <SPI.h>
#include <WiFi.h>
#include <ping/ping_sock.h>
#include "config.h"
#include "display.h"
#include "health.h"
#include "app.h"
#include "console.h"
#include "ui.h"

SET_LOOP_TASK_STACK_SIZE(12 * 1024);                // full-state parsing nests deeper than the default 8 KB likes

void platformUpdate();

static App app;
static Ui ui(app);
static void serialOut(const char *s, size_t n) { Serial.write((const uint8_t *)s, n); }
static Console console(app, ui, serialOut);
static const uint32_t SLOW_LOOP_MS = 100;           // a pass longer than this is logged as [SLOW]
static uint16_t *strip;                             // 15 KB, the only pixel memory we have

// ─── Watchdog evidence ──────────────────────────────────────────────────────────
// The template's rule: WiFi.status() lies, so judge "online" by real traffic. But a
// light that's switched off at the wall is normal, and must not trigger a radio
// reset every ten minutes. So with no light connected, a ping reply from the
// gateway is the proof that packets still flow.
static volatile uint32_t lastPong = 0;
static void pingGateway(uint32_t now) {
#ifndef NO_RADIO
  static uint32_t at = 0; static esp_ping_handle_t h = nullptr;
  if (now - at < GATEWAY_PING_MS || WiFi.status() != WL_CONNECTED) return;
  at = now;
  if (h) { esp_ping_stop(h); esp_ping_delete_session(h); h = nullptr; }
  esp_ping_config_t c = ESP_PING_DEFAULT_CONFIG(); c.count = 2;
  c.target_addr.type = IPADDR_TYPE_V4; c.target_addr.u_addr.ip4.addr = (uint32_t)WiFi.gatewayIP();
  esp_ping_callbacks_t cb = {}; cb.on_ping_success = [](esp_ping_handle_t, void *) { lastPong = millis(); };
  if (esp_ping_new_session(&c, &cb, &h) == ESP_OK) esp_ping_start(h); else h = nullptr;
#endif
}

void setup() {
  pinMode(SPEAKER_PIN, OUTPUT); digitalWrite(SPEAKER_PIN, LOW);   // first: a floating pin hums through the amp
  Serial.setRxBufferSize(512);
  Serial.begin(SERIAL_BAUD);
  delay(300);
  Serial.println("\n\n=== BOOT START ===");
  Serial.printf("dpx_cyd_wled_remote %s\n", FW_VERSION);
  healthBoot();

  Serial.println("[1/3] Display + Touch...");
  strip = (uint16_t *)malloc(Ui::STRIP_PX * 2);     // before Wi-Fi fragments the heap
  if (!strip) healthDeepReset("no memory for the strip buffer");
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, -1);
  displayInit();
  displayCalibration(plat::kvGet("cal"));
  if (plat::kvGet("tested").empty()) {
    // First boot on this board: show the quadrants once, because the display IC is a
    // coin flip and this is how you see it. Afterwards: Settings > Screen test.
    displayDiagnostic(); plat::kvSet("tested", "1");
  }

  Serial.println("[2/3] App + Wi-Fi...");
  app.begin();
  Serial.println("[3/3] UI...");
  ui.begin();
  Serial.println("=== BOOT SUCCESS ===\n");
  healthPrintStatus();
}

static void serialCommands() {
  static std::string line;
  while (Serial.available()) {
    const char c = Serial.read();
    if (c == '\r') continue;
    if (c != '\n') { if (line.size() < 160) line += c; continue; }
    if (line == "s") healthPrintStatus();
    else if (line == "test") { displayDiagnostic(); ui.invalidate(); }
    else if (!line.empty()) {
      char ex[96]; snprintf(ex, sizeof ex, ",\"heap\":%u,\"maxblk\":%u,\"minheap\":%u,\"stack\":%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap(), ESP.getMinFreeHeap(), (unsigned)uxTaskGetStackHighWaterMark(nullptr));
      console.setExtra(ex);
      if (!console.line(line)) Serial.println("? try: help");
    }
    line.clear();
  }
}

void loop() {
  const uint32_t now = millis();
  // Stall finder: lap[] holds when each stage finished, so a pass over SLOW_LOOP_MS can say which
  // stage ate the time. A blocked loop() freezes touch handling and painting alike (see AGENTS.md).
  uint32_t lap[6]; const uint32_t t00 = micros();
  serialCommands();
  app.tick(); lap[0] = micros();

  bool down, more = false; int x = 0, y = 0;
  if (console.gesture(down, x, y)) ui.touch(down, x, y);
  else do { down = displayTouch(x, y, more); ui.touch(down, x, y); } while (more);
  lap[1] = micros();
  ui.tick(); lap[2] = micros();

  // Paint. Input is polled between strips' worth of work, not in the middle of one.
  static uint32_t worst = 0, frames = 0; const uint32_t t0 = micros(); Rect r; bool drew = false;
  while (ui.nextStrip(r)) { Gfx g(strip, r); ui.draw(g); displayPush(r.x, r.y, r.w, r.h, strip); drew = true; }
  if (drew) { frames++; worst = max(worst, (uint32_t)(micros() - t0)); }
  static uint32_t perfAt = 0;
  if (now - perfAt > 60000) { if (perfAt) Serial.printf("[PERF] %u frames/min, slowest %u ms\n", frames, worst / 1000); perfAt = now; frames = worst = 0; }

  lap[3] = micros();
  platformUpdate();
  if (app.online()) lastPong = now; else pingGateway(now);
  const bool online = plat::wifiState() == plat::WIFI_UP && lastPong && now - lastPong < 3 * GATEWAY_PING_MS;
  healthUpdate(now, !app.ssid().empty(), online);
  lap[4] = micros();
  if (lap[4] - t00 > SLOW_LOOP_MS * 1000UL)
    Serial.printf("[SLOW] loop %u ms: app %u, touch %u, ui %u, paint %u, net+health %u (ms)\n", (lap[4] - t00) / 1000, (lap[0] - t00) / 1000,
                  (lap[1] - lap[0]) / 1000, (lap[2] - lap[1]) / 1000, (lap[3] - lap[2]) / 1000, (lap[4] - lap[3]) / 1000);
  if (!drew) delay(2);
}

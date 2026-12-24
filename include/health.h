// ================================================================================
// FIRMWARE - Runtime Health
// ================================================================================
// Heartbeat, heap reserve, network watchdog, nightly reboot
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         health.h
// Purpose:      The "keeps running for weeks" layer, ported from DPX_CYD_TEMP
//               (Govee dashboard) 1.7.2-1.7.4 after a run of field failures.
//               None of it is needed to light up the screen; all of it is
//               needed once a unit sits on a wall with BLE + Wi-Fi + TLS.
// Dependencies: Arduino-ESP32 2.x core only (WiFi, esp_wifi, esp_sleep).
//
// Wiring it into a project (main.cpp already does the first two):
//
//   setup():  healthBoot();                    // FIRST, before BLE/WiFi/TLS
//   loop():   healthUpdate(now, netConfigured, netOnline);
//
//   netConfigured: you have credentials and expect to be online.
//   netOnline:     you ARE online in the sense that matters -- STA up AND
//                  (if you use one) your MQTT/TLS session connected.
//                  WiFi.status() alone can read WL_CONNECTED on a radio that
//                  passes no packets (see the watchdog notes in health.cpp).
//
// Template default passes netConfigured=false, so the watchdog never fires
// until you hook a real network up.
//
// ================================================================================

#pragma once
#include <cstdint>
#include <cstddef>

// Call once, first thing in setup() after Serial.begin(). Logs the reset
// reason and, if HEAP_RESERVE_BYTES > 0, grabs the TLS heap reserve while
// the heap is still one big unfragmented block.
void healthBoot();

// Call every loop(). Runs the [ALIVE] heartbeat, the network watchdog and
// (if enabled) the nightly reboot. Cheap: each piece rate-limits itself.
void healthUpdate(uint32_t now, bool netConfigured, bool netOnline);

// Full status report on demand (template main.cpp binds it to 's' on serial).
void healthPrintStatus();

// One line of Wi-Fi details: RSSI, BSSID, channel, IP, gateway, DNS.
// Print it on connect, on disconnect, and before any network-related reset.
void healthLogWifi(const char *prefix);

// ─── Heap reserve ─────────────────────────────────────────────────────────────
// A TLS session (WiFiClientSecure / MQTTS / HTTPS) needs ~35 KB, much of it
// as large contiguous buffers. After a few hours of BLE + web traffic the
// heap may have 45 KB free but no single 20 KB block, and the handshake fails
// with a bare "connect failed". The pattern that fixed it in the field:
//
//   healthBoot()                  grabs the reserve while the heap is clean
//   healthReserveRelease()        right before tlsClient.connect()
//   connect fails?  healthReserveGrab()   hold the hole until the next try
//   session drops?  healthReserveGrab()   same
//
// Release it for any other one-shot TLS user too (an HTTPS GET), and never
// run two TLS clients at once on this chip -- there isn't room for two.
bool healthReserveGrab();       // true if held (or already held)
void healthReserveRelease();
bool healthReserveHeld();

// Shut the Wi-Fi driver down and reset through a 1 s deep sleep -- the
// closest software gets to pulling the USB cable. Use this, not
// ESP.restart(), when the network is what's broken. Never returns.
[[noreturn]] void healthDeepReset(const char *why);

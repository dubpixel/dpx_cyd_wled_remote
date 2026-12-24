// ================================================================================
// FIRMWARE - Runtime Health
// ================================================================================
// Heartbeat, heap reserve, network watchdog, nightly reboot
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         health.cpp
// Purpose:      See health.h. Every piece here exists because a real unit
//               (DPX_CYD_TEMP: NBC100, MOBIUS_ONE) died without it.
// Dependencies: Arduino-ESP32 2.x core (WiFi, esp_wifi, esp_sleep, time)
//
// ================================================================================

#include "health.h"
#include "config.h"
#include <Arduino.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <time.h>

static void *heapReserve = nullptr;

static unsigned long kb(size_t b) { return (unsigned long)(b / 1024); }

// ─── Heap reserve ───────────────────────────────────────────────────────────────

bool healthReserveGrab() {
  if (HEAP_RESERVE_BYTES == 0) return false;
  if (heapReserve) return true;
  // Only take it if it fits in ONE block -- a reserve that itself fragments
  // the heap defeats the purpose.
  if (ESP.getMaxAllocHeap() < HEAP_RESERVE_BYTES) {
    Serial.printf("[HEAP] reserve skipped: maxblk %luKB < %luKB\n",
      kb(ESP.getMaxAllocHeap()), kb(HEAP_RESERVE_BYTES));
    return false;
  }
  heapReserve = malloc(HEAP_RESERVE_BYTES);
  return heapReserve != nullptr;
}

void healthReserveRelease() {
  if (!heapReserve) return;
  free(heapReserve);
  heapReserve = nullptr;
}

bool healthReserveHeld() { return heapReserve != nullptr; }

// ─── Logging ────────────────────────────────────────────────────────────────────

void healthLogWifi(const char *prefix) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("%s wifi: not connected (status %d)\n", prefix, (int)WiFi.status());
    return;
  }
  Serial.printf("%s wifi: rssi %d dBm  bssid %s  ch %d  ip %s  gw %s  dns %s\n",
    prefix, WiFi.RSSI(), WiFi.BSSIDstr().c_str(), WiFi.channel(),
    WiFi.localIP().toString().c_str(), WiFi.gatewayIP().toString().c_str(),
    WiFi.dnsIP(0).toString().c_str());
}

static const char *resetReasonStr(esp_reset_reason_t r) {
  switch (r) {
    case ESP_RST_POWERON:   return "power-on";
    case ESP_RST_SW:        return "software (ESP.restart)";
    case ESP_RST_PANIC:     return "PANIC / exception";
    case ESP_RST_INT_WDT:   return "interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "task watchdog";
    case ESP_RST_WDT:       return "other watchdog";
    case ESP_RST_DEEPSLEEP: return "deep-sleep wake (healthDeepReset?)";
    case ESP_RST_BROWNOUT:  return "BROWNOUT -- check USB cable / supply";
    case ESP_RST_EXT:       return "external pin";
    default:                return "unknown";
  }
}

void healthPrintStatus() {
  const uint32_t s = millis() / 1000;
  Serial.printf("[STATUS] fw %s  up %lu:%02lu:%02lu  reset: %s\n", FW_VERSION,
    (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60),
    resetReasonStr(esp_reset_reason()));
  Serial.printf("[STATUS] heap %luKB  maxblk %luKB  min-ever %luKB  reserve %s\n",
    kb(ESP.getFreeHeap()), kb(ESP.getMaxAllocHeap()), kb(ESP.getMinFreeHeap()),
    heapReserve ? "held" : "free");
  healthLogWifi("[STATUS]");
}

// ─── Heartbeat ──────────────────────────────────────────────────────────────────
// One line every HEARTBEAT_MS. Two numbers matter:
//   heap    total free -- steadily falling = a leak
//   maxblk  largest single allocation that would still succeed -- falling
//           while heap holds steady = FRAGMENTATION, not a leak. This is the
//           one that predicts a TLS connect failure or a bad_alloc abort.
// Logging only free heap hid fragmentation on DPX_CYD_TEMP for weeks.
static void heartbeat(uint32_t now) {
  static uint32_t last = 0;
  if (now - last < HEARTBEAT_MS) return;
  last = now;
  const uint32_t s = now / 1000;
  char net[48] = "wifi off";
  if (WiFi.status() == WL_CONNECTED)
    snprintf(net, sizeof net, "rssi %d ch %d", WiFi.RSSI(), WiFi.channel());
  Serial.printf("[ALIVE] up %lu:%02lu:%02lu  heap %luKB maxblk %luKB min %luKB  %s\n",
    (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60),
    kb(ESP.getFreeHeap()), kb(ESP.getMaxAllocHeap()), kb(ESP.getMinFreeHeap()), net);
}

// ─── Network watchdog + deep reset ──────────────────────────────────────────────
// Field history (DPX_CYD_TEMP, 2026-12-08): MOBIUS_ONE stayed associated to
// the AP but passed no traffic -- no ARP, every DNS lookup failed. A watchdog
// doing ESP.restart() brought it back up in exactly the same state: a
// software restart does not reset the radio/PHY. Because that watchdog only
// armed after a first successful connection, the unit then sat dark for 7 h.
// A USB power cycle fixed it instantly. Hence:
//   - reset via esp_wifi_stop/deinit + 1 s deep sleep (RF + digital domains
//     power down, wake is a full boot) -- not ESP.restart();
//   - armed from boot: if the unit has never been online since boot and a
//     network is configured, reset after NET_WATCHDOG_BOOT_MS;
//   - "online" is decided by the caller and should include your app-level
//     session (MQTT), because WiFi.status() lies on a wedged radio.
void healthDeepReset(const char *why) {
  Serial.printf("\n[WDOG] %s -- deep reset (heap %luKB, maxblk %luKB)\n",
    why, kb(ESP.getFreeHeap()), kb(ESP.getMaxAllocHeap()));
  healthLogWifi("[WDOG]");
  Serial.flush();
  WiFi.disconnect(true, false);
  esp_wifi_stop();
  esp_wifi_deinit();
  // BT is left for deep sleep to power down: tearing the controller out from
  // under a running NimBLE host risks a panic, which would take the shallow
  // restart path this function exists to avoid.
  delay(100);
  esp_sleep_enable_timer_wakeup(1000000ULL);   // 1 s
  esp_deep_sleep_start();
  while (true) { }
}

static void netWatchdog(uint32_t now, bool configured, bool online) {
  static bool     everOnline   = false;
  static uint32_t lastOnlineMs = 0;

  if (online) { everOnline = true; lastOnlineMs = now; return; }
  if (!configured) return;   // AP-only / setup mode: never interrupt a user

  if (everOnline) {
    if (now - lastOnlineMs >= NET_WATCHDOG_MS) {
      char why[64];
      snprintf(why, sizeof why, "offline %lus after being online",
        (unsigned long)((now - lastOnlineMs) / 1000));
      healthDeepReset(why);
    }
  } else if (now >= NET_WATCHDOG_BOOT_MS) {
    healthDeepReset("never got online since boot");
  }
}

// ─── Nightly reboot (optional) ──────────────────────────────────────────────────
// Backstop against slow fragmentation on a unit that runs for weeks. Off by
// default (NIGHTLY_REBOOT_HOUR = -1). Local time comes from NTP, started the
// first time STA is up. Never within NIGHTLY_REBOOT_MIN_UP_MS of boot (so a
// reboot at 04:01 can't loop); with no NTP time, falls back to an uptime limit.
static void nightlyReboot(uint32_t now) {
  if (NIGHTLY_REBOOT_HOUR < 0) return;
  static bool ntpStarted = false;
  if (!ntpStarted && WiFi.status() == WL_CONNECTED) {
    configTzTime(NIGHTLY_REBOOT_TZ, "pool.ntp.org", "time.google.com");
    ntpStarted = true;
    Serial.println("[TIME] NTP started");
  }
  static uint32_t lastCheck = 0;
  if (now - lastCheck < 30000) return;
  lastCheck = now;
  if (now < NIGHTLY_REBOOT_MIN_UP_MS) return;

  struct tm lt;
  const bool haveTime = getLocalTime(&lt, 0);
  const bool due = haveTime ? (lt.tm_hour == NIGHTLY_REBOOT_HOUR && lt.tm_min < 5)
                            : (now >= NIGHTLY_REBOOT_FALLBACK_MS);
  if (!due) return;
  Serial.printf("\n[REBOOT] nightly (%s) -- heap %luKB maxblk %luKB\n\n",
    haveTime ? "scheduled" : "uptime fallback, no NTP",
    kb(ESP.getFreeHeap()), kb(ESP.getMaxAllocHeap()));
  Serial.flush();
  delay(100);
  ESP.restart();
}

// ─── Public ─────────────────────────────────────────────────────────────────────

void healthBoot() {
  Serial.printf("[HEALTH] reset reason: %s\n", resetReasonStr(esp_reset_reason()));
  if (healthReserveGrab())
    Serial.printf("[HEALTH] heap reserve %luKB held\n", kb(HEAP_RESERVE_BYTES));
  Serial.printf("[HEALTH] heap %luKB maxblk %luKB\n", kb(ESP.getFreeHeap()), kb(ESP.getMaxAllocHeap()));
}

void healthUpdate(uint32_t now, bool netConfigured, bool netOnline) {
  heartbeat(now);
  netWatchdog(now, netConfigured, netOnline);
  nightlyReboot(now);
}

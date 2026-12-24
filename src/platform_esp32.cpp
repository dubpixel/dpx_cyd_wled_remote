// ================================================================================
// FIRMWARE - Platform layer (ESP32)
// ================================================================================
// What lib/core needs from the hardware: clock, NVS, Wi-Fi, mDNS, lights, sound
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         platform_esp32.cpp
// Purpose:      Implements lib/core/src/platform.h on a CYD. The simulator's version
//               is sim/platform section of sim/main.cpp.
// Dependencies: Arduino-ESP32 2.x (WiFi, Preferences, mdns), display.cpp, config.h
//
// ================================================================================
#include <Arduino.h>
#include <Preferences.h>
#include <WiFi.h>
#include <esp_wifi.h>
#include <mdns.h>
#include <stdarg.h>
#include <algorithm>
#include "config.h"
#include "display.h"
#include "health.h"
#include "platform.h"
#include "sound.h"

// LEDC timers are shared by channel pairs: 0 backlight, 2-3-1 rear LED (all 5 kHz),
// 4 speaker (its own timer, because tone changes the frequency).
enum { CH_BL = 0, CH_G = 1, CH_R = 2, CH_B = 3, CH_SPK = 4 };

static volatile bool joinFailed = false;
static bool joining = false, haveSsid = false;
static uint32_t triedAt = 0;

namespace plat {

uint32_t ms() { return millis(); }
void log(const char *f, ...) { char b[200]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); Serial.println(b); }

// ─── Settings ───────────────────────────────────────────────────────────────────
static Preferences nvs;
static bool nvsOpen() { static bool up = nvs.begin("wledremote", false); return up; }
std::string kvGet(const char *k) { if (!nvsOpen() || !nvs.isKey(k)) return ""; return std::string(nvs.getString(k).c_str()); }
void kvSet(const char *k, const std::string &v) {
  if (!nvsOpen() || (nvs.isKey(k) && kvGet(k) == v)) return;    // unchanged: spare the flash
  if (!nvs.putString(k, v.c_str()) && !v.empty()) log("[NVS] could not save %s", k);
}

// ─── Wi-Fi ──────────────────────────────────────────────────────────────────────
#ifndef NO_RADIO
static void onWifi(WiFiEvent_t e, WiFiEventInfo_t i) {
  if (e == ARDUINO_EVENT_WIFI_STA_GOT_IP) { joinFailed = false; joining = false; healthLogWifi("[WIFI] up,"); }
  else if (e == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
    const int r = i.wifi_sta_disconnected.reason;
    Serial.printf("[WIFI] lost, reason %d\n", r);
    // Handshake/auth failures while joining mean a bad password; "no AP" may just be range.
    if (r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_HANDSHAKE_TIMEOUT || r == WIFI_REASON_NO_AP_FOUND) joinFailed = true;
  }
}
static void radioOn() {
  static bool done = false; if (done) return; done = true;
  WiFi.persistent(false);                           // we keep credentials in our own NVS keys
  WiFi.onEvent(onWifi); WiFi.mode(WIFI_STA); WiFi.setHostname("dpx-wled-remote");
  WiFi.setSleep(false);                             // modem sleep adds ~100 ms to every slider move
  WiFi.setAutoReconnect(true);
}
WifiState wifiState() {
  if (WiFi.status() == WL_CONNECTED) return WIFI_UP;
  return joinFailed ? WIFI_FAILED : joining || haveSsid ? WIFI_JOINING : WIFI_OFF;
}
void wifiJoin(const std::string &s, const std::string &p) {
  radioOn(); joinFailed = false; joining = true; haveSsid = !s.empty(); triedAt = millis();
  WiFi.disconnect(false, false); WiFi.begin(s.c_str(), p.empty() ? nullptr : p.c_str());
}
static bool pausedJoin = false, scanning = false;
static uint32_t scanAt = 0;                         // when the running scan began
static const uint32_t SCAN_TIMEOUT_MS = 15000;      // a scan takes 2-4 s; never leave the screen waiting longer
void wifiKeepTrying() {                             // the core's auto-reconnect gives up on some reasons
  if (!haveSsid || scanning || WiFi.status() == WL_CONNECTED || millis() - triedAt < 20000) return;
  triedAt = millis(); Serial.println("[WIFI] retrying"); WiFi.reconnect();
}
void wifiScanStart() {
  radioOn();
  // The driver refuses to scan while it's busy (re)connecting, so stop that first.
  if (WiFi.status() != WL_CONNECTED) { WiFi.setAutoReconnect(false); WiFi.disconnect(false, false); joining = false; pausedJoin = true; delay(50); }
  scanning = true; scanAt = millis(); WiFi.scanDelete();
  const int r = WiFi.scanNetworks(true);
  Serial.printf("[WIFI] scan start (status %d, returned %d, %u ms in setup)\n", (int)WiFi.status(), r, (unsigned)(millis() - scanAt));
}
static bool scanFailed = false;   // last finished scan failed (WIFI_SCAN_FAILED, e.g. while joined) or timed out
bool wifiScanFailed() { return scanFailed; }
bool wifiScanDone(std::vector<Ap> &out) {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING && millis() - scanAt > SCAN_TIMEOUT_MS) { Serial.println("[WIFI] scan timed out"); n = 0; scanFailed = true; }
  else if (n == WIFI_SCAN_RUNNING) return false;
  else { Serial.printf("[WIFI] scan done: %d networks in %u ms\n", n, (unsigned)(millis() - scanAt)); scanFailed = n < 0; if (n < 0) n = 0; }
  for (int i = 0; i < n; i++) {
    Serial.printf("[WIFI]   ap '%s' rssi %d ch %d enc %d\n", WiFi.SSID(i).c_str(), (int)WiFi.RSSI(i), (int)WiFi.channel(i), (int)WiFi.encryptionType(i));   // what the radio really hears
    Ap a = {std::string(WiFi.SSID(i).c_str()), WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN};
    bool dup = a.ssid.empty();
    for (auto &o : out) if (o.ssid == a.ssid) { dup = true; if (a.rssi > o.rssi) o.rssi = a.rssi; }   // mesh: one row per name
    if (!dup) out.push_back(a);
  }
  std::sort(out.begin(), out.end(), [](const Ap &a, const Ap &b) { return a.rssi > b.rssi; });
  if (out.size() > 24) out.resize(24);
  WiFi.scanDelete(); scanning = false;
  if (pausedJoin) { pausedJoin = false; WiFi.setAutoReconnect(true); const std::string s = kvGet("ssid"); if (!s.empty()) wifiJoin(s, kvGet("pass")); }
  return true;
}
std::string localIp() { return WiFi.status() == WL_CONNECTED ? std::string(WiFi.localIP().toString().c_str()) : ""; }

// ─── mDNS ───────────────────────────────────────────────────────────────────────
static mdns_search_once_t *query = nullptr;
void mdnsStart() {
  static bool up = mdns_init() == ESP_OK;
  if (up && !query) query = mdns_query_async_new(nullptr, "_wled", "_tcp", MDNS_TYPE_PTR, 3000, 24, nullptr);
}
bool mdnsPoll(std::vector<Found> &out) {
  if (!query) return false;
  mdns_result_t *res = nullptr;
  if (!mdns_query_async_get_results(query, 0, &res)) return true;
  for (mdns_result_t *r = res; r; r = r->next) {
    Found f; f.port = r->port ? r->port : 80;
    for (mdns_ip_addr_t *a = r->addr; a; a = a->next) if (a->addr.type == ESP_IPADDR_TYPE_V4) { char b[16]; snprintf(b, sizeof b, IPSTR, IP2STR(&a->addr.u_addr.ip4)); f.ip = b; break; }
    if (r->instance_name) f.name = r->instance_name;
    for (size_t i = 0; i < r->txt_count; i++) if (!strcmp(r->txt[i].key, "mac") && r->txt[i].value) f.mac = r->txt[i].value;
    if (!f.ip.empty()) out.push_back(f);
  }
  if (res) mdns_query_results_free(res);
  mdns_query_async_delete(query); query = nullptr;
  return false;
}
#else   // QEMU: no radio to talk to
WifiState wifiState() { return WIFI_OFF; }
void wifiJoin(const std::string &, const std::string &) {}
void wifiScanStart() {}
bool wifiScanFailed() { return false; }
bool wifiScanDone(std::vector<Ap> &o) { o.push_back({"QEMU has no radio", -50, true}); return true; }
std::string localIp() { return ""; }
void mdnsStart() {}
void wifiKeepTrying() {}
bool mdnsPoll(std::vector<Found> &) { return false; }
#endif

// ─── Outputs ────────────────────────────────────────────────────────────────────
void backlight(int v) {                             // eased, so ambient mode fades in
  static int cur = -1; if (cur < 0) cur = 0;
  if (cur != v) { const int d = v - cur; cur += abs(d) < 6 ? d : d / 5; displaySetBrightness(cur); }
}
void rearLed(uint32_t c) {
  static bool init = false; static uint32_t last = 1;
  if (!init) {
    init = true; const uint8_t pins[3] = {LED_R_PIN, LED_G_PIN, LED_B_PIN}, ch[3] = {CH_R, CH_G, CH_B};
    for (int i = 0; i < 3; i++) { ledcSetup(ch[i], 5000, 8); ledcAttachPin(pins[i], ch[i]); }
  }
  if (c == last) return; last = c;
  auto g = [](int v) { return 255 - v * v / 255; };  // active LOW; squared = rough gamma
  ledcWrite(CH_R, g(c >> 16 & 255)); ledcWrite(CH_G, g(c >> 8 & 255)); ledcWrite(CH_B, g(c & 255));
}

// ─── Speaker ────────────────────────────────────────────────────────────────────
// One task owns GPIO 26: tap clicks, jingles (PWM) and the fart (DAC) all go through
// its queue. On its own task a tune keeps time while the main loop repaints or waits
// on the network, and the fart, which has to feed the DAC by hand, freezes nothing.
struct SndCmd { char what; uint8_t v; };           // 'p'lay, 'c'lick ms, 'v'olume
static QueueHandle_t sndQ; static volatile uint8_t sndNow = SND_NONE;

static void spkTone(uint16_t hz, uint8_t duty) {
  static uint16_t tuned = 0;
  if (hz) { if (hz != tuned) { ledcSetup(CH_SPK, hz, 8); tuned = hz; } ledcAttachPin(SPEAKER_PIN, CH_SPK); }
  ledcWrite(CH_SPK, hz ? duty : 0);
}
// The amp hums on a floating or PWM'd pin: park it LOW whenever it's silent.
static void spkOff() { ledcWrite(CH_SPK, 0); ledcDetachPin(SPEAKER_PIN); pinMode(SPEAKER_PIN, OUTPUT); digitalWrite(SPEAKER_PIN, LOW); }

static void playFart(int &vol) {
  Fart f(esp_random()); uint8_t v; SndCmd c; uint32_t next = micros(); int n = 0;
  while (f.next(v, vol)) {
    dacWrite(SPEAKER_PIN, v);
    if (++n % 64 == 0 && xQueuePeek(sndQ, &c, 0) == pdTRUE) {
      if (c.what == 'p') break;                     // stop, or something else to play
      xQueueReceive(sndQ, &c, 0); if (c.what == 'v') vol = c.v;
    }
    next += 1000000 / Fart::RATE; while ((int32_t)(micros() - next) < 0) {}
  }
  for (int i = v; i >= 0; i -= 4) { dacWrite(SPEAKER_PIN, i); delayMicroseconds(250); }   // no click at the end
  dacDisable(SPEAKER_PIN); spkOff();
  vTaskDelay(2);                                    // busy-waited all along: let the idle task feed its watchdog
}
static void soundTask(void *) {
  SoundPlayer p; int vol = 3; SndCmd c; uint16_t last = 0; bool sounding = false;
  for (;;) {
    if (xQueueReceive(sndQ, &c, sounding ? 1 : portMAX_DELAY) == pdTRUE) {
      if (c.what == 'v') { vol = c.v; if (sounding) spkTone(last, VOL_DUTY[vol]); }
      else if (c.what == 'c') { if (!sounding) { spkTone(2400, VOL_DUTY[vol] > 64 ? VOL_DUTY[vol] : 64); vTaskDelay(c.v); spkOff(); } }   // click at the current step's duty, never under 64: it must stay audible at the quiet steps
      else {
        p.stop(); if (sounding) spkOff(); sounding = false; last = 0;
        if (c.v == SND_FART) { playFart(vol); if (!uxQueueMessagesWaiting(sndQ)) sndNow = SND_NONE; }
        else if (c.v) { p.start((SoundId)c.v, millis()); sounding = true; }
      }
    }
    if (!sounding) continue;
    const uint16_t hz = p.at(millis());
    if (hz != last) spkTone(last = hz, VOL_DUTY[vol]);
    if (!p.playing()) { spkOff(); sounding = false; if (!uxQueueMessagesWaiting(sndQ)) sndNow = SND_NONE; }
  }
}
static void sndSend(char what, uint8_t v) {
  if (!sndQ) { sndQ = xQueueCreate(8, sizeof(SndCmd)); xTaskCreatePinnedToCore(soundTask, "sound", 3072, nullptr, 2, nullptr, 0); }
  SndCmd c = {what, v}; xQueueSend(sndQ, &c, what == 'p' ? pdMS_TO_TICKS(20) : 0);
}
void sound(SoundId id) { sndNow = id; sndSend('p', id); }
SoundId soundPlaying() { return (SoundId)sndNow; }
void soundVolume(int v) { sndSend('v', v & 3); }
void click(bool strong) {
  if (sndNow) return;
  const std::string s = kvGet("settings"); int a, b, c, d = 0; sscanf(s.c_str(), "%d,%d,%d,%d", &a, &b, &c, &d);
  if (d || strong) sndSend('c', strong ? 14 : 6);   // ms; short enough to stay a click, long enough for the small speaker to move
}
int ambient() {
  // CYD LDR: higher reading = darker, and boards differ a lot, so track the range seen.
  static uint32_t at = 0; static int v = -1, lo = 4095, hi = 0;
  if (v >= 0 && millis() - at < 500) return v;
  at = millis(); const int r = analogRead(LDR_PIN); lo = min(lo, r); hi = max(hi, r);
  v = hi - lo < 150 ? 255 : 255 - (r - lo) * 255 / (hi - lo);
  return v;
}
void flip(bool f) { displayFlip(f); }
void calibration(const std::string &v) { displayCalibration(v); }
bool rawTouch(int &x, int &y) { return displayTouchRaw(x, y); }
void screenTest() { displayDiagnostic(); }
void restart() { ESP.restart(); }
}

void platformUpdate() {
  plat::wifiKeepTrying();
}

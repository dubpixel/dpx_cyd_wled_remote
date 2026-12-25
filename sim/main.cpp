// ================================================================================
// SIMULATOR - Desktop host for the portable firmware
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         sim/main.cpp
// Purpose:      Runs lib/core unmodified on Linux/macOS: real renderer, real UI, real
//               sockets. Speaks the same console protocol as the device, on stdio.
// Usage:        make -C sim && python3 tools/cyd.py --sim state shot:home.png
//   SIM_KV=dir      settings folder (default: in memory, i.e. a factory-fresh unit)
//   SIM_SCAN_FAIL=1 Wi-Fi scans end with a failure and no networks
//   SIM_WIFI=up     pretend Wi-Fi is already connected
//   SIM_MDNS=ip,name,mac;...   what mDNS "finds"
// ================================================================================
#include "../lib/core/src/console.h"
#include <chrono>
#include <map>
#include <poll.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static std::map<std::string, std::string> kv; static plat::WifiState wifi = plat::WIFI_OFF; static uint32_t joinAt, scanAt; static bool good, rawDown; static int rawX, rawY;
static const char *env(const char *k) { const char *v = getenv(k); return v ? v : ""; }

namespace plat {
uint32_t ms() { using namespace std::chrono; static auto t0 = steady_clock::now(); return duration_cast<milliseconds>(steady_clock::now() - t0).count() + 1; }
void log(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); printf("\n"); fflush(stdout); }
std::string kvGet(const char *k) {
  if (!*env("SIM_KV")) return kv[k];
  std::string r; if (FILE *f = fopen((std::string(env("SIM_KV")) + "/" + k).c_str(), "rb")) { char b[512]; size_t n; while ((n = fread(b, 1, sizeof b, f))) r.append(b, n); fclose(f); } return r;
}
void kvSet(const char *k, const std::string &v) {
  kv[k] = v; if (!*env("SIM_KV")) return;
  mkdir(env("SIM_KV"), 0755); if (FILE *f = fopen((std::string(env("SIM_KV")) + "/" + k).c_str(), "wb")) { fwrite(v.data(), 1, v.size(), f); fclose(f); }
}
WifiState wifiState() { if (wifi == WIFI_JOINING && ms() - joinAt > 600) wifi = good ? WIFI_UP : WIFI_FAILED; return wifi; }
void wifiJoin(const std::string &s, const std::string &p) { wifi = WIFI_JOINING; joinAt = ms(); good = s != "Studio 5G" || p == "Blink-182!"; }
void wifiScanStart() { scanAt = ms(); }
bool wifiScanFailed() { return *env("SIM_SCAN_FAIL") != 0; }   // SIM_SCAN_FAIL=1: scans finish with no results and report failure

bool wifiScanDone(std::vector<Ap> &o) {
  if (ms() - scanAt < 500) return false;
  if (*env("SIM_SCAN_FAIL")) { o.clear(); return true; }
  Ap a[] = {{"Studio 5G", -48, true}, {"Shop floor", -63, true}, {"Guest", -71, false}, {"FBI Surveillance Van 7", -84, true}}; o.assign(a, a + 4); return true;
}
std::string localIp() { return wifi == WIFI_UP ? "127.0.0.1" : ""; }
static uint32_t mdnsAt;
void mdnsStart() { mdnsAt = ms(); }
bool mdnsPoll(std::vector<Found> &o) {
  if (ms() - mdnsAt < 700) return true;
  std::string s = env("SIM_MDNS");
  while (!s.empty()) { size_t e = s.find(';'); std::string l = s.substr(0, e); s = e == std::string::npos ? "" : s.substr(e + 1);
    size_t a = l.find(','), b = l.find(',', a + 1); Found f = {l.substr(0, a), l.substr(a + 1, b - a - 1), l.substr(b + 1), 80}; o.push_back(f); }
  return false;
}
void backlight(int) {} void rearLed(uint32_t) {} void click(bool) {}
static SoundPlayer player; static uint32_t fartEnd;
void sound(SoundId id) { fartEnd = 0; player.stop(); if (id == SND_FART) fartEnd = ms() + 1200; else if (id) player.start(id, ms()); }
SoundId soundPlaying() { if (fartEnd && ms() < fartEnd) return SND_FART; player.at(ms()); return player.playing(); }
void soundVolume(int) {}
 int ambient() { return -1; } void flip(bool) {} void calibration(const std::string &) {}
bool rawTouch(int &x, int &y) { x = 400 + rawX * 10; y = 600 + rawY * 11; return rawDown; }   // unmirrored: the real digitiser never flips, whatever the picture does void screenTest() {} void restart() { exit(0); }
void screenTest() {}                              // quadrant test: only means something on glass
}

static void out(const char *s, size_t n) { fwrite(s, 1, n, stdout); fflush(stdout); }

int main() {
  if (!strcmp(env("SIM_WIFI"), "up")) { kv["ssid"] = "Studio 5G"; kv["pass"] = "Blink-182!"; if (*env("SIM_KV")) { plat::kvSet("ssid", kv["ssid"]); plat::kvSet("pass", kv["pass"]); } }
  static App app; static Ui ui(app); static Console con(app, ui, out); static uint16_t buf[Ui::STRIP_PX], panel[UI_W * UI_H];
  app.begin(); ui.begin(); std::string in; uint64_t drawn = 0; bool wasDown = false;
  for (;;) {
    pollfd p = {0, POLLIN, 0};
    if (::poll(&p, 1, 5) > 0) { char b[512]; ssize_t n = read(0, b, sizeof b); if (n <= 0) return 0; in.append(b, n); }
    app.tick();
    bool d = false; int x = 0, y = 0; if (con.gesture(d, x, y)) { ui.touch(d, x, y); wasDown = d; rawDown = d; rawX = x; rawY = y; } else if (wasDown) { ui.touch(false, 0, 0); wasDown = false; }
    ui.tick();
    Rect r; while (ui.nextStrip(r)) { Gfx g(buf, r); ui.draw(g); for (int j = 0; j < r.h; j++) memcpy(panel + (r.y + j) * UI_W + r.x, buf + j * r.w, r.w * 2); drawn += r.w * r.h; }
    size_t e = in.find('\n');
    if (e != std::string::npos) { std::string l = in.substr(0, e); in.erase(0, e + 1); char ex[64]; snprintf(ex, sizeof ex, ",\"drawn\":%llu", (unsigned long long)drawn); con.setExtra(ex);
      if (l == "panel") {
        // What actually reached the "glass" through dirty rectangles, versus a clean
        // redraw: any difference outside the animated area is a missed invalidate.
        static uint16_t full[UI_W * UI_H]; Gfx g(full, Rect(0, 0, UI_W, UI_H)); ui.draw(g); int bad = 0; for (int i = 0; i < UI_W * UI_H; i++) bad += full[i] != panel[i];
        printf("PANEL %d\n", bad); fflush(stdout);
      } else if (!con.line(l)) { printf("?\n"); fflush(stdout); } }
  }
}

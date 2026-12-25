// File: console.cpp -- see console.h. PROJECT: dpx_cyd_wled_remote
#include "console.h"
#include <stdio.h>
#include <stdlib.h>

static std::string esc(const char *s) { std::string o; for (; *s; s++) { if (*s == '"' || *s == '\\') o += '\\'; if ((uint8_t)*s >= 32) o += *s; } return o; }

void Console::state() {
  const Model &m = app_.model; const Seg &s = m.cur(); char b[460];
  snprintf(b, sizeof b, "\"screen\":\"%s\",\"online\":%s,\"wifi\":%d,\"on\":%s,\"bri\":%d,\"fx\":%d,\"pal\":%d,\"sx\":%d,\"ix\":%d,\"ps\":%d,"
    "\"nseg\":%d,\"seg\":%d,\"col\":[%d,%d,%d,%d],\"nl\":%s,\"effects\":%d,\"palettes\":%d,\"presets\":%d,\"palLoaded\":%d,\"lights\":%d,\"leds\":%d,\"live\":%u,\"busy\":%u,\"band\":%u",
    Ui::screenName(ui_.screen()), app_.online() ? "true" : "false", (int)plat::wifiState(), m.st.on ? "true" : "false", m.st.bri, s.fx, s.pal, s.sx, s.ix, m.st.ps,
    m.st.nseg, m.allSelected() && m.st.nseg > 1 ? -1 : s.id, s.col[0][0], s.col[0][1], s.col[0][2], s.col[0][3], m.st.nl ? "true" : "false",
    m.effects.size(), m.palettes.size(), (int)m.presets.size(), (int)m.palKind.size(), (int)app_.devices.size(), m.info.leds, (unsigned)m.liveSeq, (unsigned)app_.assetsPending(), (unsigned)ui_.bandPaints());
  put(std::string("STATE {") + b + ",\"host\":\"" + esc(app_.current.c_str()) + "\",\"name\":\"" + esc(app_.currentName()) + "\",\"effect\":\"" + esc(m.effects[s.fx]) +
      "\",\"toast\":\"" + esc(app_.toast.c_str()) + "\",\"sound\":\"" + soundName(plat::soundPlaying()) + "\"" + extra_ + "}\n");
}

void Console::shot() {
  // Re-render instead of reading the panel back: many CYD panels can't be read.
  static uint16_t buf[UI_W * 8];                   // own small buffer; the big one may be mid-push
  static const char A[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  put("SHOT 320 240\n");
  std::string bin, l;
  for (int y = 0; y < UI_H; y += 8) {
    Gfx g(buf, Rect(0, y, UI_W, 8)); ui_.draw(g); bin.clear(); l.clear();
    for (int i = 0; i < UI_W * 8;) { int n = 1; while (i + n < UI_W * 8 && n < 255 && buf[i + n] == buf[i]) n++; bin += (char)n; bin += (char)(buf[i] >> 8); bin += (char)(buf[i] & 255); i += n; }
    for (size_t i = 0; i < bin.size(); i += 3) {   // always a multiple of 3: no padding
      uint32_t v = (uint8_t)bin[i] << 16 | (uint8_t)bin[i + 1] << 8 | (uint8_t)bin[i + 2];
      l += A[v >> 18]; l += A[v >> 12 & 63]; l += A[v >> 6 & 63]; l += A[v & 63];
    }
    put("S " + l + "\n");
  }
  put("SHOT END\n");
}

bool Console::line(const std::string &l) {
  if (l == "state") { state(); return true; }
  if (l == "shot") { shot(); return true; }
  if (l == "help") { put("state | shot | tap X Y | drag X1 Y1 X2 Y2 MS | wifi SSID<tab>PASS | light IP | sound NAME | cal [reset] | s (health)\n"); return true; }
  // The stored touch calibration ("" = defaults); `cal reset` forgets it (a bad one can make taps unusable).
  if (l == "cal") { put("CAL \"" + plat::kvGet("cal") + "\"\n"); return true; }
  if (l == "cal reset") { plat::kvSet("cal", ""); plat::calibration(""); put("OK\n"); return true; }
  int a, b, c, d, e;
  if (sscanf(l.c_str(), "tap %d %d", &a, &b) == 2) { kind_ = 1; a_[0] = a_[2] = a; a_[1] = a_[3] = b; ms_ = 80; t0_ = plat::ms(); seen_ = false; put("OK\n"); return true; }
  if (sscanf(l.c_str(), "drag %d %d %d %d %d", &a, &b, &c, &d, &e) == 5) { kind_ = 2; a_[0] = a; a_[1] = b; a_[2] = c; a_[3] = d; ms_ = e > 20 ? e : 20; t0_ = plat::ms(); seen_ = false; put("OK\n"); return true; }
  if (!l.compare(0, 5, "wifi ")) { size_t t = l.find('\t'); app_.joinWifi(l.substr(5, t == std::string::npos ? t : t - 5), t == std::string::npos ? "" : l.substr(t + 1)); put("OK\n"); return true; }
  if (!l.compare(0, 6, "sound ")) { plat::sound(soundByName(l.c_str() + 6)); put("OK\n"); return true; }
  if (!l.compare(0, 6, "light ")) { app_.addManual(l.substr(6)); put("OK\n"); return true; }
  return false;
}

bool Console::gesture(bool &down, int &x, int &y) {
  if (!kind_) return false;
  uint32_t t = plat::ms() - t0_;
  // Slow frame? Still deliver the press before the release.
  if (t >= ms_ && seen_) { kind_ = 0; down = false; x = a_[2]; y = a_[3]; return true; }
  // Arrive a little early and rest there: the last sample must be the destination.
  if (t > ms_) t = ms_;
  int f = (int)(t * 1150 / ms_); if (f > 1000) f = 1000;
  seen_ = true; down = true; x = a_[0] + (a_[2] - a_[0]) * f / 1000; y = a_[1] + (a_[3] - a_[1]) * f / 1000;
  return true;
}

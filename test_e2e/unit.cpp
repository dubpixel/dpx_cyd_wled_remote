// ================================================================================
// TEST - Unit tests for the portable core (make -C sim test)
// ================================================================================
// PROJECT: dpx_cyd_wled_remote   File: test_e2e/unit.cpp
// ================================================================================
#include "model.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "net.h"
#include "platform.h"
#include "app.h"
#include "ui.h"
#include "touchcal.h"
#include <stdarg.h>
namespace plat { static uint32_t nowMs = 1; static WifiState wifiNow = WIFI_OFF; static int scanLeft = -1, scanStarts = 0; static bool scanFail = false;   // knobs for the Wi-Fi screen test
uint32_t ms() { return nowMs; } void log(const char *, ...) {} std::string kvGet(const char *) { return ""; } void kvSet(const char *, const std::string &) {}
WifiState wifiState() { return wifiNow; } void wifiJoin(const std::string &, const std::string &) {}
void wifiScanStart() { scanLeft = 3; scanStarts++; }                  // results arrive on the 4th poll
bool wifiScanFailed() { return scanFail; }
bool wifiScanDone(std::vector<Ap> &o) { if (scanLeft < 0 || scanLeft-- > 0) return false; scanLeft = -1; o.clear(); if (!scanFail) { Ap a[] = {{"Studio 5G", -48, true}, {"Guest", -71, false}}; o.assign(a, a + 2); } return true; }
std::string localIp() { return ""; } void mdnsStart() {} bool mdnsPoll(std::vector<Found> &) { return false; } void backlight(int) {} void rearLed(uint32_t) {} void click(bool) {} void sound(SoundId) {} SoundId soundPlaying() { return SND_NONE; } void soundVolume(int) {}
int ambient() { return -1; } void flip(bool) {} void calibration(const std::string &) {} bool rawTouch(int &, int &) { return false; } void screenTest() {} void restart() {} }

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define EQ(a, b) do { checks++; std::string x_(a), y_(b); if (x_ != y_) { fails++; printf("FAIL %s:%d\n   got %s\n  want %s\n", __FILE__, __LINE__, x_.c_str(), y_.c_str()); } } while (0)

struct Dump : JsonSax { std::string o;
  void value(Type t, const char *s, long n) { char b[24]; for (int i = 0; i < depth(); i++) { o += '/'; if (*key(i)) o += key(i); else { snprintf(b, sizeof b, "%d", index(i)); o += b; } } o += '='; if (t == NUM) { snprintf(b, sizeof b, "%ld", n); o += b; } else o += s; o += ' '; } };
static std::string dump(const std::string &j, bool *ok = 0) { Dump d; bool r = d.feed(j.data(), j.size()) && d.done(); if (ok) *ok = r; return d.o; }
static bool valid(const char *j) { bool ok; dump(j, &ok); return ok; }

static std::string STATE(const char *segs, const char *extra = "") {
  return std::string("{\"state\":{\"on\":true,\"bri\":100,\"ps\":-1,\"pl\":-1,\"nl\":{\"on\":false,\"dur\":60},\"mainseg\":0,\"seg\":[") + segs + "]},\"info\":{\"name\":\"T\",\"leds\":{\"count\":30,\"lc\":1,\"seglc\":[1,1]}" + extra + "}}"; }
static const char *S0 = "{\"id\":0,\"on\":true,\"bri\":255,\"sel\":true,\"fx\":5,\"pal\":3,\"sx\":10,\"ix\":20,\"c1\":1,\"c2\":2,\"c3\":3,\"col\":[[1,2,3],[4,5,6],[7,8,9]]}";
static const char *S1 = "{\"id\":4,\"on\":true,\"bri\":255,\"sel\":false,\"fx\":6,\"pal\":7,\"sx\":30,\"ix\":40,\"col\":[[9,9,9],[0,0,0],[0,0,0]]}";
static void feed(Model &m, const std::string &j, uint32_t t) { m.onMessage(j.data(), j.size(), t); }

static void json() {
  EQ(dump("{\"a\":[1,-2.5,{\"b\":null}],\"c\":true}"), "/a/0=1 /a/1=-2 /a/2/b=null /c=true ");
  EQ(dump("[\"\\u00e9\\ud83c\\udf89\\n\\\"\\\\\"]"), "/0=\xC3\xA9\xF0\x9F\x8E\x89\n\"\\ ");
  EQ(dump("[[],{},[[]],\"\"]"), "/3= ");
  CHECK(valid(" [1 , 2 ] ")); CHECK(!valid("[1,]")); CHECK(!valid("{\"a\"}")); CHECK(!valid("[1")); CHECK(!valid("{,}")); CHECK(!valid("[1]x")); CHECK(!valid("[tru]")); CHECK(!valid("[\"\\x\"]"));
  std::string deep(40, '['); CHECK(!valid(deep.c_str()));
  // any split of the input must give the same answer
  std::string j = STATE(S0); std::string want = dump(j);
  for (size_t k = 1; k < j.size(); k++) { Dump d; d.feed(j.data(), k); d.feed(j.data() + k, j.size() - k); if (!d.done() || d.o != want) { CHECK(!"split"); break; } }
  std::string big = "[\"" + std::string(5000, 'x') + "\",7]"; CHECK(valid(big.c_str()));
  srand(7);                                         // garbage must never crash (run under ASan too)
  for (int i = 0; i < 60000; i++) { std::string f = j; for (int k = rand() % 6; k >= 0; k--) { size_t p = rand() % f.size(); if (rand() & 1) f[p] = rand(); else f.erase(p, rand() % 9); } Model *m = i % 50 ? 0 : new Model; if (m) { feed(*m, f, 1); m->onLive((const uint8_t *)f.data(), f.size()); delete m; } else dump(f); }
}

static void commands() {
  Model m; feed(m, STATE((std::string(S0) + "," + S1).c_str()), 1);
  CHECK(m.haveState && m.st.nseg == 2 && m.st.seg[1].id == 4 && m.curIndex() == 0 && !m.allSelected()); CHECK(m.cur().rgbOf(0) == 0x010203); EQ(m.info.name, "T");
  EQ(m.takeCommand(), "");
  m.setBri(300, 10); EQ(m.takeCommand(), "{\"bri\":255}");
  m.setBri(0, 10); EQ(m.takeCommand(), "{\"bri\":1}");
  m.setOn(false, 10); EQ(m.takeCommand(), "{\"on\":false}");
  m.setBri(50, 10); EQ(m.takeCommand(), "{\"on\":true,\"bri\":50}");
  m.setFx(9, 10); EQ(m.takeCommand(), "{\"seg\":{\"fx\":9,\"fxdef\":true}}"); CHECK(m.st.seg[1].fx == 6);
  m.setParam(0, 1, 10); m.setParam(0, 77, 11); m.setParam(4, 99, 11); m.setPal(8, 12); EQ(m.takeCommand(), "{\"seg\":{\"pal\":8,\"sx\":77,\"c3\":31}}");
  uint8_t c[4] = {10, 20, 30, 40}; m.setColor(1, c, 10); EQ(m.takeCommand(), "{\"seg\":{\"col\":[[],[10,20,30,40],[]]}}");
  m.setNightlight(true, 0, 10); EQ(m.takeCommand(), "{\"nl\":{\"on\":true,\"dur\":60}}");
  // selection cycles all -> each -> all, addressing every segment by its real id
  m.cycleSegment(20); EQ(m.takeCommand(), "{\"seg\":[{\"id\":0,\"sel\":false},{\"id\":4,\"sel\":true}]}"); CHECK(m.cur().id == 4);
  m.cycleSegment(20); CHECK(m.allSelected()); m.setPal(1, 21); EQ(m.takeCommand(), "{\"seg\":[{\"id\":0,\"sel\":true,\"pal\":1},{\"id\":4,\"sel\":true,\"pal\":1}]}");
  m.setBri(9, 30); m.applyPreset(12, 30); EQ(m.takeCommand(), "{\"ps\":12}"); EQ(m.takeCommand(), "");
  // nothing selected: WLED would ignore an id-less command, so address the main segment
  std::string n = S0; n.replace(n.find("\"sel\":true"), 10, "\"sel\":false"); Model k; feed(k, STATE(n.c_str()), 1); k.setPal(2, 5); EQ(k.takeCommand(), "{\"seg\":{\"id\":0,\"pal\":2}}");
}

static void presetSave() {
  Model m; feed(m, STATE(S0), 1);
  // Free slot: the lowest one the list doesn't hold. {} (deleted) entries are not in the list at all.
  PresetReader p; std::string j = "{\"0\":{},\"1\":{\"on\":true},\"2\":{},\"3\":{\"on\":true}}";
  CHECK(p.feed(j.data(), j.size()) && p.done()); m.presetNames.swap(p.names); m.presets.swap(p.list); m.finishPresets();
  CHECK(m.firstFreePreset() == 2); CHECK(m.hasPreset(3) && !m.hasPreset(2));
  // Saving sends its own psave message; an edit made first goes out before it, so it is in the snapshot.
  m.savePreset(2, "Sunset \"x\" \\"); CHECK(m.commandPending());
  m.setBri(77, 10); EQ(m.takeCommand(), "{\"bri\":77}");
  EQ(m.takeCommand(), "{\"psave\":2,\"n\":\"Sunset \\\"x\\\" \\\\\",\"ib\":true,\"sb\":true}");
  EQ(m.takeCommand(), ""); CHECK(!m.commandPending());
  m.savePreset(9, "0123456789012345678901234567890123456789"); EQ(m.takeCommand(), "{\"psave\":9,\"n\":\"01234567890123456789012345678901\",\"ib\":true,\"sb\":true}");
  // A full light has no free slot.
  std::string all = "{"; for (int i = 1; i <= 250; i++) { if (i > 1) all += ","; all += "\"" + std::to_string(i) + "\":{\"on\":true}"; } all += "}";
  PresetReader q; CHECK(q.feed(all.data(), all.size()) && q.done()); m.presetNames.swap(q.names); m.presets.swap(q.list); m.finishPresets();
  CHECK(m.presets.size() == 250 && m.firstFreePreset() == 0);
  m.clear(); CHECK(!m.presetsKnown && !m.commandPending());
}

static void holds() {
  Model m; feed(m, STATE(S0), 1); m.setBri(200, 1000); m.setPal(9, 1000);
  feed(m, STATE(S0), 1500); CHECK(m.st.bri == 200 && m.cur().pal == 9);       // stale echo can't yank the slider back
  feed(m, STATE(S0), 1000 + Model::HOLD_MS + 1); CHECK(m.st.bri == 100 && m.cur().pal == 3);   // then truth wins
  m.setFx(8, 5000); feed(m, STATE(S0), 5100); CHECK(m.cur().fx == 8 && m.cur().sx == 10);     // fxdef's new speed gets through
  m.applyPreset(1, 6000); feed(m, STATE(S0), 6001); CHECK(m.cur().fx == 5);
  std::string half = STATE(S0); feed(m, half.substr(0, half.size() / 2), 9000); CHECK(m.cur().fx == 5);   // truncated = ignored
  feed(m, "{\"success\":true}", 9000); CHECK(m.st.bri == 100 && m.st.nseg == 1);
  feed(m, "{\"error\":3}", 9000); CHECK(m.st.nseg == 1);
}

static void assets() {
  Model m; const char *fx[] = {"Solid", "Zed", "alpha", "RSVD", "Plasma2D", "Beat"}, *fd[] = {"", "!,!;;!", "Rate,,Zip,,Bits;!;;1", "", "!;;;2", "!;;;1v;sx=3"};
  for (int i = 0; i < 6; i++) { m.effects.add(fx[i]); m.fxdata.add(fd[i]); }
  m.finishEffects(); CHECK(m.fxOrder.size() == 4 && m.fxOrder[0] == 0 && m.fxOrder[1] == 2 && m.fxOrder[2] == 5 && m.fxOrder[3] == 1);
  m.info.mw = 8; m.finishEffects(); CHECK(m.fxOrder.size() == 5); CHECK(m.fxFlag(5) == 'a' && m.fxFlag(4) == '2');
  char b[24]; CHECK(!m.sliderLabel(0, 0, b, 24)); CHECK(m.sliderLabel(1, 1, b, 24)); EQ(b, "Intensity"); CHECK(!m.sliderLabel(1, 2, b, 24));
  CHECK(m.sliderLabel(2, 0, b, 24)); EQ(b, "Rate"); CHECK(!m.sliderLabel(2, 1, b, 24)); CHECK(m.sliderLabel(2, 4, b, 24)); EQ(b, "Bits");

  PresetReader p; std::string j = "{\"0\":{},\"7\":{\"n\":\"Seven\",\"on\":true},\"2\":{\"playlist\":{\"ps\":[1]},\"n\":\"L\"},\"3\":{},\"4\":{\"on\":true},\"5\":{\"seg\":[{\"n\":\"inner\"}],\"n\":\"Five\"}}";
  CHECK(p.feed(j.data(), j.size()) && p.done()); m.presetNames.swap(p.names); m.presets.swap(p.list); m.finishPresets();
  CHECK(m.presets.size() == 4 && m.presets[0].id == 2 && m.presets[0].playlist); EQ(m.presetNames[0], "L"); EQ(m.presetNames[1], "Preset 4"); EQ(m.presetNames[2], "Five"); EQ(m.presetNames[3], "Seven"); CHECK(!m.presets[3].playlist);

  PaletteReader r(&m); j = "{\"m\":8,\"p\":{\"1\":[\"r\",\"r\"],\"2\":[\"c1\"],\"3\":[[0,255,0,0],[255,0,0,255]]}}"; CHECK(r.feed(j.data(), j.size()) && r.done() && r.pages == 9);
  CHECK(m.palKind[1] == 3 && m.palKind[2] == 2 && m.palKind[3] == 1); feed(m, STATE(S0), 1); Rgb o[16]; m.palettePreview(2, o); CHECK(o[0] == 0x010203 && o[15] == 0x010203);
  m.palettePreview(3, o); CHECK((o[0] >> 16) == 255 && (o[15] & 255) == 255 && (o[8] >> 16) > 90 && (o[8] >> 16) < 150); m.palettePreview(200, o);
}

static void live() {
  Model m; uint8_t a[] = {'L', 1, 255, 0, 0, 0, 255, 0}; m.onLive(a, sizeof a); CHECK(m.liveW == 2 && m.liveH == 1 && m.live[0] == 0xF800 && m.live[1] == 0x07E0);
  uint8_t b[4 + 12] = {'L', 2, 2, 2}; m.onLive(b, sizeof b); CHECK(m.liveW == 2 && m.liveH == 2);
  uint8_t s[4 + 6] = {'L', 2, 2, 9}; m.onLive(s, sizeof s); CHECK(m.liveW * m.liveH <= 2);    // claims more than it sent
  std::vector<uint8_t> big(2 + 3 * 5000, 9); big[0] = 'L'; big[1] = 1; m.onLive(&big[0], big.size()); CHECK(m.liveW == Model::MAX_LIVE);
}

static void drawing() {
  // Rendering in strips must equal rendering in one go, and never write outside.
  static uint16_t full[320 * 240], strip[320 * 25 + 2]; struct S { static void scene(Gfx &g) { g.clear(0x102030); Rgb st[3] = {0xFF0000, 0x00FF00, 0x0000FF};
    g.round(-5, 10, 100, 60, 12, 0xFFFFFF, 200); g.gradient(10, 90, 310, 30, 15, st, 3); g.circle(300, 200, 50, 0xFFAA00); g.ring(100, 200, 40.5f, 3, 0xFFFFFF); g.ringGap(160, 120, 20, 3, 6, 0xFFFFFF);
    g.line(-10, -10, 330, 250, 3, 0x00FFFF); g.wheel(250, 60, 50); g.text(FONT_XL, 60, 100, "87%", 0xFFFFFF); g.text(FONT_M, 315, 230, "clip\xC3\xA9 me", 0xFFFFFF); g.text(FONT_S, 20, 20, "A long label that will not fit", 0, LEFT, 80); g.text(FONT_M, 0, 0, "", 0); } };
  Gfx f(full, Rect(0, 0, 320, 240)); S::scene(f); bool same = true;
  for (int y = 0; y < 240; y += 25) { int h = y + 25 > 240 ? 240 - y : 25; strip[0] = strip[320 * h + 1] = 0xBEEF; Gfx g(strip + 1, Rect(0, y, 320, h)); S::scene(g); same &= !memcmp(strip + 1, full + y * 320, 320 * h * 2) && strip[0] == 0xBEEF && strip[320 * h + 1] == 0xBEEF; }
  CHECK(same); CHECK(textWidth(FONT_M, "\xF0\x9F\x8E\x89") == 0); CHECK(textWidth(FONT_M, "\xC3\xA9") == textWidth(FONT_M, "e"));
  int e = f.text(FONT_S, 0, 0, "Something far too long", 0, LEFT, 60); CHECK(e <= 60);
  for (int i = 0; i < 360; i++) { float h, s, v; toHsv(hsv(i / 360.f, .7f, .9f), h, s, v); float d = fabsf(h - i / 360.f); if (d > .5f) d = 1 - d; if (d > .01f) { CHECK(!"hue round trip"); break; } }
}

static void sounds() {
  CHECK(soundMs(SND_ON) == 1725); CHECK(soundMs(SND_OFF) == 1680); CHECK(soundMs(SND_SELECT) == 640); CHECK(soundMs(SND_FORELLE) == 158 * 150 + 300 + 1680);
  for (int id = 1; id < SND_COUNT; id++) CHECK(soundByName(soundName((SoundId)id)) == id); CHECK(soundByName("stop") == SND_NONE);
  // Across the millis() rollover, polled every ms and then with a badly late caller: same length.
  for (int step = 1; step <= 47; step += 46) { SoundPlayer p; const uint32_t t0 = 0xFFFFF000u; uint32_t t = 0; int notes = 0; uint16_t was = 0; p.start(SND_FORELLE, t0);
    while (p.playing() && t < 60000) { uint16_t h = p.at(t0 + t); notes += h && !was; was = h; t += step; } CHECK(t >= 25680 && t <= 25680u + 2 * step); if (step == 1) CHECK(notes == 79 - 4 + 6); }
  SoundPlayer p; p.start(SND_SELECT, 0); CHECK(p.at(0) == 1760 && p.at(59) == 1760 && p.at(60) == 0 && p.at(90) == 1976 && p.at(190) == 2637 && p.at(609) == 2637 && p.at(610) == 0 && p.playing()); p.at(640); CHECK(!p.playing());
  for (uint32_t s = 0; s < 40; s++) { Fart f(s * 7919); uint8_t v; int n = 0, lo = 255, hi = 0; while (n < 20000 && f.next(v, 3)) { n++; if (v < lo) lo = v; if (v > hi) hi = v; } if (n < 7199 || n > 12801 || lo > 90 || hi < 200) { CHECK(!"fart out of character"); break; } }
}

// The panel as painted through dirty rectangles must equal a full redraw (what run.py's
// nothing_stale_on_glass checks on the sim). Regression for issue #1: the list was sized before the
// scan result arrived, so the repaint after the scan drew only the header and nothing repainted later.
static void wifi_scan() {
  static uint16_t buf[Ui::STRIP_PX], panel[UI_W * UI_H], full[UI_W * UI_H];
  for (int mode = 0; mode < 2; mode++) {              // 0: scan finds networks, 1: scan fails
    plat::scanFail = mode == 1; plat::wifiNow = plat::WIFI_OFF; plat::scanLeft = -1; plat::scanStarts = 0; plat::nowMs += 5000;
    static App app; static Ui ui(app); if (mode == 0) { app.begin(); ui.begin(); }
    auto paint = [&] { Rect r; while (ui.nextStrip(r)) { Gfx g(buf, r); ui.draw(g); for (int j = 0; j < r.h; j++) memcpy(panel + (r.y + j) * UI_W + r.x, buf + j * r.w, r.w * 2); } };
    auto stale = [&] { Gfx g(full, Rect(0, 0, UI_W, UI_H)); ui.draw(g); int bad = 0; for (int i = 0; i < UI_W * UI_H; i++) bad += full[i] != panel[i]; return bad; };
    auto step = [&] { plat::nowMs += 20; ui.tick(); paint(); };
    ui.go(Ui::WIFI); step(); CHECK(stale() == 0);
    plat::nowMs += 300; ui.touch(true, 300, 18); plat::nowMs += 60; ui.touch(false, 0, 0); step(); CHECK(plat::scanStarts == 1);   // tap Scan
    for (int i = 0; i < 8; i++) { step(); CHECK(stale() == 0); }   // after every loop pass, including the pass after the scan lands
    if (mode == 0) { CHECK(!ui.scanFailed()); } else CHECK(ui.scanFailed());
  }
  // Connected: scanning drops the light's connection, so the Scan corner is not offered and a tap there does nothing.
  plat::wifiNow = plat::WIFI_UP; plat::scanStarts = 0; plat::nowMs += 5000;
  static App app2; static Ui ui2(app2); app2.begin(); ui2.begin(); ui2.go(Ui::WIFI); ui2.tick();
  plat::nowMs += 300; ui2.touch(true, 300, 18); plat::nowMs += 60; ui2.touch(false, 0, 0); ui2.tick(); CHECK(plat::scanStarts == 0);
}


static void touchcal_rules() {
  int v[4];
  CHECK(touchcal::parse("547,3647,619,3409", v) && v[0] == 547 && v[3] == 3409);
  CHECK(!touchcal::parse("3600,400,600,3240", v));      // mirrored X (issue #9)
  CHECK(!touchcal::parse("400,3600,3240,600", v));      // mirrored Y
  CHECK(!touchcal::parse("400,900,600,3240", v));       // span too small
  CHECK(!touchcal::parse("-5,3600,600,3240", v));       // out of range
  CHECK(!touchcal::parse("", v) && !touchcal::parse("1,2,3", v));
  const int good[4][2] = {{640, 840}, {3360, 840}, {640, 3000}, {3360, 3000}};   // TL TR BL BR, unmirrored
  CHECK(touchcal::fromRaw(good, 320, 240, 24, v));
  CHECK(abs(v[0] - 400) < 15 && abs(v[1] - 3600) < 15);
  const int mirrored[4][2] = {{3360, 840}, {640, 840}, {3360, 3000}, {640, 3000}};
  CHECK(!touchcal::fromRaw(mirrored, 320, 240, 24, v));
  const int skew[4][2] = {{640, 840}, {3360, 840}, {1500, 3000}, {3360, 3000}};   // left pair 860 apart
  CHECK(!touchcal::fromRaw(skew, 320, 240, 24, v));
}

int main() { touchcal_rules(); sounds(); json(); commands(); presetSave(); holds(); assets(); live(); drawing(); wifi_scan(); printf("%d checks, %d failed\n", checks, fails); return fails != 0; }

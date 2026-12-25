// File: app.cpp -- see app.h. PROJECT: dpx_cyd_wled_remote
#include "app.h"
#include <stdio.h>
#include <stdlib.h>

// ─── HTTP sinks ─────────────────────────────────────────────────────────────────
// Every sink remembers the app's generation: select() bumps it, so a download that
// was in flight for the previous light can never land in the new one's model.
struct ListSink : HttpSink {
  App *a; int gen, which; StringArrayReader r;
  ListSink(App *x, int w) : a(x), gen(x->gen()), which(w) {}
  void data(const char *p, size_t n) { r.feed(p, n); }
  void done(bool ok) {
    if (gen != a->gen()) return;
    if (!ok || !r.done()) { plat::log("[APP] list %d failed", which); return; }
    Model &m = a->model;
    if (which == 0) m.effects.swap(r.out); else if (which == 1) m.fxdata.swap(r.out); else m.palettes.swap(r.out);
    if (which < 2) m.finishEffects();
    m.assetRev++;
  }
};
struct PresetSink : HttpSink {
  App *a; int gen; PresetReader r;
  explicit PresetSink(App *x) : a(x), gen(x->gen()) {}
  void data(const char *p, size_t n) { r.feed(p, n); }
  // A light with no presets has no presets.json (404): that's an empty list.
  void done(bool ok) { if (gen == a->gen()) { if (ok && !r.done()) plat::log("[APP] presets.json is damaged"); a->presetsLoaded(r); } }
};
struct PalSink : HttpSink {
  App *a; Http *h; int gen, page; PaletteReader r; std::string host;
  PalSink(App *x, Http *hh, const std::string &ho, int pg) : a(x), h(hh), gen(x->gen()), page(pg), r(&x->model), host(ho) {}
  void data(const char *p, size_t n) { if (gen == a->gen()) r.feed(p, n); }
  void done(bool ok) {
    if (gen != a->gen()) return;
    a->model.assetRev++;
    if (!ok || !r.done() || page + 1 >= r.pages) return;
    char p[40]; snprintf(p, sizeof p, "/json/palx?page=%d", page + 1);
    h->request(host, p, "", new PalSink(a, h, host, page + 1), 6);
  }
};
struct ProbeSink : HttpSink {                       // is it on? what's it called?
  struct R : JsonSax { bool on, info; std::string name, mac; R() : on(false), info(false) {}
    void value(Type, const char *s, long n) { if (depth() != 2) return;
      if (is(0, "state") && is(1, "on")) on = n;
      if (is(0, "info")) { info = true; if (is(1, "name")) name = s; else if (is(1, "mac")) mac = s; } } } r;
  App *a; std::string host; bool manual;
  ProbeSink(App *x, const std::string &h, bool m) : a(x), host(h), manual(m) {}
  void data(const char *p, size_t n) { r.feed(p, n); }
  void done(bool ok) { a->gotDevice(host, ok && r.done() && r.info, r.on, r.name, r.mac, manual); }
};
struct PeersSink : HttpSink {                       // /json/nodes: lights this light can see
  struct R : JsonSax { App *a; std::string ip, name;
    void value(Type, const char *s, long) { if (depth() == 3 && is(2, "name")) name = s; if (depth() == 3 && is(2, "ip")) ip = s; }
    void end(bool arr) { if (!arr && depth() == 2 && !ip.empty()) { a->sighted(ip, name, ""); ip.clear(); name.clear(); } } } r;
  explicit PeersSink(App *x) { r.a = x; }
  void data(const char *p, size_t n) { r.feed(p, n); }
  void done(bool) {}
};
struct PowerSink : HttpSink {
  App *a; std::string host;
  PowerSink(App *x, const std::string &h) : a(x), host(h) {}
  void data(const char *, size_t) {}
  void done(bool ok) { Device *d = a->find(host); if (d) { d->answering = ok; a->deviceRev++; }
    if (!ok) a->say(std::string("Can't reach ") + (d ? d->label() : host.c_str())); }
};

// ─── Lifecycle ──────────────────────────────────────────────────────────────────
App::App() : toastUntil(0), deviceRev(1), ws_(this), searching_(false), assetsAsked_(false), wasUp_(false), gen_(1),
  retryAt_(0), lastSend_(0), resyncAt_(0), liveAt_(0), liveAsk_(0), searchAt_(0), fails_(0), pmt_(-1), liveSeqSeen_(0), saveId_(0), saveCheckAt_(0), saveSeen_(false) {}

void App::begin() {
  std::string s = plat::kvGet("settings");
  if (!s.empty()) { int a = 45, b = 0, c = 1, d = 0, e = 0; sscanf(s.c_str(), "%d,%d,%d,%d,%d", &a, &b, &c, &d, &e);
    set.sleepS = a; set.autoDim = b; set.rearLed = c; set.click = d; set.flip = e; }
  // Lights: one per line, host \t name \t mac
  s = plat::kvGet("lights");
  for (size_t i = 0; i < s.size();) {
    size_t e = s.find('\n', i); if (e == std::string::npos) e = s.size();
    std::string l = s.substr(i, e - i); i = e + 1;
    size_t t1 = l.find('\t'), t2 = t1 == std::string::npos ? t1 : l.find('\t', t1 + 1);
    if (t2 == std::string::npos) continue;
    Device d = {l.substr(0, t1), l.substr(t1 + 1, t2 - t1 - 1), l.substr(t2 + 1), false, false, false, 0};
    devices.push_back(d);
  }
  current = plat::kvGet("current"); ssid_ = plat::kvGet("ssid"); pass_ = plat::kvGet("pass");
  if (!ssid_.empty()) plat::wifiJoin(ssid_, pass_);
}
void App::saveSettings() {
  char b[48]; snprintf(b, sizeof b, "%d,%d,%d,%d,%d", set.sleepS, set.autoDim, set.rearLed, set.click, set.flip);
  plat::kvSet("settings", b);
}
void App::saveDevices() {
  std::string s;
  for (size_t i = 0; i < devices.size(); i++) s += devices[i].host + "\t" + devices[i].name + "\t" + devices[i].mac + "\n";
  plat::kvSet("lights", s);
}
void App::joinWifi(const std::string &s, const std::string &p) {
  ssid_ = s; pass_ = p; plat::kvSet("ssid", s); plat::kvSet("pass", p);
  ws_.disconnect(); wasUp_ = false; plat::wifiJoin(s, p);
}

// ─── Lights ─────────────────────────────────────────────────────────────────────
Device *App::find(const std::string &h) {
  for (size_t i = 0; i < devices.size(); i++) if (devices[i].host == h) return &devices[i];
  return 0;
}
const char *App::currentName() {
  if (online() && model.info.name[0]) return model.info.name;
  Device *d = find(current); return d ? d->label() : current.c_str();
}
void App::sighted(const std::string &host, const std::string &nameIn, const std::string &mac) {
  if (host.empty() || host == "0.0.0.0" || host == "4.3.2.1") return;   // 4.3.2.1: WLED's "no IP yet"
  std::string name = nameIn;
  for (size_t i = 0; i < name.size(); i++) if (name[i] == '\t' || name[i] == '\n') name[i] = ' ';
  Device *d = find(host);
  // Same light, new DHCP address: a MAC proves it. Follow it, including the one in use.
  if (!d && !mac.empty()) for (size_t i = 0; i < devices.size(); i++) if (devices[i].mac == mac) {
    const bool cur = devices[i].host == current;
    plat::log("[APP] %s moved %s -> %s", devices[i].label(), devices[i].host.c_str(), host.c_str());
    devices[i].host = host; d = &devices[i];
    if (cur) select(host);
    saveDevices(); deviceRev++;
  }
  if (!d) {
    if (devices.size() >= 32) return;
    Device n = {host, name, mac, false, false, true, 0}; devices.push_back(n); d = &devices.back();
    plat::log("[APP] found light \"%s\" at %s", name.c_str(), host.c_str());
    saveDevices(); deviceRev++;
    return;
  }
  bool ch = false;
  if (!name.empty() && d->name != name) { d->name = name; ch = true; }
  if (!mac.empty() && d->mac != mac) { d->mac = mac; ch = true; }
  if (ch) { saveDevices(); deviceRev++; }
}
void App::gotDevice(const std::string &host, bool ok, bool on, const std::string &name, const std::string &mac, bool manual) {
  if (manual) { if (!ok) { say("No WLED at " + host); return; } sighted(host, name, mac); say("Added " + (name.empty() ? host : name)); }
  else if (ok) sighted(host, name, mac);
  Device *d = find(host); if (!d) return;
  d->answering = ok; if (ok) { d->on = on; d->known = true; }
  deviceRev++;
  if (manual && ok) select(host);
}
void App::probe(const std::string &h, bool manual) { http_.request(h, "/json/si", "", new ProbeSink(this, h, manual), manual ? 1 : 0); }
void App::addManual(const std::string &h) { say("Checking " + h); probe(h, true); }
void App::pollDevices() {
  // Never let status polls pile up behind a slow or missing light.
  if (http_.busy()) return;
  Device *o = 0;
  for (size_t i = 0; i < devices.size(); i++) if (!o || devices[i].polledAt < o->polledAt) o = &devices[i];
  if (!o || (o->polledAt && plat::ms() - o->polledAt < 4000)) return;
  o->polledAt = plat::ms(); probe(o->host, false);
}
void App::search() {
  if (plat::wifiState() != plat::WIFI_UP) return;
  searching_ = true; searchAt_ = plat::ms(); plat::mdnsStart(); deviceRev++;
  if (online()) http_.request(current, "/json/nodes", "", new PeersSink(this), 0);
}
void App::power(const std::string &h, bool on) {
  Device *d = find(h); if (d) { d->on = on; d->known = true; deviceRev++; }
  if (h == current && online()) model.setOn(on, plat::ms());
  else http_.request(h, "/json/state", on ? "{\"on\":true}" : "{\"on\":false}", new PowerSink(this, h), 1);
}
void App::powerAll(bool on) { for (size_t i = 0; i < devices.size(); i++) power(devices[i].host, on); }

// ─── Current light ──────────────────────────────────────────────────────────────
void App::select(const std::string &h) {
  gen_++; http_.cancelAll(); ws_.disconnect(); model.clear(); saveId_ = 0;
  current = h; plat::kvSet("current", h);
  assetsAsked_ = false; pmt_ = -1; fails_ = 0; retryAt_ = plat::ms(); liveSeqSeen_ = 0;
}
void App::loadAssets() {
  assetsAsked_ = true; pmt_ = model.info.pmt;
  http_.request(current, "/json/eff", "", new ListSink(this, 0), 6);
  http_.request(current, "/json/fxdata", "", new ListSink(this, 1), 6);
  http_.request(current, "/json/pal", "", new ListSink(this, 2), 6);
  loadPresets();
  http_.request(current, "/json/palx?page=0", "", new PalSink(this, &http_, current, 0), 6);
}
void App::loadPresets() { http_.request(current, "/presets.json", "", new PresetSink(this), 1); }
void App::presetsLoaded(PresetReader &r) {
  model.presetNames.swap(r.names); model.presets.swap(r.list); model.finishPresets(); model.presetsKnown = true;
  if (saveId_ > 0 && model.hasPreset(saveId_)) { say("Saved preset " + std::to_string(saveId_) + ": " + saveName_); saveId_ = 0; }
}

bool App::savePreset(const std::string &name) {
  if (!online()) { say("Light not reachable. Preset not saved."); return false; }
  // Choosing a slot from a list we haven't read could overwrite someone's preset.
  if (!model.presetsKnown) { say("Still loading presets. Try again."); return false; }
  const int id = model.firstFreePreset();
  if (!id) { say("All 250 preset slots are full"); return false; }
  std::string n = name.substr(0, 32);
  model.savePreset(id, n.c_str());
  saveId_ = id; saveName_ = n; saveSeen_ = false; saveCheckAt_ = plat::ms() + 2600;
  say("Saving preset " + std::to_string(id) + ": " + n);
  return true;
}

void App::wsOpen() { fails_ = 0; liveAsk_ = 0; plat::log("[WS] connected to %s", current.c_str()); }
void App::wsText(const char *p, size_t n) {
  if (!model.onMessage(p, n, plat::ms())) return;
  sighted(current, model.info.name, model.info.mac);
  Device *d = find(current); if (d) { if (d->on != model.st.on || !d->known) deviceRev++; d->on = model.st.on; d->known = d->answering = true; }
  if (!assetsAsked_) loadAssets();
  else if (pmt_ != model.info.pmt) { pmt_ = model.info.pmt; loadPresets(); }   // edited in WLED's own UI
}
void App::wsBinary(const uint8_t *p, size_t n) { model.onLive(p, n); liveAt_ = plat::ms(); }
void App::wsClosed() {
  if (fails_ < 6) fails_++;
  retryAt_ = plat::ms() + 400 * (1 << (fails_ > 4 ? 4 : fails_ - 1));          // 0.4 s .. 6.4 s
  Device *d = find(current); if (d && fails_ > 2) { d->answering = false; deviceRev++; }
  model.stateRev++;
}

void App::tick() {
  const uint32_t now = plat::ms();
  const bool up = plat::wifiState() == plat::WIFI_UP;
  if (up != wasUp_) {
    wasUp_ = up;
    if (up) { plat::log("[APP] network up, ip %s", plat::localIp().c_str()); beacons_.begin(); fails_ = 0; retryAt_ = now; search(); }
    else { ws_.disconnect(); http_.cancelAll(); beacons_.end(); searching_ = false; if (!model.effects.size()) assetsAsked_ = false; model.stateRev++; }
  }
  if (!up) return;

  if (!current.empty() && ws_.state() == WsClient::DOWN && (int32_t)(now - retryAt_) >= 0) ws_.connect(current);
  ws_.poll(); http_.poll();

  // First light found on a fresh unit: just use it.
  if (current.empty() && devices.size() == 1 && !searching_) select(devices[0].host);

  BeaconListener::Beacon b;
  while (beacons_.poll(b)) { sighted(b.ip, b.name, ""); }
  if (searching_) {
    std::vector<plat::Found> f; bool more = plat::mdnsPoll(f);
    for (size_t i = 0; i < f.size(); i++) {
      std::string h = f[i].ip;
      if (f[i].port && f[i].port != 80) { char p[8]; snprintf(p, sizeof p, ":%d", f[i].port); h += p; }
      sighted(h, f[i].name, f[i].mac);
    }
    if (!more) { searching_ = false; deviceRev++; }
  } else if (!online() && now - searchAt_ > 30000) search();                    // lost? keep looking

  if (ws_.state() != WsClient::UP || !model.haveState) return;
  // ~14 commands/s while dragging: smooth to the eye, gentle on an ESP8266.
  if (model.commandPending() && now - lastSend_ >= 70) {
    std::string c = model.takeCommand();
    if (!c.empty()) { ws_.sendText(c); lastSend_ = now; resyncAt_ = now + Model::HOLD_MS + 200; }
  }
  // The save is asynchronous inside WLED. Its fs.pmt bump normally reloads the list (see wsText);
  // if that hasn't happened, ask once, and tell the user if the preset still isn't there.
  if (saveId_ > 0 && !model.commandPending() && (int32_t)(now - saveCheckAt_) >= 0) {
    if (!saveSeen_) { saveSeen_ = true; saveCheckAt_ = now + 2500; loadPresets(); }
    else { say("Preset " + std::to_string(saveId_) + " was not saved"); saveId_ = 0; }
  }
  if (resyncAt_ && (int32_t)(now - resyncAt_) >= 0) { resyncAt_ = 0; ws_.sendText("{\"v\":true}"); }
  // Live colours go to ONE client at a time in WLED; if someone's browser takes the
  // feed over, ask for it back, but slowly enough not to fight them.
  if (!liveAsk_ || (now - liveAt_ > 5000 && now - liveAsk_ > 10000)) { liveAsk_ = now ? now : 1; ws_.sendText("{\"lv\":true}"); }
}

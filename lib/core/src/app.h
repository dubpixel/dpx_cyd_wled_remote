// ================================================================================
// CORE - Controller
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         app.h
// Purpose:      Owns the connection to the light being controlled, the list of known
//               lights, asset downloads and user settings. The UI reads from here
//               and calls the verbs; it never touches a socket.
// Dependencies: model.h, net.h, platform.h
// ================================================================================
#pragma once
#include "model.h"
#include "net.h"
#include "platform.h"

struct Device {
  std::string host, name, mac;                     // host = "ip" or "ip:port"
  bool on, known, answering; uint32_t polledAt;    // known = on/off is real data
  const char *label() const { return name.empty() ? host.c_str() : name.c_str(); }
};

struct Settings {
  int sleepS; bool autoDim, rearLed, click, flip;
  Settings() : sleepS(45), autoDim(false), rearLed(true), click(false), flip(false) {}
};

class App : public WsClient::Listener {
 public:
  Model model; Settings set; std::vector<Device> devices; std::string current;
  std::string toast; uint32_t toastUntil; uint32_t deviceRev;

  App();
  void begin();                                    // load settings, join Wi-Fi
  void tick();                                     // call every loop

  // connection
  bool online() const { return ws_.state() == WsClient::UP && model.haveState; }
  bool searching() const { return searching_; }
  Device *find(const std::string &host);
  const char *currentName();
  void select(const std::string &host);
  void addManual(const std::string &host);         // verify it's a WLED, then add
  void search();                                   // mDNS + ask known lights for peers
  void pollDevices();                              // refresh on/off of every light
  void power(const std::string &host, bool on);
  void powerAll(bool on);
  size_t assetsPending() const { return http_.pending(); }

  // wifi + settings
  std::string ssid() const { return ssid_; }
  void joinWifi(const std::string &ssid, const std::string &pass);
  void saveSettings();
  // Save the light's current look as a new preset in the first free slot (never overwrites).
  // Says what happened in a toast; false when it could not even be sent.
  bool savePreset(const std::string &name);
  void say(const std::string &s) { toast = s; toastUntil = plat::ms() + 2600; }

  // internal, public for the HTTP sinks
  void gotDevice(const std::string &host, bool ok, bool on, const std::string &name, const std::string &mac, bool manual);
  void sighted(const std::string &host, const std::string &name, const std::string &mac);
  void presetsLoaded(PresetReader &r); int gen() const { return gen_; }

  void wsOpen(); void wsText(const char *p, size_t n); void wsBinary(const uint8_t *p, size_t n); void wsClosed();

 private:
  WsClient ws_; Http http_; BeaconListener beacons_;
  std::string ssid_, pass_; bool searching_, assetsAsked_, wasUp_; int gen_;
  uint32_t retryAt_, lastSend_, resyncAt_, liveAt_, liveAsk_, searchAt_; int fails_; long pmt_; int liveSeqSeen_;
  int saveId_; std::string saveName_; uint32_t saveCheckAt_; bool saveSeen_;   // a preset save waiting to show up in presets.json
  void loadAssets(); void loadPresets(); void saveDevices(); void probe(const std::string &h, bool manual);
};

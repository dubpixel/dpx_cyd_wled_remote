// ================================================================================
// CORE - Platform interface
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         platform.h
// Purpose:      The handful of things the portable code needs from its host. Two
//               implementations: src/platform_esp32.cpp (the CYD) and
//               sim/platform_sim.cpp (desktop simulator).
// ================================================================================
#pragma once
#include <stdint.h>
#include <string>
#include <vector>
#include "sound.h"

namespace plat {
uint32_t ms();
void log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Persistent key/value store (NVS on the device). Keys <= 15 characters.
std::string kvGet(const char *key);
void kvSet(const char *key, const std::string &v);

struct Ap { std::string ssid; int rssi; bool locked; };
enum WifiState { WIFI_OFF, WIFI_JOINING, WIFI_UP, WIFI_FAILED };
WifiState wifiState();
void wifiJoin(const std::string &ssid, const std::string &pass);
void wifiScanStart();
bool wifiScanDone(std::vector<Ap> &out);           // true once, when results are in
bool wifiScanFailed();                             // after wifiScanDone() returned true: did that scan fail or time out?
std::string localIp();

// mDNS browse for _wled._tcp. Poll until it returns false (= finished).
struct Found { std::string ip, name, mac; int port; };
void mdnsStart();
bool mdnsPoll(std::vector<Found> &out);

void backlight(int v);                             // 0..255
void rearLed(uint32_t rgb);                        // 0 = off
void click(bool strong);                           // skipped while a sound plays
void sound(SoundId id);                            // plays in the background; SND_NONE stops
SoundId soundPlaying();
void soundVolume(int v);                           // 0..3
int  ambient();                                    // 0 dark .. 255 bright, -1 unknown
void flip(bool flipped);                           // USB on the other side
void calibration(const std::string &v);            // "" = defaults
bool rawTouch(int &x, int &y);                     // for the calibration wizard
void screenTest();                                 // four quadrants, blocking ~2 s
void restart();
}

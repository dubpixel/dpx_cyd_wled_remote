// ================================================================================
// CORE - Remote-control console
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         console.h
// Purpose:      Line commands that let a script (or an AI agent on the machine the
//               CYD is plugged into) see the screen and press it. The device speaks
//               it over USB serial, the simulator over stdin/stdout -- so the same
//               end-to-end tests drive both. Client: tools/cyd.py
//
//   state                      one line of JSON: screen, light, brightness, heap...
//   shot                       the full screen, run-length + base64 encoded
//   tap X Y                    press and release
//   drag X1 Y1 X2 Y2 MS        slide
//   wifi SSID<tab>PASSWORD     join a network      light IP    connect to a light
//   sound on|off|select|fart|forelle|stop
//   cal | cal reset            show the stored touch calibration / forget it
//   help
// ================================================================================
#pragma once
#include "ui.h"

class Console {
 public:
  typedef void (*Out)(const char *s, size_t n);
  Console(App &a, Ui &u, Out o) : app_(a), ui_(u), out_(o), seen_(false), kind_(0), t0_(0), ms_(0), extra_("") {}
  bool line(const std::string &l);                 // false = not one of ours
  // While a scripted gesture runs this overrides the real digitiser.
  bool gesture(bool &down, int &x, int &y);
  void setExtra(const std::string &json) { extra_ = json; }   // e.g. ,"heap":123
 private:
  App &app_; Ui &ui_; Out out_; bool seen_; int kind_, a_[4]; uint32_t t0_, ms_; std::string extra_;
  void put(const std::string &s) { out_(s.data(), s.size()); }
  void shot(); void state();
};

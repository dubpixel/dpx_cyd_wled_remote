// ================================================================================
// FIRMWARE - Display & Touch Public API
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// File:         display.h
// Purpose:      The only module that knows about TFT_eSPI and the XPT2046.
// ================================================================================
#pragma once
#include <cstdint>
#include <string>

void displayInit();                                 // panel, backlight PWM, touch
void displaySetBrightness(uint8_t val);             // 0 = off .. 255
void displayDiagnostic();                           // four quadrants, ~2 s, blocking
void displayFlip(bool usbOnOtherSide);              // rotate picture and touch 180 deg
void displayPush(int x, int y, int w, int h, const uint16_t *px);   // native-endian 565
void displayCalibration(const std::string &v);      // "xmin,xmax,ymin,ymax" raw, "" = defaults
bool displayTouch(int &x, int &y);                  // debounced, in screen coordinates
bool displayTouchRaw(int &x, int &y);               // for the calibration wizard

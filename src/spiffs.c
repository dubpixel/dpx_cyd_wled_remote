// ================================================================================
// FIRMWARE - SPIFFS Linker Stub
// ================================================================================
// Satisfies TFT_eSPI's unconditional reference to the global SPIFFS symbol
// ================================================================================
// PROJECT: dpx_cyd_wled_remote
// ================================================================================
//
// File:         spiffs.c
// Purpose:      One-byte dummy symbol to prevent a link-time error from
//               TFT_eSPI 2.5.33. The firmware uses no filesystem; this stub
//               saves ~50 KB versus linking the real SPIFFS library.
// Dependencies: none
//
// WHY THIS EXISTS (two separate build failures, two separate fixes):
//
//   COMPILE-time:  TFT_eSPI's ESP32 processor header does an unconditional
//                  #include <SPIFFS.h>. Fixed by the -I path in platformio.ini
//                  pointing at the framework SPIFFS headers.
//
//   LINK-time:     TFT_eSPI also references a global `SPIFFS` symbol.
//                  Fixed by THIS FILE — the stub satisfies the linker.
//
//   Neither fix substitutes for the other. Remove either one and the build
//   breaks at a different stage. Both have already been verified the hard way.
//
// ================================================================================

// ─── SPIFFS Linker Stub ──────────────────────────────────────────────────────
// CRITICAL FIX: TFT_eSPI 2.5.33 unconditionally includes <SPIFFS.h> and
// references a global SPIFFS object. PlatformIO doesn't fully link SPIFFS,
// causing "undefined reference to 'SPIFFS'" linker errors during build.
//
// Solution: This minimal 1-byte dummy symbol satisfies the linker.
// The firmware doesn't use SPIFFS; this stub is sufficient.
// Saves ~50KB vs. including the full SPIFFS library.
//
// If you upgrade TFT_eSPI or get "SPIFFS not found" errors:
// - Check if the new version still includes SPIFFS.h unconditionally
// - If yes, this stub should still work
// - If no, delete this file

char SPIFFS = 0;

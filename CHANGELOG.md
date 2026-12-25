# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

---

## [0.5.1] - 2026-12-25

### Changed
- The Home screen's live light view repaints at most about 15 times a second, and skips repaints for colour drift of a few units, so a running effect no longer keeps `loop()` busy painting (issue #7).

---

## [0.5.0] - 2026-12-25 (beta)

### Added
- Save the light's current state as a new preset from the Presets screen, with a name typed on the keyboard.

---

## [0.4.6] - 2026-12-25

### Added
- A manual and landing page in `site/`, published to GitHub Pages by `.github/workflows/pages.yml`, with screenshots from the simulator.

---

## [0.4.5] - 2026-12-24

### Fixed
- Calibrate touch broke touch when Flip screen was on (issue #9): the wizard now shows its targets
  unflipped and restores the Flip setting on every way out.
- A bad stored calibration (min > max, out of range, span under 1000) is ignored at boot and the
  defaults are used, so a board already broken by the wizard recovers without redoing it.
- The wizard rejects readings where the two left, right, top or bottom presses disagree by more than
  15% of the span, or where left >= right / top >= bottom ("That didn't line up").

### Added
- Serial: `[TOUCH] cal x .. y .. (default|saved)` at boot, `[TOUCH] wizard raw/saved/rejected` lines.
- Console: `cal` shows the stored calibration, `cal reset` clears it. Rules in `lib/core/src/touchcal.h`.
- The simulator's raw digitiser is now unmirrored, like real hardware.

---

## [0.4.4] - 2026-12-24

### Fixed
- Wi-Fi screen stayed blank after a scan finished until the next touch: the list was sized before
  the result arrived and nothing repainted (issue #1). Regression test in `test_e2e/unit.cpp`.
- A failed or timed-out scan no longer looks like an empty room: the screen says "Scan failed. Tap
  Scan to try again." and keeps the "Type the network name" row (issue #1).

### Changed
- The Scan button is hidden while connected to Wi-Fi; scanning then fails and drops the light's
  connection. New `plat::wifiScanFailed()`; the simulator honours `SIM_SCAN_FAIL=1`.
- Louder sounds: key clicks use the current volume step's duty (never below 64 of 128), 6 ms normal
  and 14 ms strong (was 4 and 12 ms at duty 24/60). The fart now reaches full DAC scale at the
  loudest step. A volume saved earlier in NVS ("vol") still applies; raise it on the Sounds screen.

---

## [0.4.3] - 2026-12-24

### Changed
- On-screen keyboard: the entry field is slimmer and the key rows are taller, so keys are easier
  to hit (issue #2).

### Documentation
- `doc/HANDOFF.md` and `AGENTS.md` updated with the first real-hardware findings: touch-queue rule,
  upload at 460800, how to watch the board, open issues #1-#4.

---

## [0.4.2] - 2026-12-24

### Changed
- A unit with no saved network now opens straight on the keyboard for the network name (Cancel
  reaches the Wi-Fi screen).
- The Wi-Fi screen no longer scans when it opens. It starts on "Type the network name"; the corner
  "Scan" button scans on demand. On real hardware the automatic scan left the screen stuck and the
  UI crawling (issue #1).

### Fixed
- The first real tap could lock the board for good: `displayTouch()` never reset its `more` flag, so a
  press or release queued behind other touch samples was never consumed and `loop()` spun forever.
  Simulator, QEMU and serial taps bypass that queue, so no test saw it.

### Added
- `[SLOW]` serial line for any `loop()` pass over 100 ms, with a per-stage breakdown.
- `[WIFI] scan start/done/timed out` serial lines (with every access point heard), and a 15 s timeout on scans.

---

## [0.4.1] - 2026-12-24

### Added
- `doc/HANDOFF.md`: bench setup, hardware checklist and open items for the first real run.

### Changed
- `AGENTS.md` covers the sound code.

---

## [0.4.0] - 2026-12-24

### Added
- Hidden sound page: tap Settings > Version three times quickly. The On, Off and Select
  jingles, Die Forelle and the fart from `dpx_cyd_spkrtestr` v0.6.2, with 4 volume levels.
  Sounds play in the background while you control lights. Not yet heard on hardware.
- Console command `sound NAME`, and a `sound` field in `state`.

### Fixed
- The speaker pin is held low from the first line of `setup()`, so the amp can't hum at boot.
- Palette previews could stay missing on a busy light: later pages now retry as often as the first.

---

## [0.3.0] - 2026-12-24

First version of dpx_cyd_wled_remote, built from the template. Not yet run on hardware.

### Added
- WLED remote: discovery, live LED view, brightness, colour, effects, palettes, presets,
  segments, RGBW/CCT, matrix view, sleep timer, all on/off, ambient mode.
- On-screen setup: Wi-Fi list, keyboard, touch calibration, settings.
- Portable core in `lib/core`, desktop simulator, fake WLED, end to end and unit tests.
- Serial console and `tools/cyd.py`: screenshot and press the board over USB.
- `qemu` build and `tools/qemu_boot.py`: boots the firmware on an emulated ESP32.
- `tools/package.py`: single-file images for each board variant.

### Changed
- Touch is sampled in its own task, and readings from a dead digitiser are ignored.
- The network watchdog judges the network by pinging the gateway.
- The boot quadrant test runs on the first boot only.
- Project docs match the current dpx template: full `AGENTS.md`, changelog in the root,
  `LICENSE.txt`, self-hosted Pages theme.

---

# Template history (before this project)

## [0.2.0] - 2026-12-08

Field lessons from DPX_CYD_TEMP (Govee dashboard) 1.4 → 1.7.4 folded in.

### Added
- `include/health.h` / `src/health.cpp`: `[ALIVE]` heartbeat with heap,
  largest free block (`maxblk`) and min-ever heap; reset reason at boot; `s`
  serial status; network watchdog armed from boot that resets through
  `esp_wifi_stop/deinit` + 1 s deep sleep (`healthDeepReset`); TLS heap
  reserve (`healthReserveGrab/Release`); optional nightly reboot via NTP.
  Inert until a project passes real network state into `healthUpdate()`.
- `config.h`: onboard extras (RGB LED 4/16/17 active-low, SD CS 5, speaker
  GPIO 26, LDR 34), health tunables, BLE scan duty-cycle and MQTT keepalive
  starting points.
- `doc/CYD_HARDWARE_NOTES.md`: board-level traps, with a new speaker section.
- AGENTS.md runtime gotchas 7-12 (NimBLE result retention, heap
  fragmentation vs TLS, wedged radio vs `ESP.restart()`, watchdog arming,
  shared BLE/Wi-Fi radio, MQTT keepalive); Windows short-path note.
- README: "Staying Up for Weeks", onboard extras, Windows troubleshooting.

### Changed
- `FW_VERSION` now matches `VERSION` (was 1.0.0 vs 0.1.0).
- README references to the Govee example point at the DPX_CYD_TEMP repo
  instead of a relative path that only existed inside that repo.
- Pinned `platformio/espressif32 @ 6.5.0` (TLS-capable), flashing rule,
  README onboarding (pending edits from 2026-12-07).

---

## [0.1.0] - 2026-08-14

### Added
- Initial template release
- Four PlatformIO build environments covering the full CYD variant matrix:
  `cyd_st7789`, `cyd_ili9341`, `cyd_st7789_bl27`, `cyd_ili9341_bl27`
- `[cyd_base]` and `[cyd_flags_common]` shared config sections in `platformio.ini`
- `include/config.h` — all GPIO pin definitions and dimension constants
- `include/display.h` — fully doc-commented public API (five functions)
- `src/display.cpp` — TFT_eSPI + XPT2046 on separate HSPI bus, boot diagnostic
- `src/main.cpp` — minimal setup/loop orchestrator with BLE/WiFi stubs
- `src/spiffs.c` — TFT_eSPI 2.5.33 linker stub
- `README.md` — quick-start guide with variant selection table
- `AGENTS.md` — project context and dpx agent directives
- `CLAUDE.md` — Claude entry point
- All five CYD gotchas documented and pre-solved in code and comments

---

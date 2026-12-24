# dpx Agent Workflow & Documentation Standards - v1d6

This document provides operational directives for AI coding assistants working on this project.

---

## PROJECT: CYD PlatformIO Starter Template

**Purpose:** A production-ready, fully-commented starter template for the Sunton ESP32-2432S028
"Cheap Yellow Display" (CYD). Pre-solves every known display, touch, and build gotcha so new
projects build clean on the first try. Fork this, add your application logic.

**Version File:** `VERSION` (root directory)
**Build system:** PlatformIO — run from the project root (same directory as `platformio.ini`).

### Hardware Target

**Sunton ESP32-2432S028R / ESP32-2432S028Rv2 ("Cheap Yellow Display")**

| Spec | Value |
|------|-------|
| MCU | ESP32-WROOM-32, 240 MHz dual-core |
| Display | 240×320 ST7789 or ILI9341, SPI (VSPI) |
| Touch | XPT2046 resistive, own HSPI bus |
| Flash | 4 MB (huge_app.csv: 3 MB app / 1 MB SPIFFS) |
| RAM | ~200 KB usable |

### Variant Matrix

The same board number ships with different display ICs and occasionally a different
backlight pin. Pick the right PlatformIO environment before flashing:

| Environment | Driver | BL pin | When to use |
|-------------|--------|--------|-------------|
| `cyd_st7789` _(default)_ | ST7789 | GPIO 21 | Most units sold 2024+ |
| `cyd_ili9341` | ILI9341_2 | GPIO 21 | Pre-2024 / older boards |
| `cyd_st7789_bl27` | ST7789 | GPIO 27 | Some "2USB" / R2 variants |
| `cyd_ili9341_bl27` | ILI9341_2 | GPIO 27 | Older "2USB" / R2 variants |

**Don't know which you have?** Flash `cyd_st7789` and run the boot diagnostic (four quadrants).
Clean edges = right driver. Corruption band on right/bottom = swap to `cyd_ili9341`.

### Project Structure

```
platformio.ini      Build config + all four variant environments
VERSION             Semantic version (single line, e.g. "0.1.0")
include/
  config.h          All GPIO pins and dimension constants
  display.h         Public API for display + touch (fully doc-commented)
  health.h          Heartbeat, heap reserve, network watchdog, deep reset
src/
  main.cpp          setup() / loop() — thin orchestrator, nothing else
  display.cpp       TFT_eSPI + XPT2046 implementation
  health.cpp        Runtime health (ported from DPX_CYD_TEMP 1.7.2-1.7.4)
  spiffs.c          TFT_eSPI 2.5.33 linker stub (DO NOT DELETE)
doc/
  CHANGELOG.md      Version history
  CYD_HARDWARE_NOTES.md  Board-level traps + onboard extras (speaker, LED, SD, LDR)
README.md           User-facing docs and quick-start
AGENTS.md           This file — agent directives and project context
CLAUDE.md           Claude-specific entry point (@AGENTS.md)
```

### Common Operations

```bash
pio run                                  # build default env (cyd_st7789)
pio run -e cyd_ili9341                   # build specific variant
pio run -e cyd_st7789 --target upload    # build + flash
pio device monitor                       # serial monitor, 115200 baud
pio run --target clean                   # clean build cache
```

**Windows: build from a short path.** The ESP32 toolchain blows past Windows'
260-char path limit when the project lives somewhere deep (a Google Drive
folder, OneDrive, `Documents\...\...`). Errors look like missing headers or
`No such file or directory` on files that plainly exist. Copy or clone the
project to something like `C:\pio\myproj` and build there.

**Flashing must always be run in the foreground with full raw output visible** --
never piped through `tail`/`grep`/`head`, never backgrounded, never summarized
instead of shown. The user watches port detection, erase, write progress, and
verify happen in real time. Check the upload port isn't already held open by a
leftover `pio device monitor` from an earlier session before flashing. Never
flash without the user explicitly asking for it in that message.

### Critical Gotchas — Pre-Solved in This Template

Six traps that have cost real time. All pre-solved; do not undo the fixes.
Gotchas 7-12 below them are runtime lessons from keeping CYDs alive for weeks
with BLE + Wi-Fi + TLS (DPX_CYD_TEMP); the template gives you the tools
(`health.cpp`, constants in `config.h`) but you apply them when you add
those stacks.

#### 1. Display IC is a coin flip (ST7789 vs ILI9341)
Same part number ships with either IC. Cannot be identified by inspection.
**Symptom of wrong driver:** corruption band on right/bottom edge.
**Fix:** four build environments in platformio.ini — flash, look at edges, pick the right one.

#### 2. Colour inversion is separate from the driver
ST7789 has inversion ON by default; this panel needs it OFF.
**Symptom:** every colour bit-flipped — black renders white, red renders cyan.
**Fix:** `-DTFT_INVERSION_OFF` in all ST7789 envs (already set).

#### 3. Touch is on its own SPI bus
XPT2046 is on HSPI (pins 25/39/32/33), NOT on the display's VSPI.
`touch.begin()` binds to VSPI silently; touch never works.
**Fix:** `touch.begin(touchSPI)` with a separate `SPIClass touchSPI(HSPI)` (already done).

#### 4. No rotation build flag
`-DTFT_ROTATION` compiles clean and does nothing. Rotation is runtime only.
**Fix:** `tft.setRotation(3); touch.setRotation(3);` in `displayInit()` (already set).

#### 5. SPIFFS needs two independent fixes
TFT_eSPI 2.5.33 needs SPIFFS headers at compile time AND a `SPIFFS` symbol at link time.
**Fix:** SPIFFS include path in platformio.ini + `src/spiffs.c` stub. Both required.

#### 6. The bare `espressif32` platform name can silently mean "no TLS"
On a machine where that alias has been pointed at pioarduino's community
fork — a real, common setup, not a misconfiguration — `platform = espressif32`
with no owner/version resolves to Tasmota's arduino-esp32 2.0.18 mirror. That
build has TLS/SSL compiled OUT of its mbedtls: not just `WiFiClientSecure`
missing as a library, but `esp_tls`'s own `ssl_tls.c` etc. are empty objects
in the prebuilt `.a`. No build flag or extra `-l` fixes it — the code isn't
in the binary. Silent because it costs nothing until the first time a project
adds HTTPS or MQTTS.
**Symptom:** `WiFiClientSecure.h: No such file or directory`, or — if you
work around that by calling `esp_tls` directly — a wall of `undefined
reference to mbedtls_ssl_*` at link time that no amount of `-lmbedtls`
resolves.
**Fix:** `platform = platformio/espressif32 @ 6.5.0` (already set) — explicit
owner+version, same Arduino-ESP32 2.x line already used here, real TLS
included. Don't bump past 6.8.x without checking: 6.9+ moves to Arduino-ESP32
3.x, a bigger jump that may need TFT_eSPI/library changes elsewhere.

### Runtime Gotchas — Learned in the Field (DPX_CYD_TEMP 1.4 → 1.7.4)

Every one of these took a unit off the network in production. None show up
on the bench in the first hour.

#### 7. NimBLE keeps every device it hears on the heap
By default `NimBLEScan` keeps a heap-allocated `NimBLEAdvertisedDevice` for
**every** advertiser in range (phones, watches, random-MAC junk) until the next
scan. In a room with 50-90 BLE devices that is enough to make one allocation
fail → uncaught `std::bad_alloc` in the NimBLE host task → `abort()`.
Showed up as "drops off after N hours" for months.
**Fix:** `scan->setMaxResults(0)` so each device is freed right after
`onResult()`. Then go further: once you know an address isn't one of yours,
`NimBLEDevice::addIgnored(addr)` — NimBLE checks the ignore list *before*
allocating, so the alloc/free churn (which fragments the heap) stops too.
Keep it a bounded ring (≈96) and evict with `removeIgnored()`; never ignore
anything you might want (match on company ID / OUI conservatively).

#### 8. Heap fragmentation kills TLS before free heap looks low
A connected TLS session (`WiFiClientSecure`, MQTTS, HTTPS) holds **~35 KB** for
its whole lifetime, and the handshake needs big contiguous buffers. A unit can
show 45 KB free with no block over 12 KB, and `connect()` just fails.
- **Log `maxblk`** (`ESP.getMaxAllocHeap()`), not just free heap. Falling
  maxblk with flat free heap = fragmentation. The `[ALIVE]` heartbeat does this.
- **Reserve early:** grab a block at boot (`HEAP_RESERVE_BYTES`), release it
  right before `connect()`, re-grab on failure / session loss. `health.h`.
- **One TLS client at a time.** Two concurrent sessions don't fit; pause MQTT
  during any HTTPS fetch.
- **Never build big `String`s in request handlers.** An 8 KB debug-log endpoint
  that copied its buffer into a `String` dropped the low-water mark 11 KB per
  request. Stream from the source buffer instead.

#### 9. A wedged Wi-Fi radio survives `ESP.restart()`
Seen live: associated to the AP, `WiFi.status() == WL_CONNECTED`, zero traffic
(no ARP, all DNS fails). A watchdog `ESP.restart()` came back up in the same
state; only a USB power cycle cleared it.
**Fix:** `healthDeepReset()` — `esp_wifi_stop()` + `esp_wifi_deinit()` + 1 s
deep sleep. And judge "online" by your app session (MQTT connected), not
`WiFi.status()`.

#### 10. Arm the watchdog from boot, not from first connect
The first watchdog only armed after the unit had been online once, so a unit
that booted wedged sat dark for 7 h. `healthUpdate()` also fires after
`NET_WATCHDOG_BOOT_MS` if a network is configured and the unit has never got
online. Never fires in AP/setup mode (`netConfigured = false`).

#### 11. BLE and Wi-Fi share one radio
Scan window near the interval = BLE holds the radio ~100% and Wi-Fi starves
(web UI timeouts, STA drops). Keep window/interval ≈ 30%
(`BLE_SCAN_WINDOW_UNITS` / `BLE_SCAN_INTERVAL_UNITS`) and back scanning right
off while the softAP is up for setup (`BLE_SCAN_INTERVAL_AP_MS`).
`NimBLEScan::isScanning()` has also been seen to stick `true` forever — give
your scan loop its own watchdog (force-stop after duration + 5 s).

#### 12. PubSubClient's 15 s keepalive is too short
A busy `loop()` misses pings and the broker drops you every 15-70 min. Use
`MQTT_KEEPALIVE_S` (60). Also set a socket timeout so a blocking `connect()`
can't freeze the UI.

**Observability that paid for itself:** the `[ALIVE]` heartbeat (uptime, heap,
maxblk, min-ever), Wi-Fi details (RSSI, BSSID, channel, IP, gateway, DNS) on
connect / disconnect / before any reset, the disconnect reason code, and the
reset reason at boot. A `s` serial command for a full status dump.

### GPIO Pin Reference

| Function | GPIO | Bus | Notes |
|----------|------|-----|-------|
| Display CS | 15 | VSPI | |
| Display DC | 2 | VSPI | |
| Display RST | -1 | — | Tied to EN. Do not change. |
| Display BL | 21 or 27 | PWM | Per variant — see platformio.ini |
| Display MOSI | 13 | VSPI | |
| Display SCLK | 14 | VSPI | |
| Display MISO | 12 | VSPI | |
| Touch SCLK | 25 | HSPI | Separate bus |
| Touch MISO | 39 | HSPI | Input-only pin |
| Touch MOSI | 32 | HSPI | |
| Touch CS | 33 | HSPI | |
| Touch IRQ | 36 | — | Input-only pin |
| RGB LED | 4 / 16 / 17 | — | R/G/B, **active LOW** |
| SD card CS | 5 | VSPI | Shares the display bus |
| Speaker | 26 | DAC2 / LEDC | Onboard amp → 2-pin `SPEAK` JST |
| LDR | 34 | ADC | Input-only |

### Expected Boot Output

```
=== BOOT START ===
FW Version: 0.2.0
[HEALTH] reset reason: power-on
[HEALTH] heap ...KB maxblk ...KB
[1/3] Display + Touch...
[DISP] TFT init... [DISP] TFT OK
[DISP] Backlight setup... [DISP] Backlight OK
[DISP] Touch on own SPI (clk=25 miso=39 mosi=32 cs=33 irq=36)
[DISP] Initialized
  Display diagnostic running...  <-- four colour quadrants appear
  Diagnostic OK
[2/3] BLE...    (stub — fill in your code)
[3/3] WiFi...   (stub — fill in your code)
=== BOOT SUCCESS ===
[ALIVE] up 0:00:10  heap ...KB maxblk ...KB min ...KB  wifi off   <-- every 10 s
```

---

## 0. Mid-Session Issue Triage (MANDATORY)

**Default: log it, don't fix it mid-session.**

- If something broken or wanted comes up, file a GitHub issue and move on
- Only fix immediately if you explicitly say *"fix this"* or *"fix it now"*
- End of session: `gh issue create --repo <owner>/<repo> --title "..." --body "..."`

## 1. Automatic Workflow (MANDATORY)

### Branching Strategy

**BEFORE starting ANY code changes:**

1. Create a new branch from the default branch
2. Never work directly on main/master

| Type | Format | Example |
|------|--------|---------|
| New feature | `feature/brief-description` | `feature/ble-scanner` |
| Bug fix | `fix/issue-description` | `fix/touch-calibration` |
| Documentation | `docs/what-changed` | `docs/add-variant-notes` |

### Version Bumping

**BEFORE the first code change**, bump `VERSION` per semantic versioning:

| Change | Bump | Example |
|--------|------|---------|
| Bug fix, docs | Patch | 0.1.0 → 0.1.1 |
| New feature | Minor | 0.1.0 → 0.2.0 |
| Breaking change | Major | 0.1.0 → 1.0.0 |

### Pull Request Creation

**AFTER completing the task**, create a PR:

```markdown
## Changes
- [list of changes]

## Testing
- [how to verify]

## User Prompt
[verbatim original request]
```

**PR Title:** `[Component] Brief description`

## 5. Core Principles

- **No modifications to working code** unless explicitly requested
- **Comprehensive commenting** — document WHY, not just WHAT
- **Small, incremental changes** — one logical change per commit
- **Stay focused** — complete the current task before suggesting next steps

## 6. Documentation Standards

- `README.md` — user-facing, how to USE; confirm changes with user before committing
- `doc/CHANGELOG.md` — version history, keep updated automatically
- `AGENTS.md` — update PROJECT section when architecture changes

---

*These standards ensure consistent, high-quality AI assistance across all Dubpixel projects.*

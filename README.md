# CYD PlatformIO Template

A **production-ready PlatformIO starter** for the Sunton ESP32-2432S028 "Cheap Yellow Display" (CYD) —
display driver fixes, modular architecture, and BLE + WiFi stubs pre-wired. Builds clean on the first try.

**Fork this, add your application logic, ship.**

---

## Is This Your Board?

The "Cheap Yellow Display" is the **Sunton ESP32-2432S028R** — a 2.8" 320×240 TFT touchscreen
with an ESP32-WROOM-32 onboard, available for ~$10–15 shipped.

Not sure if yours qualifies? Use the
[CYD identification flowchart](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display#how-do-i-know-if-a-display-is-a-cyd)
from the community repo.

If you have a **different screen size** (1.9", 2.4", etc.) this template is a useful starting
point but pin assignments and drivers will differ — check the
[Variants page](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/Variants/README.md).

---

## Read This First: The Two CYD Gotchas

Both of these cost real days. Both are pre-solved here. Neither is obvious.

**1. The display IC is a coin flip.** The same part number (ESP32-2432S028R) ships
with either an **ST7789** or an **ILI9341**, depending on production batch. You
cannot tell from the listing, the box, the board, or the silk screen. There is no
default that is right for everyone.

> Wrong pick looks like: display mostly works, but a strip of corruption or static
> sits along the right and/or bottom edge and never goes away. It is **not** wiring,
> SPI frequency, or rotation — don't chase those. Flash one driver, look at the
> edges, flash the other if wrong. Thirty seconds.

Template defaults to `ST7789_DRIVER` (most units sold 2024+). The ILI9341 branch is
commented directly below it in `platformio.ini` — note it needs
`ILI9341_2_DRIVER`, an *alternate init sequence*, not plain `ILI9341_DRIVER`.

**1b. Colour inversion is a separate trap.** TFT_eSPI enables inversion by default
for ST7789; the CYD panel does not want it. Without `-DTFT_INVERSION_OFF` every
colour is bit-flipped — black backgrounds render **white**, red shows as cyan,
green as magenta. It hides for a long time because nothing looks broken, it just
looks like a light theme. The template sets the flag; verified on hardware.

> Three separate failures worth telling apart: a corrupt band on the right/bottom
> edge with correct colours is the **driver**. A clean image with every colour
> flipped is **inversion**. A clean image with only red and blue swapped is
> **RGB order**. Do not use `TFT_RGB_ORDER=TFT_BGR` to fix inverted colours.

**2. Touch is NOT on the display's SPI bus.** Every CYD pinout diagram lists Touch CS
next to the display pins, which makes it look like one bus with a second chip select.
It isn't. The XPT2046 has its own four pins (SCLK 25, MISO 39, MOSI 32, CS 33).

> Wrong version still compiles, still boots, still prints a cheerful `Touch OK`, and
> taps just silently do nothing forever:
> ```cpp
> touch.begin();           // WRONG — binds to global SPI = display pins
> touch.begin(touchSPI);   // right — its own HSPI bus
> ```

## Also Pre-Solved

- ✅ **All config via build flags**, not `User_Setup.h` — the library's setup-header
  search depends on include-path order and silently differs per compilation unit
- ✅ **SPIFFS linker stub** — TFT_eSPI 2.5.33 includes `<SPIFFS.h>` unconditionally
- ✅ **Boot diagnostic** — colored quadrants that tell you *which* failure you have
- ✅ **`VIEW_W`/`VIEW_H`** — lay UI out against these (320×240 after rotation), not
  the panel's native 240×320, or anything below y=240 lands off-screen
- ✅ **No phantom rotation flag** — TFT_eSPI has no `-DTFT_ROTATION`; setting one
  compiles clean and does nothing. Rotation is runtime only (`setRotation()`).

## Tool Setup (First Time Only)

If you already have VS Code + PlatformIO, skip ahead.

### 1. Install VS Code
Download and install [Visual Studio Code](https://code.visualstudio.com/) for your platform.

### 2. Install the PlatformIO Extension
1. Open VS Code → click the **Extensions** icon (or `Ctrl+Shift+X` / `Cmd+Shift+X`)
2. Search **PlatformIO IDE** → click **Install**
3. Restart VS Code when prompted

> PlatformIO handles the ESP32 toolchain and all libraries automatically — no separate Arduino IDE needed.

### 3. Install the CH340 USB Driver
The CYD uses a **CH340** USB-to-serial chip. Most systems detect it automatically.
If the board doesn't show up as a serial port:
- macOS / Linux: try [Sparkfun's CH340 guide](https://learn.sparkfun.com/tutorials/how-to-install-ch340-drivers/all)
- Windows: same guide, driver install usually required

> **USB cable:** The CYD needs a **data** cable, not a charge-only cable. If the board
> doesn't enumerate, try a different cable before debugging anything else.

---

## Quick Start

```bash
# Clone (or copy) the template
git clone https://github.com/YOUR_USERNAME/dpx-cyd-template.git
cd dpx-cyd-template
```

Open in VS Code: `code .` or **File → Open Folder…** → select the folder containing `platformio.ini`.
PlatformIO will download dependencies on first open (~1–2 min).

**Pick your environment** (default is `cyd_st7789`; see variant table below if unsure):

| Env | Driver | BL pin | When to use |
|-----|--------|--------|-------------|
| `cyd_st7789` | ST7789 | GPIO 21 | Most units sold 2024+ **(default)** |
| `cyd_ili9341` | ILI9341_2 | GPIO 21 | Pre-2024 / older boards |
| `cyd_st7789_bl27` | ST7789 | GPIO 27 | Some "2USB" / R2 variants |
| `cyd_ili9341_bl27` | ILI9341_2 | GPIO 27 | Older "2USB" / R2 variants |

```bash
# Build (default env)
pio run

# Build a specific variant
pio run -e cyd_ili9341

# Flash
pio run -e cyd_st7789 --target upload

# Monitor
pio device monitor
```

**Don't know which you have?** Flash `cyd_st7789` and watch the boot diagnostic. Four clean quadrants = right driver. A band of corruption on the right or bottom edge = switch to `cyd_ili9341`.

## What's Included

- **Modular layout** — `config.h` (pins), `display.h/cpp`, `main.cpp` orchestration
- **Boot diagnostic** — colored quadrants + `Display OK`, run before you write any UI
- **Touch on its own HSPI bus** — wired correctly, with the trap documented in place
- **Backlight PWM** — `displaySetBrightness(0..255)` on LEDC channel 0
- **BLE + WiFi stubs** — call sites marked in `main.cpp`, deps listed below
- **Runtime health** (`health.h/cpp`) — `[ALIVE]` heartbeat with heap *and*
  largest free block, reset reason at boot, `s` status on serial, a network
  watchdog that resets through deep sleep, a TLS heap reserve, optional nightly
  reboot. Inert until you add networking; see "Staying Up for Weeks" below.

## Hardware Setup

**Verified on**: Sunton ESP32-2432S028 (2.8" CYD), ESP32-WROOM-32

### Display — VSPI (shared with SD, if you use it)

| Signal | GPIO | Note |
|---|---|---|
| MISO | 12 | |
| MOSI | 13 | |
| SCLK | 14 | |
| CS | 15 | |
| DC | 2 | Data/command select |
| RST | -1 | Tied to EN. Do not change. |
| BL | 21 | PWM backlight. Some boards use 27 or 32. |

### Touch — HSPI, **separate bus**

| Signal | GPIO | Note |
|---|---|---|
| SCLK | 25 | NOT the display's 14 |
| MISO | 39 | Input-only pin. NOT the display's 12. |
| MOSI | 32 | NOT the display's 13 |
| CS | 33 | |
| IRQ | 36 | Input-only pin |

If touch does nothing while the display is perfect, you are almost certainly on the
display's bus — see gotcha #2 above.

### Onboard extras

| Peripheral | GPIO | Note |
|---|---|---|
| RGB LED | R 4, G 16, B 17 | **Active LOW.** Great liveness light. |
| microSD | CS 5 | Shares the display's VSPI bus |
| Speaker | 26 | Onboard class-D amp → 2-pin 1.25 mm `SPEAK` JST. GPIO 26 is DAC2, so `ledcWriteTone()` for beeps or `dacWrite()` for waveforms. Hold LOW when idle. |
| LDR | 34 | Light sensor, input-only, `analogRead()` |

All in `config.h`. More in [`doc/CYD_HARDWARE_NOTES.md`](doc/CYD_HARDWARE_NOTES.md).

## Adding BLE Stack

To add Bluetooth Low Energy scanning (e.g., for Govee sensors):

1. **Add dependencies** in `platformio.ini`:
   ```ini
   lib_deps =
     ...existing...
     h2zero/NimBLE-Arduino@^1.4.0
   ```

2. **Create `include/ble.h` and `src/ble.cpp`** with your decoder logic
3. **Call `bleInit()` and `bleUpdate()`** from `main.cpp`
4. **Before it ships:** `scan->setMaxResults(0)`, ~30% scan duty cycle
   (`BLE_SCAN_WINDOW_UNITS` / `BLE_SCAN_INTERVAL_UNITS`), ignore-list adverts that
   aren't yours, and a scan watchdog. Why: AGENTS.md gotchas 7 and 11.

See [DPX_CYD_TEMP](https://github.com/dubpixel/DPX_CYD_TEMP) `firmware/platformio/govee-cyd-pio/src/ble_govee.cpp` for a full working example.

## Adding WiFi + Web UI Stack

To add WiFi and a web configuration interface:

1. **Add dependencies** in `platformio.ini`:
   ```ini
   lib_deps =
     ...existing...
     https://github.com/me-no-dev/ESPAsyncWebServer.git#master
     https://github.com/me-no-dev/AsyncTCP.git
     bblanchon/ArduinoJson@^6.21.5
   ```

2. **Create `include/webui.h` and `src/webui.cpp`** with AsyncWebServer handlers
3. **Call `webuiInit()` and `webuiUpdate()`** from `main.cpp`
4. **Feed the watchdog:** pass real `netConfigured` / `netOnline` into
   `healthUpdate()` in `main.cpp`, and call `healthLogWifi()` on connect/disconnect.

See [DPX_CYD_TEMP](https://github.com/dubpixel/DPX_CYD_TEMP) `firmware/platformio/govee-cyd-pio/src/webui.cpp` for a full working example.

## Staying Up for Weeks

A CYD running BLE + Wi-Fi + TLS has ~45 KB of heap to work with once a TLS
session is up. Everything below took a real unit off the network; the full
stories are AGENTS.md gotchas 7-12.

| Do this | Because |
|---|---|
| Watch `maxblk` in the `[ALIVE]` line, not just `heap` | Fragmentation kills TLS and NimBLE allocations while free heap still looks fine |
| `scan->setMaxResults(0)` + ignore-list non-target adverts | NimBLE otherwise keeps every device heard on the heap → `bad_alloc` abort after hours |
| Set `HEAP_RESERVE_BYTES` to 36 KB when you add TLS; release before `connect()` | A TLS session needs ~35 KB, much of it contiguous |
| One TLS client at a time | Two don't fit; pause MQTT during HTTPS |
| Stream big responses, don't build `String`s | One 8 KB debug endpoint fragmented a unit into a crash |
| Network watchdog via `healthDeepReset()`, armed from boot | A wedged radio survives `ESP.restart()`; only a power-down clears it |
| BLE scan duty ≈ 30%, slower while the softAP is up | BLE and Wi-Fi share one radio |
| MQTT keepalive 60 s (`MQTT_KEEPALIVE_S`) | PubSubClient's 15 s default drops you every 15-70 min |

## Other Customizations

In `platformio.ini`: display driver (see gotcha #1), backlight pin `TFT_BL`
(21 → 27 or 32 on some boards), `SPI_FREQUENCY`, board variant.

In `src/display.cpp`: rotation via `setRotation()` — **not** a build flag.

## Troubleshooting

### Read the boot diagnostic first

`displayDiagnostic()` runs at boot and draws four quadrants — red top-left, green
top-right, blue bottom-left, yellow bottom-right — then white `Display OK`. What you
see narrows the cause immediately:

| What you see | Cause | Fix |
|---|---|---|
| Band of noise/static along right and/or bottom edge, persistent | **Wrong display driver** | Swap ST7789 ↔ ILI9341_2 in `platformio.ini`. Don't touch anything else first. |
| Red and blue quadrants swapped | Wrong colour order | Add `-DTFT_RGB_ORDER=TFT_BGR` |
| Everything photo-negative | Wrong inversion | Toggle `-DTFT_INVERSION_OFF` / `-DTFT_INVERSION_ON` |
| Image sideways or mirrored | Rotation | `tft.setRotation(0..3)` in `display.cpp` |
| Quadrants right, but your own UI runs off the bottom | Laid out against 240-high panel | Use `VIEW_W`/`VIEW_H` (320×240), not `SCREEN_W`/`SCREEN_H` |
| Torn/flickering frames, intermittent | SPI too fast | `-DSPI_FREQUENCY=40000000`, then `27000000` |
| Nothing at all, backlight on | Pin assignment | Check `TFT_CS/DC/MOSI/SCLK` against your board |
| Nothing at all, backlight off | Backlight pin | `TFT_BL` — try 27 or 32 instead of 21 |

The first row is the one that eats days. **Persistent edge corruption is always the
driver.** It is not SPI frequency and not rotation — those fail in the other ways
listed. Flash the other driver and look again; it takes thirty seconds.

### Display fine, touch does nothing

Serial shows `Touch OK`, taps produce nothing, no errors anywhere. The XPT2046 is on
its own HSPI bus, not the display's — `touch.begin(touchSPI)`, never bare
`touch.begin()`. See gotcha #2 and the touch pin table above. Already wired correctly
in this template; this is for when you refactor it.

### Display shows all black

1. Serial should show `[DISP] Backlight OK` — if not, init failed earlier
2. Confirm `displaySetBrightness(255)` is being reached in `displayInit()`
3. Check `TFT_BL` in `platformio.ini` — GPIO 21 standard, some boards 27 or 32

### Windows: weird "No such file" errors on files that exist
The toolchain hits Windows' 260-char path limit. Build from a short path such
as `C:\pio\myproj`, not from inside Google Drive / OneDrive / Documents.

### "Could not find COM port"
- Check USB cable goes into **data port** (not power-only)
- Try manual port: `pio run --target upload --upload-port /dev/ttyUSB0`

### Compilation fails

- Update PlatformIO: `pio upgrade`
- Clean build: `pio run --target clean && pio run`

### "undefined reference to SPIFFS"
- ✅ **Already fixed** — `src/spiffs.c` handles this
- If upgrading TFT_eSPI, check if new version still unconditionally includes `<SPIFFS.h>`

### "fatal error: Arduino.h not found"
- PlatformIO is not installed: follow [setup guide](https://docs.platformio.org/en/latest/installation.html)

## Key Configuration Decisions (Driver Fixes Explained)

| Decision | Why | Impact |
|----------|-----|--------|
| **TFT_eSPI 2.5.33** | Stable, widely tested; known to work with CYD | Older versions lack some features; newer may have different SPIFFS behavior |
| **Build flags (not User_Setup.h)** | TFT_eSPI searches for User_Setup.h inconsistently; flags guarantee all units see same config | Prevents subtle mismatches between compilation units (e.g., rotation applied per-file) |
| **Driver: ST7789 default, ILI9341_2 alternate** | Same part number ships either IC; you cannot tell without flashing. ILI9341 CYDs need the *alternate* init sequence (`ILI9341_2_DRIVER`, TFT_eSPI issue #1172), not plain `ILI9341_DRIVER` | **The #1 CYD gotcha.** Persistent right/bottom edge corruption if mismatched |
| **Touch on separate HSPI bus** | XPT2046 has its own 4 pins despite what pinout diagrams imply | Bare `touch.begin()` compiles, boots, logs OK, and never reads the digitiser |
| **Rotation 3, set at runtime** | TFT_eSPI has no rotation build flag; `-DTFT_ROTATION` is inert | Gives 320×240 landscape — use `VIEW_W`/`VIEW_H` for layout |
| **SPI frequency 55MHz** | Aggressive but proven stable on CYD; faster = better responsiveness | If display glitches/flickers, reduce to 40MHz or 27MHz in platformio.ini |
| **SPIFFS stub** | TFT_eSPI 2.5.33 unconditionally includes `<SPIFFS.h>` but PlatformIO doesn't link it | Without stub: "undefined reference to SPIFFS" linker error; stub saves ~50KB |
| **Modular architecture** | Separate display/BLE/WiFi modules; easier to extend | Reduces main.cpp to orchestration only; stubs for BLE/WiFi included |
| **Display diagnostic** | Auto-run at boot to test all 4 quadrants for corruption | Catches driver/rotation issues on first flash; saves debugging time |

## Next Steps

1. **Flash as-is and look at the screen.** Template defaults to ST7789. If the boot
   diagnostic shows clean quadrants edge to edge, you have an ST7789 — done. If there's
   a band of corruption on the right/bottom, switch to the ILI9341_2 block in
   `platformio.ini` and reflash. You cannot determine this by inspection; flashing *is*
   the test.
2. **Modify `src/display.cpp`** to add your UI rendering logic
3. **Add BLE stack** (optional):
   - Add NimBLE dependency to `platformio.ini`
   - Create `src/ble.cpp` and `include/ble.h`
   - Call `bleInit()` and `bleUpdate()` from `main.cpp`
4. **Add WiFi + Web UI** (optional):
   - Add AsyncWebServer dependency to `platformio.ini`
   - Create `src/webui.cpp` and `include/webui.h`
   - Call `webuiInit()` and `webuiUpdate()` from `main.cpp`
5. **Reference full example**: See [dubpixel/DPX_CYD_TEMP](https://github.com/dubpixel/DPX_CYD_TEMP) for a complete BLE + WiFi + MQTT + Web UI implementation
6. **Learn TFT_eSPI**: https://github.com/Bodmer/TFT_eSPI/wiki

## Tested With

- PlatformIO CLI 6.1+
- `platformio/espressif32 @ 6.5.0` (Arduino-ESP32 2.0.14)
- TFT_eSPI 2.5.33
- macOS, Linux (Windows should work, untested)

---

## Credits & Community

This template is built on the groundwork laid by
**[Brian Lough (@witnessmenow)](https://github.com/witnessmenow)** and the
[ESP32-Cheap-Yellow-Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display)
community — the definitive resource for CYD documentation, examples, and hardware info.

If you're new to the CYD, start there:

- 🗺 **[Is this a CYD? (flowchart)](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display#how-do-i-know-if-a-display-is-a-cyd)**
- 📖 **[Getting started guide](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/SETUP.md)**
- 🔌 **[Pin reference](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/PINS.md)**
- 💡 **[Code examples](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/tree/main/Examples)**
- 🔧 **[Hardware mods and add-ons](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display/blob/main/ADDONS.md)**
- 💬 **[Discord](https://discord.gg/nnezpvq)**

The display gotchas documented here (driver coin-flip, inversion, touch SPI bus,
rotation flag, SPIFFS two-stage fix) were found the hard way on real hardware.

### Also referenced
- **TFT_eSPI**: https://github.com/Bodmer/TFT_eSPI/wiki
- **Govee Display example** (full BLE + WiFi + MQTT/TLS + web UI on CYD):
  [dubpixel/DPX_CYD_TEMP](https://github.com/dubpixel/DPX_CYD_TEMP)

---

## License

MIT — use freely, attribution appreciated but not required.

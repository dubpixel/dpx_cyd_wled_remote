# CYD Hardware Notes

Board-level traps on the Cheap Yellow Display (Sunton `ESP32-2432S028R` and
relatives). Everything here was learned by losing hours to it.

The common thread: **all of these fail silently.** Nothing errors, nothing warns,
the boot log looks clean. You get a subtly wrong result and no indication why.

---

## 1. The same part number ships two different display ICs

`ESP32-2432S028R` boards are built with **either ILI9341 or ST7789** depending on
production batch. Same part number, same photos, same seller. You cannot tell
which you have from the listing or the packaging.

### Symptom of the wrong driver

The display *mostly* works — it initialises, backlight comes on, text renders —
but a band of corruption or static sits along the **right and/or bottom edge** and
never clears.

That is the signature. It is not a wiring fault, not SPI frequency, not rotation.
Do not go chasing those first; this is what a driver mismatch looks like every
single time.

### Fix

In `platformio.ini`:

```ini
; Newer boards (most units sold 2024+)
-DST7789_DRIVER

; Older boards
-DILI9341_2_DRIVER
-DTFT_RGB_ORDER=TFT_BGR
-DTFT_INVERSION_OFF
```

Flash one, look at the edges, flash the other if wrong. Thirty seconds — faster
than trying to identify the chip by eye.

> **Note:** it is `ILI9341_2_DRIVER`, not `ILI9341_DRIVER`. The `_2` selects an
> alternate init sequence and is what the CYD reference config uses.

Check the RGB order at the same time: if a red test rectangle renders blue, add
`-DTFT_RGB_ORDER=TFT_BGR`.

---

## 2. Touch is on a completely separate SPI bus

**This is the worst one.** The display and the touch controller share nothing but
the PCB.

| | CLK | MISO | MOSI | CS | IRQ |
|---|---|---|---|---|---|
| **Display** | 14 | 12 | 13 | 15 | — |
| **Touch (XPT2046)** | **25** | **39** | **32** | **33** | **36** |

Every CYD pinout diagram lists Touch CS immediately after the display pins, which
reads as one bus with a second chip select. It is not.

### Why this is so easy to get wrong

The broken version compiles, runs, and reports success:

```cpp
touch.begin();               // binds to the global SPI object = display pins
```

`touch.begin()` with no argument uses the global `SPI` instance — which your
`main.cpp` almost certainly pointed at the display. Every touch transaction then
goes out on the display's bus while the XPT2046 sits on different pins entirely,
hearing nothing.

**Symptom:** display perfect, boot log clean, `Touch OK` prints, taps do nothing.
Forever. No error anywhere.

### Fix

Give touch its own SPI peripheral:

```cpp
static SPIClass touchSPI(HSPI);        // display owns VSPI
static XPT2046_Touchscreen touch(TOUCH_CS, TOUCH_IRQ);

touchSPI.begin(TOUCH_SCLK, TOUCH_MISO, TOUCH_MOSI, TOUCH_CS);
touch.begin(touchSPI);                 // <-- the argument is the whole fix
touch.setRotation(3);                  // match the display
```

GPIO 39 and 36 are **input-only** pins. That is fine for MISO and IRQ, but do not
try to reassign them to anything that needs to drive a line.

### Which SPI peripheral goes where

Either assignment works as long as they do not collide:

- **This template:** display on VSPI, touch on HSPI. Suits boards using the SD
  card, which *does* share the display's bus (CS 5).
- **CYD reference examples:** display on HSPI (`-DUSE_HSPI_PORT`), touch on VSPI.

One consequence worth knowing if you keep the display on VSPI: pins 14/12/13/15
are HSPI's *native IOMUX* pins. Driving them from VSPI routes through the GPIO
matrix, which is only reliable to about **40 MHz**. If you have
`SPI_FREQUENCY=55000000` and see intermittent display glitching that is *not* the
driver mismatch above, this is the next thing to look at — either drop to 40 MHz
or move the display to HSPI.

---

## 3. Rotation changes the drawable surface, and nothing warns you

The panel is natively **240x320 portrait**. With `setRotation(1)` or `(3)` the
usable surface becomes **320x240 landscape**.

Constants named `SCREEN_W` / `SCREEN_H` usually describe the *panel*. If you lay
out a UI against them while running rotated, anything below y=240 is drawn off the
bottom edge — no error, no clipping warning, it simply never appears.

Keep both, and be explicit about which you mean:

```c
#define SCREEN_W  240   // panel, portrait
#define SCREEN_H  320
#define VIEW_W    320   // drawable, after setRotation(1)/(3)
#define VIEW_H    240
```

---

## 4. Backlight pin varies

GPIO **21** on most boards, but some variants use **27** or **32**.

**Symptom:** everything initialises fine, serial is clean, screen stays black.
Before assuming the display is dead, try the other pins — and check brightness
isn't simply being set to 0 by uninitialised config on the first boot.

---

## 5. USB and driver

- **Micro USB**, not USB-C, on the `-R` variant. Some later 2-USB boards add USB-C.
- Uses a **CH340** USB-UART bridge. macOS and older Windows need the driver:
  [Sparkfun's CH340 guide](https://learn.sparkfun.com/tutorials/how-to-install-ch340-drivers/all)
- Use a **data** cable. Charge-only cables enumerate nothing.
- If uploads fail intermittently, drop `upload_speed` to `115200`.

---

## 6. Onboard extras that are easy to forget

| Peripheral | Pins | Notes |
|---|---|---|
| RGB LED | R=4, G=16, B=17 | **Active LOW** |
| SD card | CS=5 | *Does* share the display SPI bus |
| Speaker | 26 | Onboard amp → 2-pin `SPEAK` JST; GPIO 26 is DAC2 |
| LDR | 34 | Ambient light, input-only pin |

### Speaker

The `SPEAK` connector is a 2-pin 1.25 mm JST (often sold as "MX1.25" or
"Micro JST 1.25"). It is fed by an onboard SC8002B / 8002A class-D amplifier
whose input is GPIO 26.

- GPIO 26 is also **DAC channel 2**, so you get two ways to make noise:
  `ledcWriteTone(ch, hz)` for square-wave beeps (no CPU), and `dacWrite(26, v)`
  for arbitrary waveforms (samples, synthesis) at a few kHz from a loop or timer.
- Use LEDC channel 1 or higher; channel 0 is the backlight in this template.
- Volume with LEDC is the duty cycle: 50% is loudest; narrower pulses are
  quieter. There is no hardware volume control.
- Switching from DAC back to LEDC: `dacDisable(26)`, then `ledcAttachPin()`.
- Drive the pin LOW when idle: a floating input hums through the amp.
- Small 8 Ω speakers rated 0.5-2 W are what the amp expects.

Working test sketch: `DPX_CYD_SPKRTESTR` (1 kHz / 700 Hz / 500 Hz tones, a
synthesised fart, touch buttons and serial keys).

The RGB LED is worth wiring up early as a liveness indicator — it tells you the
firmware is running from across the room with no display and no serial attached.

---

## Quick triage

| Symptom | Cause |
|---|---|
| Corruption/static on right or bottom edge | Wrong display driver (§1) |
| Red renders blue | Needs `TFT_RGB_ORDER=TFT_BGR` (§1) |
| Display fine, taps do nothing, no errors | Touch on the wrong SPI bus (§2) |
| UI element never appears | Drawn below y=240 while rotated (§3) |
| Backlight never lights, serial clean | Wrong BL pin, or brightness 0 (§4) |
| Board not detected | CH340 driver, or charge-only cable (§5) |
| Intermittent glitching, driver already correct | 55 MHz over the GPIO matrix (§2) |
| Speaker hums when nothing is playing | GPIO 26 floating; drive it LOW (§6) |

---

## References

- [ESP32-Cheap-Yellow-Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display)
  — reference pinouts and known-good examples
- [TFT_eSPI](https://github.com/Bodmer/TFT_eSPI)
- [XPT2046_Touchscreen](https://github.com/PaulStoffregen/XPT2046_Touchscreen)

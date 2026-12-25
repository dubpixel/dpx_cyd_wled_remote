# Handoff: first run on real hardware

Read `AGENTS.md` first. This file is what a new session needs beyond it. Update or delete
entries as they get answered.

## Where things stand

- Built and tested in a cloud container (simulator, fake WLED light, emulated ESP32 without a radio),
  then first run on a real CYD on 2026-12-24. Boot, touch, Wi-Fi join, light discovery and the
  WebSocket to a real light all work (7 real WLED lights found).
- 0.4.2 fixed the first real-hardware bugs: the touch queue drain hung `loop()` on the first tap, and
  the automatic Wi-Fi scan left the screen stuck. 0.4.3 has taller keyboard keys (issue #2).
- 0.4.4 repaints the Wi-Fi list when a scan finishes, reports a failed scan, hides Scan while joined
  and has louder clicks. 0.4.5 makes Calibrate touch work with Flip screen on and ignores a bad
  saved calibration at boot (issue #9).
- Releases (all MIT from v0.4.7 on): **v0.4.7** is the stable release (the 0.4.6 code plus the MIT license,
  built from branch `release/0.4.x`, not from `main`). **v0.5.0-beta.2** is the pre-release of 0.5.0 (adds
  Save current) and becomes v0.5.0 once tested longer. v0.4.6 and v0.5.0-beta.1 were published under the
  Unlicense by mistake (the project began as a cloud project, not from `dpx_newProject`, so it inherited the
  template's Unlicense; issue #17) and are marked superseded. Old commits and those two releases stay under
  the Unlicense. Release images are merged images for the four display variants: flashing one at 0x0 wipes
  saved settings (Wi-Fi, calibration). The tags v0.4.5 and v0.5.0 were not used for releases.
- The repo is public (2026-12-25). README tagline: "in case you dont like your phone".
- 0.5.0 adds "Save current" on the Presets screen (PR #14): saves the light's state as a new preset in the lowest free slot, never overwriting. The owner ran it on the board and reports it seems good. The manual is at `site/`, published by `.github/workflows/pages.yml` (Pages source: GitHub Actions).
- 0.4.5 is on `main` (PRs #5, #6, #8, #10). The owner reports it has run for about a day with touch
  and the keyboard fine. That report is the only evidence: the serial log of that run was not kept
  (the log bridge was not running), and `/dev/cu.usbserial-10` has since carried other firmware.
- Still to check on the glass: a save with a nearly full preset list, the louder sounds, the scan list after a scan while not joined, an hour
  idle with `[ALIVE]` logged. See Open.

## The bench setup (2026-12-24)

| What | Detail |
|------|--------|
| CYD | `/dev/cu.usbserial-10`, CH340 (1A86:7523), `cyd_st7789`. MAC 04:b2:47:9c:7d:9c. Flashed with this app since 2026-12-24 |
| Not a CYD | `/dev/cu.usbmodem1101` is `dpx_radial_two`, held by its own `serialbridge.py`. Never flash or open it, and leave the bridge running |
| PlatformIO | `~/.platformio/penv/bin/pio` (not on the PATH) |
| Checkout | `~/Circuits` is a symlink into Google Drive, so keep build files out of it (below) |

Port names can change: list them again before flashing, and always pass the port explicitly,
because auto-detect could pick the radial two.

```bash
export PLATFORMIO_WORKSPACE_DIR="$HOME/.cache/dpx_cyd_wled_remote_pio"
~/.platformio/penv/bin/pio device list
~/.platformio/penv/bin/pio run -e cyd_st7789 -t upload --upload-port /dev/cu.usbserial-10
# cyd.py needs pyserial and Pillow; keep its venv out of the repo
python3 -m venv ~/.cache/dpx_cyd_venv && ~/.cache/dpx_cyd_venv/bin/pip install pyserial pillow
~/.cache/dpx_cyd_venv/bin/python tools/cyd.py --port /dev/cu.usbserial-10 state shot:/tmp/cyd.png
```

**Upload at 460800, not 921600.** At 921600 this CH340 fails with "Invalid head of packet (0xE0)".
The repo and the template still say 921600, so pass the speed per command without editing the repo:
a scratch ini with `[platformio] extra_configs = <repo>/platformio.ini` and
`[env:cyd_st7789] upload_speed = 460800`, then `pio run -c scratch.ini -e cyd_st7789 -t upload ...`.

**Watching the board.** One process should own the port and write a log to tail. The radial two's
`serialbridge.py` is hard-wired to its own port, so use a small bridge of your own that opens the
port with DTR/RTS low and keeps a FIFO for console commands. Stop it before flashing, restart after.
Resetting the board or forcing `test` interrupts whatever the user is doing: warn first with
`~/.claude/scripts/shipping-alert.sh`.

Flash only when the user asks for it in that message. A normal upload keeps saved settings;
writing a merged image from `tools/package.py` at 0x0 wipes them.

## Check on the glass, in this order

1. **Boot log** (passes) at 115200: `BOOT SUCCESS`, no panic, no reboot loop. The real build has only
   been emulated up to the point where Wi-Fi starts.
2. **Four quadrants** (passes), first boot only: red, green, blue, yellow with clean edges. A band of
   static on the right or bottom means `cyd_ili9341`; a dark picture means a `_bl27` env.
   `shot` can't show either problem.
3. **Touch** (works since 0.4.5 per the owner; a stylus is on their list): taps land where they should. If not,
   Settings > Calibrate touch (press each target, hold still about a second). `cal` on the console shows
   the stored values, `cal reset` goes back to the defaults. A saved calibration that is inverted or
   out of range is ignored at boot and logged as `[TOUCH] cal ... (default)`.
4. **Wi-Fi** (passes): a fresh unit opens on the keyboard for the network name; Scan is on demand. The user types the password.
5. **WLED** (finds lights, connects): live view, power and brightness both ways still to check.
6. **Sound** (needs a speaker on `SPEAK`): tap Settings > Version three times quickly. Listen for
   hum at boot, clicks at the end of the fart, and stutter in Die Forelle while changing a light.
   Compare the pitch and gaps with the speaker tester.
7. **An hour idle**: `[ALIVE]` heap and `maxblk` should stay flat.

## Open

Open: #3 config AP + web page, #4 speaker interference, #7 Home animation CPU, #17 license decision. #1 (scan list) and #2 (keyboard) were closed by the owner as good; Cancel still sits next to Shift on the Wi-Fi and IP keyboards.

- Issue #1: Wi-Fi scan. Fixed in 0.4.4 (repaint, failed-scan message), not yet confirmed on the glass
  because Scan is hidden while joined. Scan while joined fails here (returns -2) and drops the light.
- Issue #2: keyboard. Taller rows shipped (0.4.3); the owner says it feels better. Still to do: move
  Cancel away from Shift (it drops you to the Wi-Fi list), shrink the entry field further if wanted.
- Issue #3: Wi-Fi setup from a phone (config AP + web page). DPX_CYD_TEMP `webui.cpp` already has a
  working softAP, captive DNS and `/api/wifi` flow to port.
- Issue #4: audible interference on the speaker. The speaker tester was clean, so it is something this
  app adds; top suspect is the Wi-Fi radio with modem sleep off. A loose USB cable was also seen once.
- Issue #7: the Home live animation repaints every 33 ms while an effect runs; paint is 86-92 ms, so
  `loop()` is mostly painting. Heap is not affected. Also check the red/blue order of the live view.
- Issue #9: closed by 0.4.5 for the wizard rules; the flip theory behind it was never confirmed (the
  saved calibration on the bench board was correctly ordered).
- `[SLOW] loop N ms` and `[WIFI] scan ...` serial lines are the quickest way to see where time goes.

- README tagline is a placeholder; the user will supply it. The Reflection section was left out
  on purpose for now.
- The pin table says the SD card shares the display bus. That is unverified and may be wrong;
  check a schematic before using the slot.

See `doc/REFERENCES.md` for similar projects (other WLED remotes, CYD controllers).

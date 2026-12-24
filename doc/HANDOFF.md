# Handoff: first run on real hardware

Read `AGENTS.md` first. This file is what a new session needs beyond it. Update or delete
entries as they get answered.

## Where things stand

- Built and tested in a cloud container (simulator, fake WLED light, emulated ESP32 without a radio),
  then first run on a real CYD on 2026-12-24. Boot, touch, Wi-Fi join, light discovery and the
  WebSocket to a real light all work (7 real WLED lights found).
- 0.4.2 fixed the first real-hardware bugs: the touch queue drain hung `loop()` on the first tap, and
  the automatic Wi-Fi scan left the screen stuck. 0.4.3 has taller keyboard keys (issue #2).
- Still to check on the glass: sound, an hour idle, the new keyboard. See Open.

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
3. **Touch** (works; the user wants a stylus; calibration not yet run): taps land where they should. If not, Settings > Calibrate touch.
4. **Wi-Fi** (passes): a fresh unit opens on the keyboard for the network name; Scan is on demand. The user types the password.
5. **WLED** (finds lights, connects): live view, power and brightness both ways still to check.
6. **Sound** (needs a speaker on `SPEAK`): tap Settings > Version three times quickly. Listen for
   hum at boot, clicks at the end of the fart, and stutter in Die Forelle while changing a light.
   Compare the pitch and gaps with the speaker tester.
7. **An hour idle**: `[ALIVE]` heap and `maxblk` should stay flat.

## Open

- Issue #1: Wi-Fi scan. Works when asked (5.8 s) but heard only one network, and once the glass stayed
  blank after a scan finished while the firmware had the list. Unresolved: repaint bug or panel/power.
- Issue #2: keyboard. Rows are taller (0.4.3). Cancel sits right under Shift and was hit by mistake,
  which drops you to the Wi-Fi list; move it. Check touch calibration too.
- Issue #3: Wi-Fi setup from a phone (config AP + web page). DPX_CYD_TEMP `webui.cpp` already has a
  working softAP, captive DNS and `/api/wifi` flow to port.
- Issue #4: audible interference on the speaker. The speaker tester was clean, so it is something this
  app adds; top suspect is the Wi-Fi radio with modem sleep off.
- Painting is slow on busy screens: 60-90 ms, once 399 ms (`[SLOW]` lines). No ticket yet.
- `[SLOW] loop N ms` and `[WIFI] scan ...` serial lines are the quickest way to see where time goes.

- README tagline is a placeholder; the user will supply it. The Reflection section was left out
  on purpose for now.
- The pin table says the SD card shares the display bus. That is unverified and may be wrong;
  check a schematic before using the slot.

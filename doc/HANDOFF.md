# Handoff: first run on real hardware

Read `AGENTS.md` first. This file is what a new session needs beyond it. Update or delete
entries as they get answered.

## Where things stand

- Everything was built and tested in a cloud container: simulator, fake WLED light and an
  emulated ESP32 with the radio compiled out. It has never run on a real CYD.
- 0.4.1 is the same code as 0.4.0 plus these notes.

## The bench setup (2026-12-24)

| What | Detail |
|------|--------|
| CYD | `/dev/cu.usbserial-10`, CH340 (1A86:7523). It was running `dpx_cyd_spkrtestr` 0.6.1, last flashed as `cyd_st7789`, so start with that env |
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

Flash only when the user asks for it in that message. A normal upload keeps saved settings;
writing a merged image from `tools/package.py` at 0x0 wipes them.

## Check on the glass, in this order

1. **Boot log** at 115200: `BOOT SUCCESS`, no panic, no reboot loop. The real build has only
   been emulated up to the point where Wi-Fi starts.
2. **Four quadrants**, first boot only: red, green, blue, yellow with clean edges. A band of
   static on the right or bottom means `cyd_ili9341`; a dark picture means a `_bl27` env.
   `shot` can't show either problem.
3. **Touch**: taps land where they should. If not, Settings > Calibrate touch.
4. **Wi-Fi**: scan, type the password, join. The user types the password.
5. **WLED**: finds the lights, live view moves, power and brightness work both ways.
6. **Sound** (needs a speaker on `SPEAK`): tap Settings > Version three times quickly. Listen for
   hum at boot, clicks at the end of the fart, and stutter in Die Forelle while changing a light.
   Compare the pitch and gaps with the speaker tester.
7. **An hour idle**: `[ALIVE]` heap and `maxblk` should stay flat.

## Open

- README tagline is a placeholder; the user will supply it. The Reflection section was left out
  on purpose for now.
- Tags `v0.3.0` (adf8368) and `v0.4.0` (578ad09) may not be on GitHub: the cloud session wasn't
  allowed to push tags. Check with `git ls-remote --tags origin`.
- The pin table says the SD card shares the display bus. That is unverified and may be wrong;
  check a schematic before using the slot.

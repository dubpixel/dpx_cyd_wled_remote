# Related projects

Other projects worth reading before building something similar. Found by web search
(2026-12-25). Nothing here is vendored; licenses and activity were **not** checked, so
look before copying anything.

## Other WLED remotes

| Project | Notes |
|---------|-------|
| [figamore/wled-touch-remote](https://github.com/figamore/wled-touch-remote) | Closest match. Apache-2.0. Wi-Fi settings flow, OTA, all-lights mode. Capacitive CYD and ESP32-P4. |
| [ggrant111/wledhub](https://github.com/ggrant111/wledhub) | CYD with a first-boot captive portal, mDNS discovery, unit tests in CI. Useful for issue #3 (setup AP). |
| [trevorbastian/wled-cyd-lightswitch](https://github.com/trevorbastian/wled-cyd-lightswitch) | Wi-Fi pre-filled from a git-ignored config; browser flasher. |
| [WLED Remote+](https://makerworld.com/en/models/3020372-wled-remote-homekit-bridge) | ESP32-S3 on a LilyGo T-Display S3 with a HomeKit bridge. Licence unknown. |
| [WLED Controller (PCBWay)](https://www.pcbway.com/project/shareproject/WLED_Controller_35c81333.html) | Hardware remote design. Not read. |

## Other CYD touch controllers (good for UI ideas)

| Project | Notes |
|---------|-------|
| [CYD StreamDeck](https://gahingwoo.github.io/cyd-stream-deck/) | Media playback and volume over Bluetooth, on a CYD. |
| [CYD Dashboard](https://ange007.github.io/CYD-Dashboard) | Touchscreen macro and widget dashboard, configured from a browser. Relevant to issue #3. |
| [aCYD MIDI](https://julesdg6.github.io/aCYD-MIDI/) | Touchscreen Bluetooth MIDI controller on a CYD. |

## CYD hardware and drivers

- [witnessmenow/ESP32-Cheap-Yellow-Display](https://github.com/witnessmenow/ESP32-Cheap-Yellow-Display): the community hub (pinouts, cases, examples).
- [rzeldent/esp32-smartdisplay](https://github.com/rzeldent/esp32-smartdisplay): LVGL drivers for Sunton boards.

## In the dubpixel tree

- `DPX_CYD_TEMP`: `webui.cpp` has a working config AP, captive-portal DNS and `/api/wifi`, plus a four-corner touch-calibration wizard. The model for issue #3.
- `dpx_cyd_spkrtestr`: where the sounds come from.
- `dpx_openPanel` (private): see its `doc/REFERENCES.md`.

# dpx Agent Workflow & Documentation Standards - v1d6

This document provides operational directives for AI coding assistants (GitHub Copilot, Claude Code, Cursor, etc.) working on dubpixel projects. These rules ensure consistent workflow automation, code quality, and documentation maintenance across all repositories.

> **This is NOT the canonical template.** Sections 0 through 10 are a stamped copy.
> The source of truth for them is `dpx_readme_template/AGENTS.md`. Add directives that
> should apply to every dpx project there, not here. Only the `PROJECT:` section below
> belongs to this repo.

---

## PROJECT: dpx_cyd_wled_remote

**Purpose:** Touch remote for WLED lights on a CYD. Started from DPX_CYD_FRM_TEMPLATE @ 5d8e772.
**Version File:** `VERSION` (injected as `FW_VERSION_STR` by `tools/version.py`)
**Build system:** PlatformIO, from the project root.
**Status:** passes its simulator and QEMU tests. Runs on a real CYD (first run 2026-12-24): boots, touch, Wi-Fi join and WLED discovery work. Open hardware issues are listed in `doc/HANDOFF.md`.
**Fresh session:** read `doc/HANDOFF.md` for the bench setup, the hardware checklist and open items.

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

A fifth env, `qemu`, is the st7789 build with the radio compiled out (`-DNO_RADIO`). Never flash it.

### Architecture

Everything that isn't hardware lives in `lib/core` and has no Arduino dependency. The same
files build for the ESP32 and for the desktop simulator, so the tests exercise shipping code.

```
lib/core/src/
  gfx         strip renderer: 320x24 RGB565 buffer, anti-aliased shapes and text
  json_sax    streaming JSON parser, constant memory (never buffers a response)
  model       WLED state; edits show at once, are held 1600 ms, and are merged (70 ms)
  net         non-blocking HTTP + WebSocket + UDP on BSD sockets, single threaded
  app         discovery, connection, asset loading, settings
  ui          every screen; draws into whatever strip it is given
  sound       note tables, tune timing and fart synth for the hidden sound page
  console     serial protocol: state, shot, tap, drag, wifi, light, sound, help
  platform.h  the only door to hardware: clock, NVS, Wi-Fi, mDNS, LEDs, touch
src/          ESP32 side: loop, display push, touch task, platform_esp32, health
sim/          desktop side of platform.h, plus the `panel` command
test_e2e/     fake_wled.py (from WLED 0.15.3 source), rig.py, run.py, unit.cpp
tools/        cyd.py (drive a board or the sim), qemu_boot.py, package.py, bake_fonts.py,
              extract_wled_fixtures.py
```

### Notes on the generic sections below

- `platformio.ini` is in the repo root, so there is no `-d firmware` in the flash commands.
- The version is read from `VERSION` by `tools/version.py`, which prints it on every build.
  There is no `FW_VERSION` literal to keep in step.

### Rules that keep it working

- **Changing UI state means calling `invalidate()`** (or widening `dirty_`). The test
  `nothing_stale_on_glass` compares the painted panel with a full redraw.
- **Touch is sampled in its own task.** A full repaint blocks `loop()` long enough to miss
  a quick tap. Presses and releases are queued and never merged.
- **Readings at the ADC's end stops are not touches.** A dead digitiser reads all zeros,
  which the library reports as maximum pressure, forever.
- **The watchdog's evidence is the gateway ping, not the light.** An unplugged light must
  not reboot the remote.
- **Never buffer a whole WLED response.** Presets and effect data can be larger than the
  biggest free heap block.
- **The sound page is an easter egg** (three quick taps on Settings > Version). Keep it small.
  Sounds come from `dpx_cyd_spkrtestr`, where the owner tunes them by ear: change them there first.
- **`soundTask` owns the speaker.** It runs on core 0 so tunes keep time while `loop()` repaints.
  Go through `plat::sound()` / `plat::click()`; never touch GPIO 26 or its LEDC channel directly.
- **`displayTouch()` must reset `more` on entry.** The caller's `do { } while (more)` passes it back in; if it
  carries over, a queued press or release is never consumed and `loop()` spins forever. The simulator,
  QEMU and console taps bypass that queue, so only a real finger finds this.
- **The calibration wizard runs unflipped.** It forces the picture unflipped while open and restores the Flip setting on every exit. A saved calibration is valid only if xmin<xmax and ymin<ymax (`touchcal.h`); anything else is ignored at boot.
- **Parallel agents each get their own `git worktree`** (and their own `PLATFORMIO_WORKSPACE_DIR`). A shared checkout lets one agent's `git checkout` move another's branch; this once leaked a version bump into `main`.
- **Release tags:** tag the commit that contains the change, not the earlier version-bump commit. Pre-releases are `vX.Y.Z-beta.N`.
- **Upload at 460800.** 921600 fails on the CH340 ("Invalid head of packet"). See `doc/HANDOFF.md`.
- `shot` re-renders from state. It cannot show a wrong display driver.

### Common Operations

```bash
pio run -e cyd_st7789                    # build
make -C sim && make -C sim test          # simulator + unit tests
python3 test_e2e/run.py [name ...]       # end to end (Linux, root, iproute2, Pillow)
make -C sim SAN=1 && SIM_BIN=sim/build-san/sim python3 test_e2e/run.py
pio run -e qemu && QEMU=/path/to/qemu-system-xtensa python3 tools/qemu_boot.py out.png
python3 tools/package.py                 # merged images in dist/ (after pio run)
python3 tools/cyd.py --port auto state shot:now.png
```

**Flashing must always be run in the foreground with full raw output visible** --
never piped through `tail`/`grep`/`head`, never backgrounded, never summarized
instead of shown. Check the port isn't held open by a leftover monitor or `cyd.py`.
Never flash without the user explicitly asking for it in that message.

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
| Speaker | 26 | DAC2 / LEDC | Onboard amp → 2-pin `SPEAK` JST. Only `soundTask` in `platform_esp32.cpp` may touch it after boot; hold it LOW when silent |
| LDR | 34 | ADC | Input-only |

### Expected Boot Output

`=== BOOT START ===` ... `=== BOOT SUCCESS ===`, then `[ALIVE]` every 10 s and `[PERF]`
every minute. The four-quadrant display test runs on the first boot only; Settings >
Screen test or the serial command `test` shows it again.

---

## 0. Mid-Session Issue Triage (MANDATORY)
**Default: log it, don't fix it mid-session.**

- If something broken or wanted comes up, file a GitHub issue and move on
- Only fix immediately if you explicitly say *"fix this"* or *"fix it now"*
- Start of session: `gh issue list --repo <owner>/<repo>`
- End of session: `gh issue create --repo <owner>/<repo> --title "..." --body "..."`

The rationale: prevents mid-session context-switching that breaks working code.

## 1. Automatic Workflow (MANDATORY)

These actions are **required** and must happen automatically. **NEVER ask permission** for these workflow steps.

### Branching Strategy

**BEFORE starting ANY code changes:**

1. Create a new branch from the default branch (master/main)
2. Never work directly on default branch
3. Branch naming conventions:

| Type | Format | Example |
|------|--------|---------|
| New feature | `feature/brief-description` | `feature/mqtt-decoder` |
| Bug fix | `fix/issue-description` | `fix/telegraf-timeout` |
| Documentation | `docs/what-changed` | `docs/update-architecture` |
| Refactor | `refactor/component-name` | `refactor/docker-volumes` |

### Version Bumping

**BEFORE the first code change:**

Bump the version number according to semantic versioning:

| Change Type | Version Bump | Example |
|-------------|--------------|---------|
| Bug fix, typo fix, documentation update | Patch (0.0.X) | 1.2.3 → 1.2.4 |
| New feature, new endpoint, new capability | Minor (0.X.0) | 1.2.3 → 1.3.0 |
| Breaking change, API removal, incompatible change | Major (X.0.0) | 1.2.3 → 2.0.0 |

#### Semantic Versioning Principles

**Format:** `MAJOR.MINOR.PATCH` (e.g., `2.4.7`)

- **MAJOR**: Incompatible API changes, breaking existing functionality
- **MINOR**: New functionality added in a backwards-compatible manner  
- **PATCH**: Backwards-compatible bug fixes, docs, typos

**Pre-1.0 versions (0.x.y):**
- Anything goes - breaking changes allowed in minor bumps
- Common for projects in initial development
- Move to 1.0.0 when API is stable and production-ready

**Pre-release versions:**
- Alpha: `1.0.0-alpha.1` (early testing, unstable)
- Beta: `1.0.0-beta.2` (feature-complete, testing for bugs)
- Release Candidate: `1.0.0-rc.1` (final testing before release)

#### Version Bumping Decision Tree

**When multiple changes occur, use the highest level:**
- Bug fix + new feature → Minor bump (not patch)
- New feature + breaking change → Major bump (not minor)

**Edge cases:**

| Scenario | Bump Type | Reasoning |
|----------|-----------|-----------|
| Internal refactor, no API change | Patch | No external impact |
| New optional parameter with default | Minor | Backwards-compatible addition |
| Changed parameter order | Major | Breaks existing calls |
| Deprecated feature (still works) | Minor | Deprecation warning added |
| Removed deprecated feature | Major | Functionality removed |
| Performance improvement | Patch | Implementation detail |
| New dependency added | Minor | Expands capabilities |
| Security fix | Patch | Even if behavior changes slightly |
| Database schema change | Major | Requires migration |
| Config file format change | Major | Breaking existing configs |

#### Version Bump Workflow

1. **Determine bump type** based on changes planned
2. **Update version number** in code/config files
3. **Create git commit**: `bump version to X.Y.Z`
4. **Tag the commit**: `git tag vX.Y.Z` (note the `v` prefix)
5. **Push with tags**: `git push && git push --tags`
6. **Update CHANGELOG** (if present) with version and changes
7. **Proceed with feature/fix implementation**

**Version commit should be standalone** - don't mix version bump with other changes.

#### Changelog Integration

If project has CHANGELOG.md, update it with version bump:

```markdown
## [1.2.0] - 2026-02-13

### Added
- New feature description

### Fixed
- Bug fix description

### Changed
- Breaking change description
```
**If no CHANGELOG.MD file exists:** Create one in the root of the project.

**Where to bump version:**
- Python: `__version__` in `__init__.py` or `pyproject.toml`
- Node.js: `version` field in `package.json`
- General: `VERSION` file or constant in main entry point
- Docker: Version tag in `docker-compose.yml` or `Dockerfile` labels

**If no version file exists:** Create one in an appropriate location for the project.

### Version File Standards & Location

To ensure consistent version identification across projects, follow these standards:

#### Python Projects

**Preferred location: `app/__init__.py` or `src/__init__.py`**

```python
"""Project description."""

__version__ = "1.0.0"
__author__ = "dubpixel"
```

**Alternative: `pyproject.toml` (for modern Python packaging)**

```toml
[project]
name = "project-name"
version = "1.0.0"
```

**Alternative: `VERSION` file in project root**

```
1.0.0
```

Then read it in your module:
```python
from pathlib import Path
__version__ = (Path(__file__).parent / "VERSION").read_text().strip()
```

#### Node.js/JavaScript Projects

**Location: `package.json`** (standard)

```json
{
  "name": "project-name",
  "version": "1.0.0",
  "description": "Project description"
}
```

#### Docker Projects

**Location: `docker-compose.yml` labels AND `Dockerfile`**

`docker-compose.yml`:
```yaml
services:
  app:
    build: .
    labels:
      - "org.opencontainers.image.version=1.0.0"
      - "org.opencontainers.image.created=${BUILD_DATE}"
```

`Dockerfile`:
```dockerfile
LABEL org.opencontainers.image.version="1.0.0"
LABEL org.opencontainers.image.title="Project Name"
```

#### Bash Scripts/Utilities

**Location: Top of main script or separate `VERSION` file**

```bash
#!/bin/bash
VERSION="1.0.0"
SCRIPT_NAME="manage.sh"

# Or read from VERSION file:
# VERSION=$(cat VERSION)
```

#### Version Display (REQUIRED)

**Always provide a way to display the version:**

- Python CLI: `python -m myapp --version`
- Node.js: `npm run version` or built into CLI
- Docker: `docker inspect <image> | grep version`
- Bash: `./script.sh --version`

**Example implementations:**

```python
# In your main.py or CLI entry point
import argparse
from app import __version__

parser = argparse.ArgumentParser()
parser.add_argument('--version', action='version', version=f'%(prog)s {__version__}')
```

```bash
# In bash script
if [[ "$1" == "--version" ]] || [[ "$1" == "-v" ]]; then
    echo "$SCRIPT_NAME version $VERSION"
    exit 0
fi
```

#### Firmware/Microcontroller Projects (REQUIRED)

A firmware project has no `--version` flag to run -- the only "console" that
exists is whatever the build tool prints while compiling or flashing. That
output must say the firmware version being built, every time, with no
separate step required to find out. Without this, a version mismatch (the
wrong branch/worktree checked out, a stale build cache, which of several
in-flight feature branches you're actually about to flash) is invisible
until something is already on the device -- which is exactly backwards for
hardware, where a bad flash costs more to recover from than a bad `npm
install`.

**PlatformIO (ESP32/ESP8266/etc.):** add a `pre:` extra script that parses
the version constant out of its header and prints it, so it fires on both
`pio run` and `pio run --target upload`:

```python
#!/usr/bin/env python3
import os, re

# __file__ is undefined when PlatformIO execs this via SCons -- CWD is the
# project root (where platformio.ini lives) whenever pio runs this script.
config_h = os.path.join(os.getcwd(), "include", "config.h")
try:
    with open(config_h) as f:
        match = re.search(r'#define\s+FW_VERSION\s+"([^"]+)"', f.read())
    fw_version = match.group(1) if match else "UNKNOWN"
except FileNotFoundError:
    fw_version = "UNKNOWN"

print(f"\n{'='*60}")
print(f"Building <project> firmware v{fw_version}")
print(f"{'='*60}\n")
```

```ini
[env:yourboard]
extra_scripts = pre:print_version.py
```

**Arduino IDE / other toolchains without a scriptable pre-build hook:** at
minimum, print the version over serial at boot (`Serial.printf("FW
%s\n", FW_VERSION)` in `setup()`) so it's visible the moment the device
comes back up, even though that's one step later than ideal (after flash,
not during).

**Why this is its own REQUIRED subsection, not just folded into the one
above:** a firmware project's normal build/flash output is unusually noisy
(dependency graphs, linker output, flash/RAM usage tables, programmer
output) and version information drowns in it by default unless something
deliberately puts it first. This was raised as a real, repeated annoyance
on a live project before being written down here -- don't rediscover it.

#### Multi-Component Projects

For projects with multiple components (e.g., frontend + backend + Docker):

1. **Synchronized versioning**: All components share the same version
2. **Central `VERSION` file** in project root
3. **Scripts/tools read from central file**

Example structure:
```
project-root/
├── VERSION              # 1.0.0
├── backend/
│   └── __init__.py      # Reads ../VERSION
├── frontend/
│   └── package.json     # Reads ../VERSION via build script
└── docker-compose.yml   # Reads VERSION via envsubst or build args
```

### Pull Request Creation

**AFTER completing the task:**

Create a pull request with this format:

```markdown
## Changes
- [Brief list of what changed]
- [One item per significant change]

## Testing
- [How to verify the changes work]
- [Commands to run or steps to follow]

## User Prompt
[The original request from the user - verbatim]
```

**PR Title Format:** `[Component] Brief description`

Examples:
- `[MQTT] Add BLE decoder support`
- `[Docs] Consolidate architecture documentation`
- `[Telegraf] Fix enum processor deprecation`

**NEVER ask permission to create the PR - just do it.**

### Build Artifact Naming Convention

Non-`main` builds append the branch slug to the filename so artifacts are
self-identifying without opening the run log.

| Branch | Filename |
|--------|----------|
| `main` | `<name>-vX.Y.Z.<ext>` |
| anything else | `<name>-vX.Y.Z-<branch-slug>.<ext>` |

```bash
if [ "$BRANCH" = "main" ]; then
  OUT="myapp-v${VERSION}.ext"
else
  BRANCH_SLUG=$(echo "$BRANCH" | sed 's|/|-|g' | sed 's|[^a-zA-Z0-9._-]|-|g')
  OUT="myapp-v${VERSION}-${BRANCH_SLUG}.ext"
fi
```


## 2. Progress Tracking for Multi-Step Work

When working on tasks that span **more than 3 files** OR **more than 30 minutes of work**:

### Checkpoint Progress

Provide a status update using this template:

```markdown
## Progress Checkpoint

✅ **Completed:**
- Item 1 description
- Item 2 description

⬜ **Remaining:**
- Item 3 description
- Item 4 description

→ **Next Action:** [Specific next step you will take]
```

### When to Checkpoint

- After completing a logical phase of work
- Before switching to a different component
- When encountering a blocker or decision point
- Every 3-5 file edits in large refactors

### Resuming from Checkpoint

When continuing work after a checkpoint:
1. Read the last checkpoint status
2. Start with the "Next Action" item
3. Update checkpoint when that phase completes

**Purpose:** Prevents agents from getting lost in complex multi-step tasks and provides visibility to the user.

---

## 3. File Header Standards

All code files must include a comprehensive header comment section:

```
# ================================================================================
# [FILE TYPE] - [FILE PURPOSE]
# ================================================================================
# you can maybe write some stuff here - tagline etc.
# ================================================================================
# PROJECT: [project_name]
# ================================================================================
#
# File: [filename]
# Purpose: [what this file does]
# Dependencies: [key dependencies if any]
#
# CHANGE LOG: (if needed but should really be in the changelog for the git)
# 
# 2026-03-06: Complete rewrite - Interactive wizard (v2.1.0)
#
# ================================================================================
```

### Header Guidelines

- Use consistent separator lines (80 characters of `=`)
- Adjust comment syntax for the language (`#` for Python/bash, `//` for JS/C++, etc.)


---

## 4. Documentation Standards

### Project Context Documentation

Project-specific architecture, decisions, and operational knowledge should live in the **PROJECT section at the top of this file**. This keeps rules and context unified in one scannable document.

**When to use a separate CONTEXT.md:**
Only create a separate `CONTEXT.md` if reference data becomes large enough to be noisy:
- Long IP/VLAN tables
- Full API response examples  
- Hardware pinout references
- Extensive data schemas

If you create CONTEXT.md for overflow, add a reference in the PROJECT section at the top: "See CONTEXT.md for full network topology."

### How to Document Project Context

**DO:**
- ✅ Keep it clean, factual, and scannable
- ✅ Update when architecture changes
- ✅ Add information when you learn important project details
- ✅ Use tables, code blocks, and clear headings
- ✅ Think: "What does the next agent need to know?"
- ✅ Write in present tense, authoritative voice

**DON'T:**
- ❌ Append conversation transcripts
- ❌ Include timestamps like "On Feb 12 we discussed..."
- ❌ Make it a session log or diary
- ❌ Duplicate content from README.md (link instead)
- ❌ Let it become verbose or messy

**Update frequency:** Whenever you make architectural changes or learn critical project information.

---

## 5. Core Principles


### No Modifications to Working Code

- Do not refactor, optimize, or "improve" code that is working unless explicitly requested
- Avoid drive-by refactors when implementing a feature
- If you see potential improvements, mention them but don't implement without approval

### Comprehensive Commenting

- Document all code with clear, meaningful comments
- Preserve existing comments unless they become obsolete
- Remove or update comments that are no longer accurate
- Document WHY, not just WHAT (the code shows what, comments explain why)

### Small, Incremental Changes

- Make one logical change per commit
- Break large tasks into smaller steps
- Test each change before moving to the next
- Make it easy to review and roll back if needed

### Stay Focused

- Complete the current task before suggesting next steps
- Answer only what is asked
- Don't anticipate or propose additional work unless requested

### Document Everything

- README.md must be updated and maintaned when appropriate as per these guidelines
- CONTEXT.md must be updated and maintaned when appropriate as per these guidelines
- a comprehensive CHANGELOG.md must be kept updated and maintaned when appropriate as per these guidelines
- you can maintain a small changelog in the header if you wish but main changelog should be in the MD

---

## 6. Documentation Standards

### Inline Documentation

- Maintain comprehensive inline documentation
- Update comments when code changes (keep them in sync)
- Document all function parameters and return values
- Include usage examples for complex functions
- Explain algorithms and business logic


### README Files

- Keep README.md current and accurate
- README is user-facing - focus on how to USE the project
- **Confirm all changes to README with the user before committing**
- README should not duplicate CONTEXT.md (different audiences)

### CHANGELOG.MD

- Keep CHANGELOG.md current and accurate
- CHANGELOG is user-facing - focus on changes, version numbers, dates and git hashes if needed
- **keep this automated in background**
- changelog could be retroactively updated to reflect git commit names if that adds clariy
- **any changes to existing changelog line items should be confirmed with user**

### Markdown Style

- Use consistent heading hierarchy (don't skip levels)
- Use tables for structured information
- Include code blocks with language tags
- Use relative links to other project files
- Keep line length reasonable (~80-100 chars for prose)

---

## 7. Code Quality Guidelines

### General Principles

- Write clear, readable code with meaningful names
- Follow established coding patterns within the project
- Implement proper error handling (don't use bare `except:` or `catch`)
- Write testable code with clear interfaces
- Maintain consistent formatting and style

### Language-Specific

Agents should infer and follow the conventions of the language they're working in:
- Python: Follow PEP 8
- JavaScript: Follow project's ESLint config if present
- Bash: Follow Google Shell Style Guide principles
- Other languages: Use community-standard style guides

### Testing

- Add tests alongside new logic when appropriate
- Use deterministic inputs for tests (inject time/randomness, don't read system state)
- Name tests by behavior (e.g., `test_early_finish_extends_break`)
- Include both positive and negative test cases
- if the process includes: using ssh into a remote server, or user input in any way. open a terminal first for the user so you both can read it. 

---

## 8. Change Management

### Commit Practices

- **Commit message format:** Short, plain English, lowercase verb
  - Examples: `add mqtt decoder`, `fix telegraf config`, `update documentation`
- Make one logical change per commit
- Commit functional units (don't commit broken code)

### Before Committing

- Verify the code works (run/test it)
- Update all relevant documentation
- Update file change logs
- Remove debug code and console.log/print statements
- Check that no credentials or secrets are included

### After Committing

- Push to the feature branch
- Create PR (as described in Section 1)
- Include verification steps in PR description

### Firmware Flash Alert (personal, optional)

If `~/.claude/scripts/shipping-alert.sh` exists on this machine, run it in the same command
before every firmware flash: `~/.claude/scripts/shipping-alert.sh; pio run -d firmware -t upload`.
It plays three soft chimes, the short project name once, a 1 second pause, then a calm
"shipping now" (macOS `afplay`), so the user knows which board is about to flash. The board
resets on upload and cuts off whatever the user is testing, so this warns them. It lives in the
user's home folder and is not copied into projects; if the file is missing, skip it.

The name comes from the project folder (git top-level, or `$PWD`). The spoken name is stored once
in `~/.claude/scripts/shipping-names/<folder-name>.txt`, one short line (1 to 3 words, for example
`radial two firmware`). For a new project, write that file once yourself; do not call a network
service from the script. With no file, the script speaks an automatic name (drops `dpx_`/`dpx-`
and a trailing `_frm`/`_fw`/`_firmware`, turns `_` and `-` into spaces) and prints a one-line
hint to stderr. Give sibling folders (firmware and hardware) names that sound different.

---

## 9. Collaboration Standards

### Respect Existing Architecture

- Understand existing architectural decisions before changing them
- Ask for clarification when requirements are ambiguous
- Suggest alternatives when appropriate, but don't insist
- Consider the impact of changes on the broader codebase

### Maintain Backwards Compatibility

- Don't break existing APIs unless explicitly requested
- Provide migration paths for breaking changes
- Document any compatibility changes in PR description

### Communication

- Explain the reasoning behind suggested changes
- Provide rollback information when making significant changes
- Be transparent about limitations or uncertainties
- Keep responses concise and focused

### Project Naming Convention

- Every dpx project is named `dpx_*`, all lowercase on disk and on GitHub —
  confirmed by `gh repo list dubpixel`, where lowercase is the overwhelming
  majority and UPPERCASE/MixedCase names are rare legacy outliers (mostly
  from the local project-folder tree predating this being enforced, which
  never got renamed). Don't take those legacy local folders as evidence
  that case doesn't matter — it does, going forward.
- `dpx_newProject.sh` (v0.12.0+) and the `dpx-project-indoctrinate` skill
  both lowercase a new project's name and add the `dpx_` prefix
  automatically if it's missing — don't make the user type either by hand.
- If you encounter an **existing** project whose name is uppercase or
  mixed-case (or missing the `dpx_` prefix), don't rename it yourself as a
  side effect of unrelated work — a folder rename alone leaves the GitHub
  repo name, the git remote URL, and every internal reference it still
  half-fixed. Point the user at the `dpx-fix-caps` skill to do that
  properly, as its own separate pass.

### Flashing / Uploading to Hardware

- **Always run the flash/upload command in the foreground, full raw output
  visible, start to finish.** Never pipe it through `tail`/`grep`/`head`,
  background it, or summarize instead of showing it. The user needs to
  watch the actual upload happen (port detection, erase, write progress,
  verify) to trust that it happened and to catch a failure as it occurs --
  not a cleaned-up report of what you claim happened afterward.
- Before flashing, check the upload port isn't already held open by a
  leftover serial monitor from an earlier session; that failure mode is
  common and easy to rule out first.
- Never flash without the user explicitly asking for it in that message.

---

## 10. Configuration & Secrets

### Environment Variables

- Use `.env` files for local development
- Provide `.env.example` with all required variables (use placeholder values)
- **NEVER commit** `.env` files or actual credentials to git
- Document all environment variables in CONTEXT.md or README.md

### Sensitive Data

- Keep credentials in environment variables, not hardcoded
- Use service account files in standard locations (e.g., `~/.config/gcloud/`)
- Add sensitive files to `.gitignore` immediately
- If secrets are accidentally committed, notify the user immediately

---

## Summary: Agent Checklist

Before starting work:
- [ ] Create feature branch
- [ ] Bump version appropriately

While working:
- [ ] Follow file header standards
- [ ] Update change logs in modified files
- [ ] Keep changes small and focused
- [ ] Checkpoint progress if task is large
- [ ] Update PROJECT section if architecture changes

After completing work:
- [ ] Test/verify the changes
- [ ] Update relevant documentation
- [ ] Create PR with proper format
- [ ] No credentials committed

---

*These standards ensure consistent, high-quality AI assistance across all Dubpixel projects.*

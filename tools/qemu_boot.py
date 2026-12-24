#!/usr/bin/env python3
# ================================================================================
# TOOL - Boot the real ESP32 binary in Espressif's QEMU and take a screenshot
# ================================================================================
# PROJECT: dpx_cyd_wled_remote
# File:    tools/qemu_boot.py
# Purpose: Proves the firmware image boots, runs its loop on an emulated ESP32 and
#          answers the console. No Wi-Fi, panel or touch in QEMU: those need a board.
# Usage:   pio run -e qemu && python3 tools/qemu_boot.py out.png
#          QEMU=/path/to/qemu-system-xtensa (github.com/espressif/qemu releases)
# ================================================================================
import atexit, json, os, subprocess, sys, tempfile, time
from cyd import Cyd, ROOT
B = os.path.join(ROOT, ".pio/build/qemu"); P = os.path.expanduser("~/.platformio/packages")
img = os.path.join(tempfile.mkdtemp(), "flash.bin")
subprocess.run([sys.executable, P + "/tool-esptoolpy/esptool.py", "--chip", "esp32", "merge_bin", "--fill-flash-size", "4MB", "-o", img, "--flash_mode", "dio", "--flash_size", "4MB",
    "0x1000", B + "/bootloader.bin", "0x8000", B + "/partitions.bin", "0xe000", P + "/framework-arduinoespressif32/tools/partitions/boot_app0.bin", "0x10000", B + "/firmware.bin"], check=True, stdout=subprocess.DEVNULL)
sh = os.path.join(os.path.dirname(img), "q.sh"); open(sh, "w").write(f'#!/bin/sh\nexec {os.environ.get("QEMU", "qemu-system-xtensa")} -nographic -machine esp32 -m 4M -drive file={img},if=mtd,format=raw -global driver=timer.esp32.timg,property=wdt_disable,value=true -serial stdio -monitor none -nic none\n'); os.chmod(sh, 0o755)
c = Cyd(sim=sh, echo=True); atexit.register(c.p.kill); c.expect("=== BOOT SUCCESS", 40); s = c.wait(lambda s: s["screen"] == "wifi", 20); print(json.dumps(s)); c.shot(sys.argv[1] if len(sys.argv) > 1 else None, 2)
c.tap(100, 107); assert c.state()["screen"] == "keys"; c.tap(16, 84); print("tap -> keyboard ok"); 
for n in ("select", "fart", "fart", "on"):
    c.cmd("sound " + n); c.expect("OK"); time.sleep(.15); assert c.state()["sound"] == n, n       # answers while it plays
c.cmd("sound forelle"); c.expect("OK"); time.sleep(.3); c.cmd("sound stop"); c.expect("OK"); assert c.state()["sound"] == "none"
c.cmd("sound select"); c.expect("OK"); c.wait(lambda s: s["sound"] == "none", 5, "the end of a jingle"); print("sounds ok")
c.cmd("s"); c.expect("[STATUS] heap"); c.expect("[ALIVE]", 15)
assert not any("Guru" in l or "abort()" in l or "PANIC" in l for l in c.log); print("QEMU BOOT OK"); c.p.kill()

#!/usr/bin/env python3
# ================================================================================
# TOOL - Merge each variant's build into one file you can flash at address 0x0
# ================================================================================
# PROJECT: dpx_cyd_wled_remote   File: tools/package.py
# Usage:   pio run && python3 tools/package.py      -> dist/*.bin
# ================================================================================
import os, re, subprocess, sys
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."); P = os.path.expanduser("~/.platformio/packages")
ver = open(R + "/VERSION").read().strip()
br = subprocess.run(["git", "-C", R, "branch", "--show-current"], capture_output=True, text=True).stdout.strip()
tail = "" if br in ("main", "") else "-" + re.sub(r"[^A-Za-z0-9._-]", "-", br)
os.makedirs(R + "/dist", exist_ok=True)
for env in ("cyd_st7789", "cyd_ili9341", "cyd_st7789_bl27", "cyd_ili9341_bl27"):
    b = f"{R}/.pio/build/{env}"
    if not os.path.exists(b + "/firmware.bin"): print("skipped, not built:", env); continue
    out = f"{R}/dist/dpx_cyd_wled_remote-{env}-v{ver}{tail}.bin"
    subprocess.run([sys.executable, P + "/tool-esptoolpy/esptool.py", "--chip", "esp32", "merge_bin", "-o", out, "--flash_mode", "dio", "--flash_freq", "40m", "--flash_size", "4MB",
        "0x1000", b + "/bootloader.bin", "0x8000", b + "/partitions.bin", "0xe000", P + "/framework-arduinoespressif32/tools/partitions/boot_app0.bin", "0x10000", b + "/firmware.bin"], check=True, stdout=subprocess.DEVNULL)
    print(os.path.relpath(out, R), os.path.getsize(out))

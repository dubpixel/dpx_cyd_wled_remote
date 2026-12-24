#!/usr/bin/env python3
# ================================================================================
# TOOL - WLED fixture extractor
# ================================================================================
# PROJECT: dpx_cyd_wled_remote
# File:    tools/extract_wled_fixtures.py
# Purpose: Pull the REAL effect names, effect metadata and palettes out of a WLED
#          source checkout, in the exact JSON shapes the firmware serves, so the
#          fake WLED server in test_e2e/ is not testing us against our own guesses.
# Usage:   git clone -b v0.15.3 https://github.com/wled/WLED /tmp/wled
#          python3 tools/extract_wled_fixtures.py /tmp/wled
# ================================================================================
import json, os, re, sys
src = os.path.join(sys.argv[1], "wled00")
rd = lambda f: open(os.path.join(src, f), encoding="utf-8", errors="replace").read()
out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "test_e2e", "fixtures")
fx_h, fx_c = rd("FX.h"), rd("FX.cpp")
ids = {m[1]: int(m[2]) for m in re.finditer(r"#define\s+(FX_MODE_\w+)\s+(\d+)", fx_h)}
count = int(re.search(r"#define\s+MODE_COUNT\s+(\d+)", fx_h)[1])
data = {m[1]: m[2] for m in re.finditer(r'_data_(\w+)\[\]\s*PROGMEM\s*=\s*"([^"]*)"', fx_c)}
modes = ["RSVD"] * count                              # same filler the firmware uses
for m in re.finditer(r"^\s*addEffect\((FX_MODE_\w+),\s*&\w+,\s*_data_(\w+)\)", fx_c, re.M):
    if ids[m[1]] < count: modes[ids[m[1]]] = data[m[2]]
modes[0] = data["FX_MODE_STATIC"]
eff = [m.split("@")[0] for m in modes]
fxd = [m.split("@", 1)[1] if "@" in m else "" for m in modes]
names = json.loads(re.search(r'JSON_palette_names\[\].*?R"=====\((.*?)\)====="', rd("FX_fcn.cpp"), re.S)[1])
pal_h = rd("palettes.h")
grad = {m[1]: [int(x, 0) for x in re.findall(r"0x[0-9a-fA-F]+|\d+", re.sub(r"//.*", "", m[2]))]
        for m in re.finditer(r"const byte\s+(\w+)\[\] PROGMEM\s*=\s*\{(.*?)\}\s*;", pal_h, re.S)}
order = re.findall(r"^\s*(\w+_gp)\b", re.search(r"gGradientPalettes\[\] PROGMEM = \{(.*?)\};", pal_h, re.S)[1], re.M)
# FastLED's built-in 16-entry palettes (ids 0, 6-12)
P = dict(
 party="5500AB 84007C B5004B E5001B E81700 B84700 AB7700 ABAB00 AB5500 DD2200 F2000E C2003E 8F0071 5F00A1 2F00D0 0007F9",
 cloud="0000FF 00008B 00008B 00008B 00008B 00008B 00008B 00008B 0000FF 00008B 87CEEB 87CEEB ADD8E6 FFFFFF ADD8E6 87CEEB",
 lava="000000 800000 000000 800000 8B0000 800000 8B0000 8B0000 8B0000 FF0000 FFA500 FFFFFF FFA500 FF0000 8B0000 000000",
 ocean="191970 00008B 191970 000080 00008B 0000CD 2E8B57 008080 5F9EA0 0000FF 008B8B 6495ED 7FFFD4 2E8B57 00FFFF 87CEFA",
 forest="006400 006400 556B2F 006400 008000 228B22 6B8E23 008000 2E8B57 66CDAA 32CD32 9ACD32 90EE90 7CFC00 66CDAA 228B22",
 rainbow="FF0000 D52A00 AB5500 AB7F00 ABAB00 56D500 00FF00 00D52A 00AB55 0056AA 0000FF 2A00D5 5500AB 7F0081 AB0055 D5002B",
 stripes="FF0000 000000 AB5500 000000 ABAB00 000000 00FF00 000000 00AB55 000000 0000FF 000000 5500AB 000000 AB0055 000000")
p16 = lambda k: [[i << 4] + list(bytes.fromhex(h)) for i, h in enumerate(P[k].split())]
pals = [p16("party"), ["r"] * 4, ["c1"], ["c1", "c1", "c2", "c2"], ["c3", "c2", "c1"],
        ["c1"] * 5 + ["c2"] * 5 + ["c3"] * 5 + ["c1"], p16("party"), p16("cloud"), p16("lava"),
        p16("ocean"), p16("forest"), p16("rainbow"), p16("stripes")]
for g in order:
    v = grad[g]; pals.append([v[i:i + 4] for i in range(0, len(v), 4)])
assert len(pals) == len(names), (len(pals), len(names))
ver = json.load(open(os.path.join(sys.argv[1], "package.json")))["version"]
json.dump(dict(source=f"WLED {ver} (wled/WLED, EUPL-1.2)", effects=eff, fxdata=fxd, palettes=names, palx=pals),
          open(os.path.join(out, "wled.json"), "w"), separators=(",", ":"))
print(ver, len(eff), "effects,", sum(map(len, fxd)), "B fxdata,", len(names), "palettes")

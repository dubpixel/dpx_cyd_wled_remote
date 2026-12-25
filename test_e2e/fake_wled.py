#!/usr/bin/env python3
# ================================================================================
# TEST - Fake WLED light
# ================================================================================
# PROJECT: dpx_cyd_wled_remote
# File:    test_e2e/fake_wled.py
# Purpose: A stand-in WLED on the local machine. Data (effects, palettes) is extracted
#          from the WLED source; behaviour follows wled00/json.cpp, ws.cpp and udp.cpp
#          of v0.15.3: selected-segment rules, fxdef, "[]" colour skipping, delayed
#          broadcasts, single live-view client, "p" heartbeat, 1450-byte frame limit.
#          It is NOT real WLED: anything the real firmware does differently from its
#          source as read here would not be caught.
# Usage:   python3 test_e2e/fake_wled.py --ip 127.0.0.2 --name Shelf   (stdlib only)
# ================================================================================
import argparse, asyncio, base64, colorsys, hashlib, json, math, os, random, socket, struct, time
FX = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "fixtures", "wled.json")))

class Light:
    def __init__(s, name="WLED", ip="127.0.0.1", leds=120, matrix=None, segs=1, lc=1, presets=True, flaky=0):
        s.name, s.ip, s.leds, s.matrix, s.lc, s.flaky = name, ip, leds, matrix, lc, flaky; s.refused = 0
        s.mac = hashlib.md5(ip.encode()).hexdigest()[:12]; s.t0 = time.time()
        s.st = dict(on=True, bri=128, transition=7, ps=-1, pl=-1, nl=dict(on=False, dur=60, mode=1, tbri=0, rem=-1), udpn=dict(send=False, recv=True), lor=0, mainseg=0, seg=[])
        n = leds // segs
        for i in range(segs):
            s.st["seg"].append(dict(id=i, start=i * n, stop=(i + 1) * n, len=n, grp=1, spc=0, of=0, on=True, frz=False, bri=255, cct=127, set=0,
                col=[[255, 160, 0], [0, 0, 0], [0, 0, 0]], fx=0, sx=128, ix=128, pal=0, c1=128, c2=128, c3=16, sel=True, rev=False, mi=False, o1=False, o2=False, o3=False, si=0, m12=0))
        if lc & 2: [c.append(0) for g in s.st["seg"] for c in g["col"]]
        s.pmt, s.presets = 1700000000, {"0": {}}
        if presets: s.presets.update({
            "1": dict(on=True, bri=90, seg=[dict(id=0, fx=0, col=[[255, 90, 10], [], []])], n="Warm work light"),
            "2": dict(on=True, bri=200, seg=[dict(id=0, fx=110, pal=51, sx=60)], n="Aurora wall"),
            "3": dict(on=True, bri=255, seg=[dict(id=0, fx=9, sx=200)], n="Party time \U0001F389"),
            "5": dict(playlist=dict(ps=[1, 2, 3], dur=[100, 100, 100], transition=7, repeat=0, end=0, r=0), on=True, n="Evening loop"),
            "7": dict(on=True, bri=40, seg=[dict(id=0, fx=0, col=[[60, 0, 255], [], []])], n="Caf\u00e9 bleu"),
            "9": {}, "12": dict(on=True, bri=128, seg=[dict(id=0, fx=66, pal=35)], ql="F", n="Fire \"real\" one")})
        s.ws, s.live, s.log, s.bcast, s.down, s.saves = set(), None, [], None, False, []
    def info(s):
        i = dict(ver="0.15.3", vid=2508020, cn="Kosen", release="ESP32", leds=dict(count=s.leds, pwr=470, fps=42, maxpwr=850, maxseg=32, bootps=0, seglc=[s.lc] * len(s.st["seg"]), lc=s.lc, rgbw=bool(s.lc & 2), wv=s.lc & 2, cct=s.lc & 4),
            str=False, name=s.name, udpport=21324, live=False, liveseg=-1, lm="", lip="", ws=len(s.ws), fxcount=187, palcount=71, cpalcount=0, maps=[dict(id=0)],
            wifi=dict(bssid="AA:BB:CC:DD:EE:FF", rssi=-58, signal=84, channel=6), fs=dict(u=20, t=983, pmt=s.pmt), ndc=1, arch="esp32", core="v4.4.6", freeheap=180000, uptime=int(time.time() - s.t0), brand="WLED", product="FOSS", mac=s.mac, ip=s.ip)
        if s.matrix: i["leds"]["matrix"] = dict(w=s.matrix[0], h=s.matrix[1])
        return i
    # ── deserializeState / deserializeSegment ──
    def apply(s, r, preset=False):
        st, before = s.st, json.dumps(s.st)
        if "nl" in r: st["nl"].update({k: v for k, v in r["nl"].items() if k in ("on", "dur", "mode", "tbri")})
        bri = r.get("bri", st["bri"] if st["on"] else 0); on = r.get("on", bri > 0)
        if bri: st["bri"] = bri
        st["on"] = (not st["on"]) if on == "t" else bool(on)
        seg = r.get("seg")
        if isinstance(seg, dict):
            t = [g for g in st["seg"] if g["id"] == seg["id"]] if "id" in seg else [g for g in st["seg"] if g["sel"]]
            for g in t: s.seg(g, seg)
        elif isinstance(seg, list):
            for i, e in enumerate(seg):
                for g in st["seg"]:
                    if g["id"] == e.get("id", i): s.seg(g, e)
        if "ps" in r and not preset:
            p = s.presets.get(str(r["ps"]))
            if p:
                if "playlist" in p: st["pl"] = r["ps"]; p = s.presets[str(p["playlist"]["ps"][0])]
                s.apply(p, True); st["ps"] = r["ps"]; return True
        if json.dumps(st) != before and not preset: st["ps"] = -1
        changed = json.dumps(st) != before
        if not preset: s.presetCommands(r)
        return changed
    # ── psave / pdel (json.cpp deserializeState -> presets.cpp savePreset / deletePreset) ──
    # No "o" key = snapshot the live state (ib: include brightness, sb: include segment bounds). With "o" the
    # API object itself is stored. Names are cut to 32 bytes, an unnamed save is "Preset N". A save bumps
    # fs.pmt and, like the real thing, does NOT by itself broadcast state.
    def presetCommands(s, r):
        n = r.get("psave", 0)
        if isinstance(n, int) and 0 < n < 251:
            name = (r["n"] if isinstance(r.get("n"), str) else "Preset %d" % n).encode()[:32].decode(errors="ignore")
            if "o" in r:
                p = {k: v for k, v in r.items() if k not in ("o", "v", "time", "error", "psave")}; p.setdefault("n", name)
            else:
                st = s.st; p = dict(on=st["on"])
                if r.get("ib"): p["bri"] = st["bri"]
                keep = ("fx", "sx", "ix", "pal", "c1", "c2", "c3", "col", "on", "bri", "cct")
                p["seg"] = [dict({"id": g["id"]}, **({"start": g["start"], "stop": g["stop"]} if r.get("sb") else {}), **{k: g[k] for k in keep if k in g}) for g in st["seg"]]
                p["n"] = name
            if isinstance(r.get("ql"), str): p["ql"] = r["ql"][:8]
            s.presets[str(n)] = p; s.pmt += 1; s.saves.append(n)
        d = r.get("pdel", 0)
        if isinstance(d, int) and 0 < d < 251 and str(d) in s.presets: s.presets[str(d)] = {}; s.pmt += 1
    def seg(s, g, e):
        for i, c in enumerate(e.get("col", [])[:3]):
            if isinstance(c, list) and c: v = (c + [0, 0, 0, 0])[:4]; g["col"][i] = v if s.lc & 2 else v[:3]
        if "fx" in e and 0 <= e["fx"] < 187:
            if e["fx"] != g["fx"] and e.get("fxdef"):
                d = (FX["fxdata"][e["fx"]].split(";") + [""] * 5)[4]; kv = dict(x.split("=") for x in d.split(",") if "=" in x)
                for k, z in (("sx", 128), ("ix", 128), ("c1", 128), ("c2", 128), ("c3", 16)): g[k] = int(kv.get(k, z))
                if "pal" in kv: g["pal"] = int(kv["pal"])
            g["fx"] = e["fx"]
        for k in ("sx", "ix", "c1", "c2", "pal", "cct", "bri"):
            if k in e: assert 0 <= e[k] <= 255, (k, e[k]); g[k] = e[k]
        if "c3" in e: assert 0 <= e["c3"] <= 31; g["c3"] = e["c3"]
        for k in ("sel", "on"):
            if k in e: g[k] = bool(e[k])
    # ── something nice to look at ──
    def frame(s):
        w, h = s.matrix or (s.leds, 1); w2, out = min(w * h, 1024), bytearray(); t = time.time()
        if s.matrix: out += bytes([76, 2, w, h])
        else: out += bytes([76, 1])
        for i in range(w2):
            g = next((g for g in s.st["seg"] if g["start"] <= i < g["stop"]), s.st["seg"][0]); c = g["col"][0][:3]
            x, y = i % w, i // w; u = (x / w + y * .06 + t * (g["sx"] + 10) / 900) % 1; p = FX["palx"][g["pal"]] if g["pal"] < 71 else None
            if g["fx"] == 0: pass
            elif p and isinstance(p[0], list):
                q = u * 255; a = [z for z in p if z[0] <= q][-1]; b = next((z for z in p if z[0] > q), p[-1]); f = (q - a[0]) / max(1, b[0] - a[0]); c = [a[k] + (b[k] - a[k]) * f for k in (1, 2, 3)]
                k = .55 + .45 * math.sin(6.28 * (x / w * 3 - t * .4 + y * .2)); c = [z * k for z in c]
            else: c = [255 * z for z in colorsys.hsv_to_rgb(u, 1, 1)]
            on = s.st["on"] and g["on"]; out += bytes(int(max(0, min(255, z))) if on else 0 for z in c)
        return bytes(out)
    # ── sockets ──
    async def http(s, r, w):
        try:
            head = (await r.readuntil(b"\r\n\r\n")).decode(); m, path, _ = head.split("\r\n")[0].split(" "); hs = {k.lower(): v.strip() for k, _, v in (l.partition(":") for l in head.split("\r\n")[1:])}
            if s.down: w.close(); return
            if path == "/ws": return await s.wsock(r, w, hs)
            body = await r.readexactly(int(hs.get("content-length", 0))); p, _, q = path.partition("?")
            def send(o, code="200 OK", chunked=False):
                b = o if isinstance(o, bytes) else json.dumps(o, separators=(",", ":"), ensure_ascii=False).encode()
                w.write(f"HTTP/1.1 {code}\r\nContent-Type: application/json\r\nConnection: close\r\n".encode() + (b"Transfer-Encoding: chunked\r\n\r\n" if chunked else f"Content-Length: {len(b)}\r\n\r\n".encode()))
                if chunked:
                    for i in range(0, len(b), 700): c = b[i:i + 700]; w.write(f"{len(c):x}\r\n".encode() + c + b"\r\n")
                    w.write(b"0\r\n\r\n")
                else: w.write(b)
            # At most 5 refusals in a row: a real light isn't that unlucky, and the remote gives up after 7.
            s.refused = s.refused + 1 if s.flaky and p.startswith("/json/") and s.refused < 5 and random.random() < s.flaky else 0
            if s.refused: send({"error": 3}, "503 Service Unavailable")
            elif m == "POST" and p.startswith("/json"): d = json.loads(body); s.log.append(d); s.change(d); send({"success": True})
            elif p == "/json/eff": send(FX["effects"], chunked=True)
            elif p == "/json/fxdata": send(FX["fxdata"], chunked=True)
            elif p == "/json/pal": send(FX["palettes"])
            elif p == "/json/palx":
                n = int(q.split("=")[1]); send({"m": 8, "p": {str(i): FX["palx"][i] for i in range(n * 8, min(71, n * 8 + 8))}})
            elif p == "/json/si": send({"state": s.st, "info": s.info()})
            elif p == "/json/state": send(s.st)
            elif p == "/json/nodes": send({"nodes": [dict(name=o.name, type=32, ip=o.ip, age=1, vid=2508020) for o in s.peers if o is not s]})
            elif p == "/presets.json": send(s.presets) if len(s.presets) > 1 else send(b"Not found", "404 Not Found")
            else: send(b"Not found", "404 Not Found")
            await w.drain(); w.close()
        except (asyncio.IncompleteReadError, ConnectionError): w.close()
    peers = []
    def change(s, d):
        if s.apply(d) and not s.bcast: s.bcast = asyncio.get_running_loop().call_later(.5, s.broadcast)
    def broadcast(s): s.bcast = None; [s.text(w, {"state": s.st, "info": s.info()}) for w in list(s.ws)]
    def text(s, w, o): b = o.encode() if isinstance(o, str) else json.dumps(o, separators=(",", ":"), ensure_ascii=False).encode(); s.send(w, 1, b)
    def send(s, w, op, b):
        try: w.write(bytes([0x80 | op]) + (bytes([len(b)]) if len(b) < 126 else b"\x7e" + struct.pack(">H", len(b))) + b)
        except ConnectionError: pass
    async def wsock(s, r, w, hs):
        k = base64.b64encode(hashlib.sha1((hs["sec-websocket-key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        w.write(f"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {k}\r\n\r\n".encode())
        s.ws.add(w); s.text(w, {"state": s.st, "info": s.info()})
        try:
            while True:
                a, b = await r.readexactly(2); n = b & 127; assert b & 128, "client frames must be masked"
                if n == 126: n = struct.unpack(">H", await r.readexactly(2))[0]
                assert n <= 1450, "WLED can't take split frames"
                mk = await r.readexactly(4); d = bytes(c ^ mk[i & 3] for i, c in enumerate(await r.readexactly(n)))
                if a & 15 == 8: break
                if a & 15 != 1: continue
                if n < 10 and d[:1] == b"p": s.text(w, "pong"); continue
                j = json.loads(d); s.log.append(j)
                if j == {"v": True}: s.text(w, {"state": s.st, "info": s.info()})
                elif "lv" in j: s.live = w if j["lv"] else None
                else: s.change(j); s.text(w, {"success": True}) if not s.bcast else None
        except (asyncio.IncompleteReadError, ConnectionError): pass
        finally:
            s.ws.discard(w); s.live = None if s.live is w else s.live; w.close()
    async def run(s, port=80, beacon=None):
        s.srv = await asyncio.start_server(s.http, s.ip, port)
        u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); n = 0
        while True:
            await asyncio.sleep(.04); n += 1
            if s.live and not s.down and s.live.transport.get_write_buffer_size() == 0: s.send(s.live, 2, s.frame())
            if beacon and n % 25 == 0: u.sendto(b"\xff\x01" + socket.inet_aton(s.ip) + s.name.encode()[:32].ljust(32, b"\0") + bytes([32 | 128 * s.st["on"], int(s.ip.split(".")[3])]) + struct.pack("<I", 2508020), beacon)
    def kill(s): [w.transport.abort() for w in list(s.ws)]

if __name__ == "__main__":
    a = argparse.ArgumentParser(); a.add_argument("--ip", default="127.0.0.1"); a.add_argument("--port", type=int, default=80); a.add_argument("--name", default="WLED"); a.add_argument("--matrix"); a = a.parse_args()
    m = tuple(map(int, a.matrix.split("x"))) if a.matrix else None
    l = Light(a.name, a.ip, leds=m[0] * m[1] if m else 120, matrix=m); asyncio.run(l.run(a.port, ("127.0.0.1", 65506)))

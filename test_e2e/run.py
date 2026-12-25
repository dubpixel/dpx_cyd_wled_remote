#!/usr/bin/env python3
# ================================================================================
# TEST - End to end: press the real UI, check what the light received
# ================================================================================
# PROJECT: dpx_cyd_wled_remote   File: test_e2e/run.py
# Usage:   make -C sim && python3 test_e2e/run.py [name ...]
#          SIM_BIN=sim/build-san/sim python3 test_e2e/run.py     (ASan + UBSan)
# Each test gets its own loopback subnet, so they all run at once.
# ================================================================================
import random, re, shutil, subprocess, sys, tempfile, time, traceback
from concurrent.futures import ProcessPoolExecutor
from rig import *

TESTS = {}
def test(f): TESTS[f.__name__] = f; return f
ip = lambda n, i: f"127.0.{n}.{i}"
def connected(c, **k): return c.wait(lambda s: s["online"] and s["palLoaded"] >= 71 and s["effects"] == 187 and not s["busy"], 25, "a loaded light")
def one(n, **k):
    l = Light("Shelf", ip(n, 2), **k); r = Rig(l); c = r.sim(SIM_WIFI="up", SIM_MDNS=r.mdns()); c.wait(lambda s: s["screen"] == "home" and s["online"], 12, "auto-connect"); connected(c); return l, r, c
def light_sees(fn, what, t=4):
    end = time.time() + t
    while time.time() < end:
        if fn(): return
        time.sleep(.03)
    raise AssertionError("light never saw: " + what)
def tab(c, i): c.tap(32 + 64 * i, 218)
seg = lambda l, i=0: l.st["seg"][i]

@test
def onboarding(n):
    a, b = Light("Shelf", ip(n, 2)), Light("Desk", ip(n, 3)); r = Rig(a, b); kv = tempfile.mkdtemp()
    c = r.sim(SIM_KV=kv, SIM_MDNS=r.mdns()); c.wait(lambda s: s["screen"] == "keys"); time.sleep(.3)   # fresh unit: straight to the name
    type_text(c, "Studio 5G"); c.tap(278, 214); time.sleep(.3)
    type_text(c, "nope"); c.tap(278, 214); c.wait(lambda s: s["wifi"] == 3, what="rejected password"); assert c.state()["screen"] == "wifi"
    time.sleep(.6); c.tap(100, 65); type_text(c, "Studio 5G"); c.tap(278, 214); time.sleep(.3); type_text(c, "Blink-182!"); c.tap(278, 214)
    c.wait(lambda s: s["screen"] == "lights" and s["lights"] == 2, what="both lights listed"); c.tap(100, 112); s = connected(c); assert s["name"] == "Desk", s; assert s["screen"] == "home"
    c.close(); c = r.sim(SIM_KV=kv)                 # power cycle: straight back, no setup
    s = c.wait(lambda s: s["online"], 8); assert s["name"] == "Desk"; s = c.wait(lambda s: s["screen"] == "home"); c.close(); shutil.rmtree(kv); r.close()

@test
def controls(n):
    l, r, c = one(n); st = l.st
    c.tap(36, 167); light_sees(lambda: not st["on"], "power off"); c.tap(36, 167); light_sees(lambda: st["on"], "power on")
    before = len(l.log); c.drag(200, 166, 300, 166, 600); light_sees(lambda: st["bri"] >= 250, "full brightness"); sent = [x for x in l.log[before:] if "bri" in x]
    assert 3 <= len(sent) <= 12, f"{len(sent)} commands for a 0.6 s drag"; assert [x["bri"] for x in sent] == sorted(x["bri"] for x in sent)
    time.sleep(2.2); assert abs(c.state()["bri"] - st["bri"]) == 0
    c.drag(200, 166, 72, 166, 200); light_sees(lambda: st["bri"] <= 3 and st["on"], "minimum, still on")
    tab(c, 1); c.tap(94, 104 - 80); light_sees(lambda: seg(l)["col"][0][2] > 200 or seg(l)["col"][0][0] > 90, "wheel top"); h = seg(l)["col"][0]; assert h[1] < 60 and h[2] > 200, h      # 12 o'clock = 270 deg = violet
    c.tap(251, 30); c.tap(208, 133); light_sees(lambda: seg(l)["col"][1] == [255, 24, 0], "red into slot 2"); assert seg(l)["col"][0] == h
    tab(c, 2); assert c.state()["screen"] == "effects"; c.tap(60, 65); light_sees(lambda: seg(l)["fx"] == 27, "Android (first after Solid)")
    time.sleep(.8); c.drag(220, 150, 220, 40, 300); light_sees(lambda: seg(l)["sx"] > 240, "speed up"); c.tap(284, 185); light_sees(lambda: seg(l)["ix"] < 12, "width down")
    tab(c, 3); c.drag(150, 180, 150, 60, 250, .9); c.tap(150, 100); light_sees(lambda: seg(l)["pal"] > 0, "palette"); time.sleep(.3); assert c.state()["pal"] == seg(l)["pal"]
    tab(c, 4); c.tap(230, 30); light_sees(lambda: st["ps"] == 2, "preset 2"); s = c.wait(lambda s: s["ps"] == 2 and s["effect"] == FXNAME(110)); assert s["bri"] == 200
    tab(c, 0); c.drag(200, 70, 80, 70, 200); light_sees(lambda: st["ps"] == 3, "swipe = next preset")
    c.tap(294, 18); light_sees(lambda: st["nl"]["on"], "sleep timer"); c.tap(294, 18); light_sees(lambda: not st["nl"]["on"], "sleep timer off"); c.close(); r.close()
def FXNAME(i): from fake_wled import FX; return FX["effects"][i]

@test
def scrolling(n):
    l, r, c = one(n); tab(c, 2); c.drag(80, 180, 80, 30, 120, .1); fx = seg(l)["fx"]; time.sleep(1.5); assert seg(l)["fx"] == fx, "a flick must not select"
    c.drag(172, 20, 172, 194, 400); c.tap(60, 180); light_sees(lambda: seg(l)["fx"] == 1 or FXNAME(seg(l)["fx"])[0] in "TW", "last effect via the rail"); last = seg(l)["fx"]; assert FXNAME(last)[0] == "W", FXNAME(last)
    tab(c, 0); time.sleep(2); tab(c, 2); c.tap(60, 180); time.sleep(.5); assert seg(l)["fx"] == last, "list reopens at the current effect"; c.close(); r.close()

@test
def segments(n):
    l, r, c = one(n, segs=3); assert c.state()["seg"] == -1
    c.tap(278, 18); light_sees(lambda: [g["sel"] for g in l.st["seg"]] == [True, False, False], "only segment 0"); c.tap(278, 18); light_sees(lambda: [g["sel"] for g in l.st["seg"]] == [False, True, False], "only segment 1")
    tab(c, 1); c.tap(208, 170); light_sees(lambda: seg(l, 1)["col"][0] == [0, 208, 255], "cyan on 1"); assert seg(l, 0)["col"][0] == [255, 160, 0] == seg(l, 2)["col"][0]
    tab(c, 0); c.tap(278, 18); c.tap(278, 18); light_sees(lambda: all(g["sel"] for g in l.st["seg"]), "all again"); c.close(); r.close()

@test
def rgbw(n):
    l, r, c = one(n, lc=7); tab(c, 1); c.drag(210, 130, 304, 130, 200); light_sees(lambda: seg(l)["col"][0][3] >= 250, "white channel"); assert seg(l)["col"][0][:3] == [255, 160, 0]
    c.drag(250, 174, 202, 174, 200); light_sees(lambda: seg(l)["cct"] <= 6, "warm"); c.close(); r.close()

@test
def save_preset(n):
    """Presets > Save current: first free slot, typed name, no overwrite, cancel is free, list refreshes."""
    l, r, c = one(n); tab(c, 4); c.wait(lambda s: s["screen"] == "presets" and s["presets"] == 6); time.sleep(.3)
    r.call(l.log.clear); c.tap(80, 30); c.wait(lambda s: s["screen"] == "keys"); c.tap(94, 214)            # Cancel sits next to 123, away from Shift
    c.wait(lambda s: s["screen"] == "presets"); time.sleep(.3); assert not l.saves and not any("psave" in d for d in l.log), "cancel must not save"
    c.tap(80, 30); c.wait(lambda s: s["screen"] == "keys")
    for _ in range(12): c.tap(296, 160, .05)                                                                 # clear the prefilled effect name
    type_text(c, "late show"); c.tap(278, 214)
    c.wait(lambda s: s["presets"] == 7, 6, "list refresh after save"); assert l.saves == [4], l.saves        # 1-3 are taken, 4 is the first free slot
    assert l.presets["4"]["n"] == "late show" and l.presets["4"]["bri"] == 128 and set(l.presets) >= {"1", "2", "3", "5", "7", "12"}
    assert any(d.get("psave") == 4 and d.get("ib") and d.get("sb") and "o" not in d for d in l.log)
    c.wait(lambda s: "Saved preset 4" in s["toast"], 3, "confirmation toast"); c.close(); r.close()

@test
def follows_other_clients(n):
    l, r, c = one(n); r.call(l.change, {"on": True, "bri": 33, "seg": {"fx": 9}}); s = c.wait(lambda s: s["bri"] == 33 and s["effect"] == "Rainbow", 3)
    c.cmd("drag 80 166 250 166 1500"); c.expect("OK"); lows = []                       # someone else fights our drag
    for _ in range(12): r.call(l.broadcast); lows.append(c.state()["bri"]); time.sleep(.1)
    assert lows == sorted(lows), f"slider jumped backwards: {lows}"
    l.presets["20"] = dict(on=True, n="New one"); l.pmt += 5; r.call(l.broadcast); c.wait(lambda s: s["presets"] == 7, 5, "preset list refresh"); c.close(); r.close()

@test
def survives_dropouts(n):
    l, r, c = one(n, flaky=.35); r.call(l.kill); c.wait(lambda s: not s["online"], 3); c.wait(lambda s: s["online"], 5, "reconnect"); assert c.state()["effects"] == 187
    l.down = True; r.call(l.kill); time.sleep(3); s = c.state(); assert not s["online"]; c.shot(); l.down = False; c.wait(lambda s: s["online"], 15, "back after outage")
    c.tap(36, 167); light_sees(lambda: not l.st["on"], "still in control"); c.close(); r.close()

@test
def everything_off(n):
    ls = [Light(f"L{i}", ip(n, i)) for i in (2, 3, 4)]; r = Rig(*ls); c = r.sim(SIM_WIFI="up", SIM_MDNS=r.mdns()); c.wait(lambda s: s["screen"] == "lights" and s["lights"] == 3); c.tap(100, 65); connected(c)
    c.tap(40, 18); c.tap(55, 220); light_sees(lambda: not any(l.st["on"] for l in ls), "all off"); c.tap(160, 220); light_sees(lambda: all(l.st["on"] for l in ls), "all on")
    c.tap(280, 112); light_sees(lambda: not ls[1].st["on"], "just L3 off"); assert ls[0].st["on"] and ls[2].st["on"]
    ls[2].down = True; c.tap(280, 160); c.wait(lambda s: "Can't reach L4" in s["toast"], 12); c.close(); r.close()

@test
def finds_lights(n):
    a, b = Light("Beacon only", ip(n, 2)), Light("Peer", ip(n, 3)); r = Rig(a, b, beacon=False); r.call(lambda: r.tasks[0].cancel()); a.srv.close(); time.sleep(.1)
    r.tasks[0] = asyncio.run_coroutine_threadsafe(a.run(80, ("127.0.0.1", 65506)), r.loop)
    kv = tempfile.mkdtemp(); c = r.sim(SIM_WIFI="up", SIM_KV=kv); c.wait(lambda s: s["online"] and s["name"] == "Beacon only", 12, "UDP beacon"); c.wait(lambda s: s["lights"] == 1 and s["screen"] == "home"); c.tap(40, 18); c.wait(lambda s: s["lights"] == 2, 5, "peer via /json/nodes"); c.close()
    m = Light("Beacon only", ip(n, 9)); m.mac = a.mac; r2 = Rig(m); a.down = True; r.call(a.kill); r.tasks[0].cancel()                                 # DHCP gave it a new address
    c = r.sim(SIM_KV=kv, SIM_MDNS=r2.mdns()); s = c.wait(lambda s: s["online"], 12, "followed the light to its new IP"); assert s["host"] == m.ip and s["lights"] == 2; c.close(); shutil.rmtree(kv); r2.close()

@test
def add_by_ip(n):
    l = Light("Hidden", ip(n, 2)); r = Rig(l); c = r.sim(SIM_WIFI="up"); c.wait(lambda s: s["screen"] == "lights"); time.sleep(.3); c.tap(265, 220); assert c.state()["screen"] == "keys"
    for ch in l.ip: r_ = 0 if ch.isdigit() else 2; c.tap("1234567890".index(ch) * 32 + 16, 58, 0) if not r_ else c.tap(64, 162, 0)
    c.tap(278, 214); c.wait(lambda s: s["online"] and s["name"] == "Hidden", 8); c.close(); r.close()

@test
def ambient_mode(n):
    l, r, c = one(n); kv = tempfile.mkdtemp(); c.close(); open(kv + "/settings", "w").write("2,0,1,0,0"); c = r.sim(SIM_WIFI="up", SIM_KV=kv, SIM_MDNS=r.mdns()); connected(c); c.wait(lambda s: s["screen"] == "ambient", 8)
    bri = l.st["bri"]; c.tap(300, 166); assert c.state()["screen"] == "home"; assert l.st["bri"] == bri and l.st["on"], "the waking touch must not press anything"; c.close(); r.close()

@test
def calibration(n):
    l, r, c = one(n); kv = tempfile.mkdtemp(); c.close(); c = r.sim(SIM_WIFI="up", SIM_KV=kv, SIM_MDNS=r.mdns()); connected(c); time.sleep(1.5); c.tap(40, 18); c.tap(290, 18); c.drag(100, 200, 100, 60, 200, 1); c.tap(100, 135); assert c.state()["screen"] == "calib", c.state()["screen"]; time.sleep(.2)
    for x, y in ((24, 24), (296, 24), (24, 216), (296, 216)): c.drag(x, y, x, y, 200, .1)
    c.wait(lambda s: s["screen"] == "settings", 3); v = list(map(int, open(kv + "/cal").read().split(","))); assert all(abs(a - b) < 15 for a, b in zip(v, (400, 3600, 600, 3240))), v; c.close(); r.close()

def open_sounds(c):
    c.tap(40, 18); c.tap(290, 18); c.drag(100, 200, 100, 60, 200, 1); [c.tap(100, 218, .05) for _ in range(3)]; time.sleep(.2); assert c.state()["screen"] == "sounds", c.state()["screen"]

@test
def sound_page(n):
    kv = tempfile.mkdtemp(); l = Light("Shelf", ip(n, 2)); r = Rig(l); c = r.sim(SIM_WIFI="up", SIM_KV=kv, SIM_MDNS=r.mdns()); c.wait(lambda s: s["screen"] == "home" and s["online"], 12); time.sleep(1); open_sounds(c)
    for x, y, name, dur in ((80, 76, "on", 1.7), (240, 76, "off", 1.7), (80, 138, "select", .6), (240, 138, "fart", 1.2)):
        t = time.time(); c.tap(x, y, 0); assert c.state()["sound"] == name, name; c.wait(lambda s: s["sound"] == "none", 4); assert abs(time.time() - t - dur) < .4, (name, time.time() - t)
    c.tap(160, 200); assert c.state()["sound"] == "forelle"; c.tap(80, 76); assert c.state()["sound"] == "on", "one replaces the other"; c.tap(80, 76); assert c.state()["sound"] == "none", "tap again stops"
    c.tap(160, 200); c.tap(290, 18); assert open(kv + "/vol").read() == "0", "volume wraps and is saved"; assert c.state()["sound"] == "forelle"
    c.tap(20, 18); c.tap(20, 18); c.tap(20, 18); assert c.state()["screen"] == "home"; c.tap(36, 167); light_sees(lambda: not l.st["on"], "lights still work"); assert c.state()["sound"] == "forelle", "plays on in the background"; c.cmd("sound stop"); c.expect("OK"); assert c.state()["sound"] == "none"
    c.close(); shutil.rmtree(kv); r.close()

@test
def matrix_lights(n):
    l, r, c = one(n, leds=256, matrix=(32, 8)); im = c.shot(); assert sum(1 for x in range(320) if im.getpixel((x, 60)) != im.getpixel((x, 59))) > 20, "no pixel grid drawn"; c.close(); r.close()

@test
def home_animation_rate(n):
    """Issue #7: a running effect must not repaint the Home band every 33 ms, and the band must still settle on the right colour."""
    l, r, c = one(n); r.call(l.change, {"on": True, "seg": {"fx": 9}}); time.sleep(2)
    a = c.state()["band"]; time.sleep(5); b = c.state()["band"]; assert (b - a) / 5 <= 16, f"{(b - a) / 5:.1f} band repaints/s with an effect running"
    r.call(l.change, {"seg": {"fx": 0}}); time.sleep(3); a = c.state()["band"]; time.sleep(2); assert c.state()["band"] == a, "band keeps repainting on a still colour"
    px = c.shot().getpixel((160, 50)); assert px[0] > 100 and px[0] > px[2] * 2, f"orange light shows {px} (red/blue swapped?)"
    c.close(); r.close()

@test
def nothing_stale_on_glass(n):
    """Dirty-rectangle painting must leave the panel identical to a full redraw."""
    l, r, c = one(n)
    def same(where):
        for _ in range(30):
            c.cmd("panel"); p = c.expect("PANEL")
            if p == "PANEL 0": return
            time.sleep(.1)                          # let easing settle; the light is Solid
        raise AssertionError(f"{where}: {p} stale pixels")
    for i, t in enumerate(("home", "color", "effects", "palettes", "presets")): tab(c, i); same(t)
    c.tap(80, 30); c.wait(lambda s: s["screen"] == "keys"); same("preset name keys"); c.tap(94, 214); c.wait(lambda s: s["screen"] == "presets"); same("after cancel")
    tab(c, 2); c.drag(80, 180, 80, 60, 150, 1); same("scrolled effects"); tab(c, 0); c.drag(100, 166, 290, 166, 300); same("home after drag"); c.tap(294, 18); time.sleep(3); same("after toast"); c.tap(36, 167); same("off")
    c.tap(40, 18); time.sleep(1.5); same("lights"); c.tap(290, 18); same("settings"); c.tap(20, 18); c.tap(20, 18); open_sounds(c); same("sounds"); c.tap(80, 138); c.wait(lambda s: s["sound"] == "none"); same("sounds after playing"); c.close(); r.close()

@test
def monkey(n):
    """45 s of random mashing across a flaky light, a matrix and dropouts."""
    ls = [Light("A", ip(n, 2), segs=4, flaky=.2, lc=7), Light("B", ip(n, 3), leds=256, matrix=(16, 16)), Light("C", ip(n, 4), presets=False)]; r = Rig(*ls); c = r.sim(SIM_WIFI="up", SIM_MDNS=r.mdns()); rnd = random.Random(int(os.environ.get("SEED", 1))); seen = set(); end = time.time() + 45
    while time.time() < end:
        x, y = rnd.randrange(320), rnd.randrange(240); k = rnd.random()
        if k < .6: c.tap(x, y, .02)
        elif k < .97: c.drag(x, y, rnd.randrange(320), rnd.randrange(240), rnd.randrange(30, 300), .02)
        else: r.call(rnd.choice(ls).kill)
        s = c.state(); seen.add(s["screen"])
        if s["screen"] in ("keys", "wifi") and rnd.random() < .5: c.tap(30, 220 if s["screen"] == "keys" else 20, .02)
        if s["screen"] == "calib": [c.drag(x, y, x, y, 120, .03) for x, y in ((24, 24), (296, 24), (24, 216), (296, 216))]
        if s["wifi"] in (0, 3): c.cmd("wifi Studio 5G\tBlink-182!"); c.expect("OK")
    assert len(seen) >= 8, seen; assert c.close() == 0; r.close()

def go(a):
    n, name = a; t = time.time()
    try:
        isolate(); TESTS[name](n); return name, None, time.time() - t
    except Exception: return name, traceback.format_exc(limit=-4), time.time() - t
def isolate():
    """Own network namespace: beacons are broadcasts and would leak between tests."""
    os.unshare(os.CLONE_NEWNET); subprocess.run(["ip", "link", "set", "lo", "up"], check=True)
if __name__ == "__main__":
    names = sys.argv[1:] or list(TESTS); bad = 0
    with ProcessPoolExecutor(6, max_tasks_per_child=1) as p:
        for name, err, dt in p.map(go, [(10 + list(TESTS).index(x), x) for x in names]): print(f"{'FAIL' if err else 'ok  '} {name}  {dt:.1f}s", flush=True); bad += bool(err); err and print(err)
    print(f"{len(names) - bad}/{len(names)} passed"); subprocess.run(["pkill", "-P", str(os.getpid())]); sys.exit(bad != 0)

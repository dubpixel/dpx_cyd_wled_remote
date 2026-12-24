# ================================================================================
# TEST - Rig: fake lights in a background thread + a simulator wired to them
# PROJECT: dpx_cyd_wled_remote   File: test_e2e/rig.py
# ================================================================================
import asyncio, os, sys, threading, time
H = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [H, os.path.join(H, "..", "tools")]
from fake_wled import Light
from cyd import Cyd

class Rig:
    """Loopback gives every light its own IP on the real port 80 (needs root, or
    net.ipv4.ip_unprivileged_port_start=0)."""
    def __init__(s, *lights, beacon=False):
        s.lights, s.loop, s.errors = lights, asyncio.new_event_loop(), []
        # An assertion inside a fake light (say, an oversized frame) must fail the test.
        s.loop.set_exception_handler(lambda _, c: s.errors.append(repr(c.get('exception') or c['message'])))
        for l in lights: l.peers = list(lights)
        async def boot(): s.tasks = [asyncio.create_task(l.run(80, ("127.0.0.1", 65506) if beacon else None)) for l in lights]; await asyncio.sleep(.1)
        threading.Thread(target=s.loop.run_forever, daemon=True).start()
        asyncio.run_coroutine_threadsafe(boot(), s.loop).result(5)
        for t in s.tasks:
            if t.done(): t.result()
    def call(s, fn, *a):
        async def go(): return fn(*a)
        return asyncio.run_coroutine_threadsafe(go(), s.loop).result(5)
    def mdns(s, *ls): return ";".join(f"{l.ip},{l.name},{l.mac}" for l in (ls or s.lights))
    def sim(s, **env): return Cyd(env={k: str(v) for k, v in env.items()}, sim=os.environ.get("SIM_BIN"))
    def close(s):
        async def stop():
            for l in s.lights: l.srv.close(); l.kill()
            for t in s.tasks: t.cancel()
        asyncio.run_coroutine_threadsafe(stop(), s.loop).result(5); time.sleep(.05); s.loop.call_soon_threadsafe(s.loop.stop)
        assert not s.errors, s.errors

ROWS = (("qwertyuiop", "asdfghjkl", "zxcvbnm"), ("1234567890", "-/:;()$&@", ".,?!'\"#"))
def type_text(c, text):
    """Press the on-screen keyboard one key at a time, switching pages and shift as a person would."""
    # Key centres follow Ui::keyRect: rows are 52 px tall from y=32, so centres are y=58/110/162/214.
    page = 1 if c.state().get("page") else 0
    for ch in text:
        low = ch.lower(); want = 0 if any(low in r for r in ROWS[0]) or ch == " " else 1
        if ch != " " and want != page: c.tap(94, 214, 0); page = want
        if ch != low: c.tap(24, 162, 0)
        if ch == " ": c.tap(180, 214, 0); continue
        r = next(i for i in range(3) if low in ROWS[page][i]); k = ROWS[page][r].index(low)
        c.tap((0, 16, 48)[r] + k * 32 + 16, 58 + r * 52, 0)

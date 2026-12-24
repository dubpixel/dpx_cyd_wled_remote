#!/usr/bin/env python3
# ================================================================================
# TOOL - See and press a CYD from a script
# ================================================================================
# PROJECT: dpx_cyd_wled_remote
# File:    tools/cyd.py
# Purpose: Client for the console protocol (lib/core/src/console.h). Talks to a real
#          CYD on a serial port or to the desktop simulator -- same commands.
# Needs:   Pillow; pyserial for a real device (pip install pillow pyserial)
# Usage:
#   tools/cyd.py --port /dev/cu.usbserial-110 state
#   tools/cyd.py --port auto shot:now.png tap:96,218 wait:0.5 shot:color.png
#   tools/cyd.py --sim state shot:home.png
# ================================================================================
import argparse, base64, json, os, queue, subprocess, sys, threading, time
from PIL import Image
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")

class Cyd:
    def __init__(self, port=None, sim=None, env=None, echo=False):
        self.lines, self.log, self.echo = queue.Queue(), [], echo
        if port:
            import serial
            from serial.tools import list_ports
            if port == "auto":
                c = [p.device for p in list_ports.comports() if p.vid in (0x1A86, 0x10C4, 0x0403)]
                if not c: sys.exit("No USB serial adapter found")
                port = c[0]
            # Leave DTR/RTS alone, or opening the port resets the board.
            self.s = serial.Serial(); self.s.port, self.s.baudrate, self.s.timeout = port, 115200, 0.5
            self.s.dtr = self.s.rts = False; self.s.open()
            self.write, self.read, self.p = self.s.write, self.s.readline, None
        else:
            self.p = subprocess.Popen([sim or os.path.join(ROOT, "sim/build/sim")], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                      bufsize=0, env={**os.environ, **(env or {})})
            out = os.fdopen(os.dup(self.p.stdout.fileno()), "rb")
            self.write, self.read = self.p.stdin.write, out.readline
        threading.Thread(target=self._pump, daemon=True).start()
    def _pump(self):
        while True:
            try: l = self.read()
            except Exception: return
            if not l:
                if self.p: return
                continue
            l = l.decode("utf-8", "replace").rstrip("\r\n"); self.log.append(l) if not l.startswith("S ") else None
            if self.echo and not l.startswith(("S ", "STATE")): print(l)
            self.lines.put(l)
    def cmd(self, c): self.write((c + "\n").encode())
    def expect(self, prefix, timeout=30):
        end = time.time() + timeout
        while time.time() < end:
            try: l = self.lines.get(timeout=max(.01, end - time.time()))
            except queue.Empty: break
            if l.startswith(prefix): return l
        raise TimeoutError(f"no '{prefix}' in {timeout}s; last lines: {self.log[-5:]}")
    def state(self): self.cmd("state"); return json.loads(self.expect("STATE ")[6:])
    def tap(self, x, y, settle=.25): self.cmd(f"tap {x} {y}"); self.expect("OK"); time.sleep(.1 + settle)
    def drag(self, x1, y1, x2, y2, ms=300, settle=.25): self.cmd(f"drag {x1} {y1} {x2} {y2} {ms}"); self.expect("OK"); time.sleep(ms / 1000 + settle)
    def shot(self, path=None, scale=1):
        self.cmd("shot"); self.expect("SHOT 320"); px = bytearray()
        for _ in range(30):
            b = base64.b64decode(self.expect("S ")[2:])
            for i in range(0, len(b), 3):
                v = b[i + 1] << 8 | b[i + 2]
                px += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)) * b[i]
        im = Image.frombytes("RGB", (320, 240), bytes(px))
        if path: im.resize((320 * scale, 240 * scale), Image.NEAREST).save(path)
        return im
    def wait(self, cond, timeout=10, what=""):
        end = time.time() + timeout; s = None
        while time.time() < end:
            s = self.state()
            if cond(s): return s
            time.sleep(.05)
        raise AssertionError(f"timed out waiting for {what or 'condition'}: {s}")
    def close(self):
        if self.p: self.p.stdin.close(); self.p.wait(5); return self.p.returncode
        self.s.close()

if __name__ == "__main__":
    a = argparse.ArgumentParser(); a.add_argument("--port"); a.add_argument("--sim", action="store_true"); a.add_argument("do", nargs="+")
    a = a.parse_args(); c = Cyd(port=None if a.sim else a.port or "auto", echo=True)
    for d in a.do:
        k, _, v = d.partition(":")
        if k == "state": print(json.dumps(c.state(), indent=1))
        elif k == "shot": c.shot(v or "cyd.png", 2); print("saved", v or "cyd.png")
        elif k == "tap": c.tap(*map(int, v.split(",")))
        elif k == "drag": c.drag(*map(int, v.split(",")))
        elif k == "wait": time.sleep(float(v))
        elif k == "raw": c.cmd(v.replace("\\t", "\t")); time.sleep(.3)
        else: sys.exit(f"unknown: {d}")

#!/usr/bin/env python3
"""
Record the RISC-V VP++ VNC framebuffer to a video (WebM/VP9 via ffmpeg), with scripted input.

    scripts/vnc-record.py out.webm [--duration 60] [--fps 15] [--crop game|full]
                          [--script "2:key:esc 4:key:enter 6:hold:up:3"] [--speedup 1]
                          [--until-close] [--port 5900]

Input script: whitespace-separated "<seconds>:<event>" items, seconds counted from the
connection; events:
    key:<name|char>         press and release (names: esc enter space up down left right ctrl shift tab)
    hold:<name|char>:<sec>  hold a key for <sec> seconds
    click:<x>,<y>           left click at framebuffer coordinates

The recorder samples the framebuffer at --fps (wall-clock) and pipes it to ffmpeg.
--speedup N writes the video with N times the frame rate (time-lapse for slow simulations).
--until-close keeps recording until the VP closes the connection (e.g. after a timedemo).

Low impact on the simulation: the VP serves VNC from its own libvncserver thread, and the simulated
time does not depend on it at all. To keep the wall-clock speed unaffected as well, the recorder
uses the VP's native RGB565 format (no conversion in the server), requests at most one update per
sampled frame, and re-executes itself and ffmpeg with lowest priority (nice 19), pinned to the CPUs
given by --cpus (default: the upper half of the host's CPUs; the VP is not pinned).
Benchmark runs (timedemo.py, bench-matrix.sh, profile runs) never record.
"""
import argparse
import os
import socket
import struct
import subprocess
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import importlib.util

_spec = importlib.util.spec_from_file_location(
    "vncshot", os.path.join(os.path.dirname(os.path.abspath(__file__)), "vnc-screenshot.py"))
vncshot = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(vncshot)
recv_exact, connect, KEYSYMS = vncshot.recv_exact, vncshot.connect, vncshot.KEYSYMS


class Recorder:
    def __init__(self, host, port, timeout):
        s = connect(host, port, timeout)
        version = recv_exact(s, 12)
        if not version.startswith(b"RFB "):
            raise RuntimeError(f"not a VNC server: {version!r}")
        s.sendall(b"RFB 003.008\n")
        ntypes = recv_exact(s, 1)[0]
        types = recv_exact(s, ntypes)
        if 1 not in types:
            raise RuntimeError(f"security type None not offered: {list(types)}")
        s.sendall(b"\x01")
        if struct.unpack(">I", recv_exact(s, 4))[0] != 0:
            raise RuntimeError("VNC security handshake failed")
        s.sendall(b"\x01")
        self.w, self.h = struct.unpack(">HH", recv_exact(s, 4))
        recv_exact(s, 16)
        (nl,) = struct.unpack(">I", recv_exact(s, 4))
        recv_exact(s, nl)
        # The VP's native format (RGB565 little endian): the server sends the framebuffer without
        # any pixel conversion, which keeps the extra host load of recording minimal.
        pf = struct.pack(">BBBBHHHBBB3x", 16, 16, 0, 1, 31, 63, 31, 11, 5, 0)
        s.sendall(struct.pack(">B3x", 0) + pf)
        s.sendall(struct.pack(">BxHi", 2, 1, 0))
        self.s = s
        self.lock = threading.Lock()
        self.fb = bytearray(self.w * self.h * 2)
        self.pending = False
        self.fb_lock = threading.Lock()
        self.closed = False
        self.updates = 0
        self.pending = True
        self._request(incremental=0)

    def _send(self, data):
        with self.lock:
            self.s.sendall(data)

    def _request(self, incremental=1):
        self._send(struct.pack(">BBHHHH", 3, incremental, 0, 0, self.w, self.h))

    def receive_loop(self):
        try:
            while True:
                t = recv_exact(self.s, 1)[0]
                if t == 0:
                    recv_exact(self.s, 1)
                    (n,) = struct.unpack(">H", recv_exact(self.s, 2))
                    for _ in range(n):
                        x, y, w, h, enc = struct.unpack(">HHHHi", recv_exact(self.s, 12))
                        if enc != 0:
                            raise RuntimeError(f"unexpected encoding {enc}")
                        data = recv_exact(self.s, w * h * 2)
                        with self.fb_lock:
                            for row in range(h):
                                o = ((y + row) * self.w + x) * 2
                                self.fb[o:o + w * 2] = data[row * w * 2:(row + 1) * w * 2]
                    self.updates += 1
                    # no new request here: the main loop asks for at most one update per sampled frame
                    self.pending = False
                elif t == 2:
                    continue
                elif t == 3:
                    recv_exact(self.s, 3)
                    (n,) = struct.unpack(">I", recv_exact(self.s, 4))
                    recv_exact(self.s, n)
                elif t == 1:
                    recv_exact(self.s, 1)
                    _, n = struct.unpack(">HH", recv_exact(self.s, 4))
                    recv_exact(self.s, n * 6)
                else:
                    raise RuntimeError(f"unexpected server message {t}")
        except (ConnectionError, OSError):
            pass
        self.closed = True

    def key(self, name, down):
        sym = KEYSYMS.get(name.lower(), ord(name[0]) if len(name) == 1 else None)
        if sym is None:
            raise ValueError(f"unknown key {name}")
        self._send(struct.pack(">BBxxI", 4, 1 if down else 0, sym))

    def click(self, x, y):
        self._send(struct.pack(">BBHH", 5, 1, x, y))
        time.sleep(0.2)
        self._send(struct.pack(">BBHH", 5, 0, x, y))


def parse_script(text):
    items = []
    for tok in text.split():
        t, _, ev = tok.partition(":")
        items.append((float(t), ev))
    return sorted(items)


def run_script(rec, items, t0):
    for t, ev in items:
        delay = t0 + t - time.monotonic()
        if delay > 0:
            time.sleep(delay)
        if rec.closed:
            return
        kind, _, arg = ev.partition(":")
        if kind == "key":
            rec.key(arg, True)
            time.sleep(0.2)
            rec.key(arg, False)
        elif kind == "hold":
            name, _, sec = arg.rpartition(":")
            rec.key(name, True)
            time.sleep(float(sec))
            rec.key(name, False)
        elif kind == "click":
            x, y = (int(v) for v in arg.split(","))
            rec.click(x, y)
        else:
            raise ValueError(f"unknown event {ev}")
        print(f"[{time.monotonic() - t0:7.1f}s] {ev}", flush=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("output")
    ap.add_argument("--host", default="localhost")
    ap.add_argument("--port", type=int, default=5900)
    ap.add_argument("--timeout", type=float, default=60.0, help="seconds to wait for the VNC server")
    ap.add_argument("--duration", type=float, default=60.0, help="recording length in wall-clock seconds")
    ap.add_argument("--until-close", action="store_true", help="record until the VP closes the connection")
    ap.add_argument("--fps", type=float, default=15.0, help="sampling rate (wall-clock)")
    ap.add_argument("--speedup", type=float, default=1.0, help="time-lapse factor of the output video")
    ap.add_argument("--crop", choices=["game", "full"], default="game",
                    help="game: the 640x480 Quake area; full: the whole 800x480 framebuffer")
    ap.add_argument("--script", default="", help="timed input events, see above")
    ap.add_argument("--crf", type=int, default=34)
    ap.add_argument("--cpus", default="", help="CPU list for recorder+ffmpeg (taskset), default: upper half")
    args = ap.parse_args()

    if not os.environ.get("VNC_RECORD_CHILD"):
        n = os.cpu_count() or 2
        cpus = args.cpus or f"{n // 2}-{n - 1}"
        env = dict(os.environ, VNC_RECORD_CHILD="1")
        os.execvpe("nice", ["nice", "-n", "19", "taskset", "-c", cpus, sys.executable, *sys.argv], env)

    rec = Recorder(args.host, args.port, args.timeout)
    t0 = time.monotonic()
    threading.Thread(target=rec.receive_loop, daemon=True).start()
    if args.script:
        threading.Thread(target=run_script, args=(rec, parse_script(args.script), t0), daemon=True).start()

    vf = "crop=640:480:80:0" if args.crop == "game" and rec.w == 800 else "null"
    out_fps = args.fps * args.speedup
    cmd = ["ffmpeg", "-loglevel", "error", "-y", "-threads", "2", "-f", "rawvideo", "-pix_fmt", "rgb565le",
           "-s", f"{rec.w}x{rec.h}", "-r", f"{out_fps:g}", "-i", "-", "-vf", vf,
           "-c:v", "libvpx-vp9", "-b:v", "0", "-crf", str(args.crf), "-row-mt", "0", "-threads", "2", "-deadline", "good",
           "-cpu-used", "4", "-pix_fmt", "yuv420p", args.output]
    ff = subprocess.Popen(cmd, stdin=subprocess.PIPE)

    frames = 0
    period = 1.0 / args.fps
    try:
        while True:
            now = time.monotonic() - t0
            if not args.until_close and now >= args.duration:
                break
            if rec.closed:
                break
            with rec.fb_lock:
                ff.stdin.write(rec.fb)
            if not rec.pending:
                rec.pending = True
                rec._request()
            frames += 1
            nxt = t0 + frames * period
            delay = nxt - time.monotonic()
            if delay > 0:
                time.sleep(delay)
    except KeyboardInterrupt:
        pass
    ff.stdin.close()
    ff.wait()
    print(f"saved {args.output}: {frames} frames, {time.monotonic() - t0:.1f} s wall-clock, "
          f"{rec.updates} VNC updates, x{args.speedup:g}")
    return ff.returncode


if __name__ == "__main__":
    sys.exit(main())

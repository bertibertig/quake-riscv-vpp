#!/usr/bin/env python3
"""
Take a screenshot of the RISC-V VP++ VNC framebuffer.

Minimal RFB 3.8 client (security type "None", raw encoding) so that no extra
dependencies besides Pillow are needed.

    scripts/vnc-screenshot.py out.png [--host localhost] [--port 5900] [--wait 0]
                                      [--send key:a click:100,200 key:esc]
"""
import argparse
import socket
import struct
import sys
import time

from PIL import Image


def recv_exact(sock, n):
    buf = bytearray()
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("VNC server closed the connection")
        buf += chunk
    return bytes(buf)


def connect(host, port, timeout):
    deadline = time.time() + timeout
    while True:
        try:
            return socket.create_connection((host, port), timeout=10)
        except OSError:
            if time.time() > deadline:
                raise
            time.sleep(0.5)


KEYSYMS = {"esc": 0xFF1B, "enter": 0xFF0D, "space": 0x20, "up": 0xFF52, "down": 0xFF54,
           "left": 0xFF51, "right": 0xFF53, "ctrl": 0xFFE3, "shift": 0xFFE1, "tab": 0xFF09}


def send_input(s, events):
    """events: list of 'key:<name|char>' or 'click:<x>,<y>' strings"""
    for ev in events:
        kind, _, arg = ev.partition(":")
        if kind == "key":
            sym = KEYSYMS.get(arg.lower(), ord(arg[0]) if len(arg) == 1 else None)
            if sym is None:
                raise ValueError(f"unknown key {arg}")
            s.sendall(struct.pack(">BBxxI", 4, 1, sym))  # KeyEvent down
            time.sleep(0.2)
            s.sendall(struct.pack(">BBxxI", 4, 0, sym))  # KeyEvent up
        elif kind == "click":
            x, y = (int(v) for v in arg.split(","))
            s.sendall(struct.pack(">BBHH", 5, 1, x, y))  # PointerEvent, left button down
            time.sleep(0.2)
            s.sendall(struct.pack(">BBHH", 5, 0, x, y))  # release
        else:
            raise ValueError(f"unknown event {ev}")
        time.sleep(0.5)


def screenshot(host, port, timeout, events=()):
    s = connect(host, port, timeout)

    # protocol version
    version = recv_exact(s, 12)
    if not version.startswith(b"RFB "):
        raise RuntimeError(f"not a VNC server: {version!r}")
    s.sendall(b"RFB 003.008\n")

    # security: pick "None" (1)
    ntypes = recv_exact(s, 1)[0]
    if ntypes == 0:
        (rlen,) = struct.unpack(">I", recv_exact(s, 4))
        raise RuntimeError("VNC handshake failed: " + recv_exact(s, rlen).decode(errors="replace"))
    types = recv_exact(s, ntypes)
    if 1 not in types:
        raise RuntimeError(f"security type None not offered: {list(types)}")
    s.sendall(b"\x01")
    (result,) = struct.unpack(">I", recv_exact(s, 4))
    if result != 0:
        raise RuntimeError("VNC security handshake failed")

    # ClientInit (shared) / ServerInit
    s.sendall(b"\x01")
    width, height = struct.unpack(">HH", recv_exact(s, 4))
    recv_exact(s, 16)  # server pixel format (we override it)
    (name_len,) = struct.unpack(">I", recv_exact(s, 4))
    recv_exact(s, name_len)

    # SetPixelFormat: 32 bpp, depth 24, little endian, true colour, RGB888 at shifts 16/8/0
    pf = struct.pack(">BBBBHHHBBB3x", 32, 24, 0, 1, 255, 255, 255, 16, 8, 0)
    s.sendall(struct.pack(">B3x", 0) + pf)
    # SetEncodings: raw only
    s.sendall(struct.pack(">BxHi", 2, 1, 0))
    # full, non-incremental update request
    s.sendall(struct.pack(">BBHHHH", 3, 0, 0, 0, width, height))

    img = Image.new("RGB", (width, height))
    while True:
        msg_type = recv_exact(s, 1)[0]
        if msg_type == 0:  # FramebufferUpdate
            recv_exact(s, 1)
            (nrects,) = struct.unpack(">H", recv_exact(s, 2))
            for _ in range(nrects):
                x, y, w, h, enc = struct.unpack(">HHHHi", recv_exact(s, 12))
                if enc != 0:
                    raise RuntimeError(f"unexpected encoding {enc}")
                data = recv_exact(s, w * h * 4)
                img.paste(Image.frombytes("RGB", (w, h), data, "raw", "BGRX"), (x, y))
            break
        elif msg_type == 2:  # Bell
            continue
        elif msg_type == 3:  # ServerCutText
            recv_exact(s, 3)
            (tlen,) = struct.unpack(">I", recv_exact(s, 4))
            recv_exact(s, tlen)
        elif msg_type == 1:  # SetColourMapEntries (not expected with true colour)
            recv_exact(s, 1)
            _, ncolours = struct.unpack(">HH", recv_exact(s, 4))
            recv_exact(s, ncolours * 6)
        else:
            raise RuntimeError(f"unexpected server message {msg_type}")
    send_input(s, events)
    s.close()
    return img


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("output")
    ap.add_argument("--host", default="localhost")
    ap.add_argument("--port", type=int, default=5900)
    ap.add_argument("--wait", type=float, default=0.0, help="seconds to wait before capturing")
    ap.add_argument("--timeout", type=float, default=30.0, help="seconds to wait for the server")
    ap.add_argument("--send", nargs="*", default=[],
                    help="input events sent after the capture, e.g. key:a key:esc click:100,200")
    args = ap.parse_args()

    time.sleep(args.wait)
    img = screenshot(args.host, args.port, args.timeout, args.send)
    img.save(args.output)
    print(f"saved {args.output} ({img.width}x{img.height})")


if __name__ == "__main__":
    sys.exit(main())

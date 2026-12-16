#!/usr/bin/env python3
"""PC stand-in for the ESP32-C3 DMM bridge.

Serves the DMM1 protocol on TCP (port 7060 by default) from a file of
recorded or hand-built meter frames, decoded by the bridge's own portable
C core (components/dmm_core, loaded with ctypes from a host-built
libdmmcore.so). The radio side can be tried without a meter or an ESP32.

    make -C ../test lib            # builds test/build/libdmmcore.so
    python3 fake_meter_bridge.py   # then point the radio at this PC:7060
    printf 'R\\n' | nc -q1 127.0.0.1 7060

Options let you imitate a meter going quiet (--stop-after, gives
why=stale) or missing (--no-meter). Frames file format: one frame per line,
"<family> <hex bytes>", families owon+, owon-old, bdm, unit; '#' comments.
"""
import argparse
import ctypes
import os
import selectors
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
TEST_DIR = os.path.normpath(os.path.join(HERE, "..", "test"))
LIB_PATH = os.path.join(TEST_DIR, "build", "libdmmcore.so")
FAMILIES = {"owon+": 1, "owon-old": 2, "bdm": 3, "unit": 4}
LINE_MAX = 120


def load_core(path=LIB_PATH):
    if not os.path.exists(path):
        subprocess.run(["make", "-s", "-C", TEST_DIR, "lib"], check=True)
    lib = ctypes.CDLL(path)
    sz = ctypes.c_size_t
    u32 = ctypes.c_uint32
    vp = ctypes.c_void_p
    lib.dmm_hub_sizeof.restype = sz
    lib.dmm_conn_sizeof.restype = sz
    lib.dmm_hub_init.argtypes = [vp]
    lib.dmm_hub_connected.argtypes = [vp, ctypes.c_char_p, u32]
    lib.dmm_hub_disconnected.argtypes = [vp]
    lib.dmm_hub_frame.argtypes = [vp, ctypes.c_int, ctypes.c_char_p, sz, u32]
    lib.dmm_hub_frame.restype = ctypes.c_int
    lib.dmm_conn_init.argtypes = [vp]
    lib.dmm_conn_feed.argtypes = [vp, vp, u32, ctypes.c_char_p, sz,
                                  ctypes.c_char_p, sz, ctypes.POINTER(sz)]
    lib.dmm_conn_feed.restype = sz
    return lib


def load_frames(path):
    frames = []
    with open(path, encoding="ascii") as f:
        for no, raw in enumerate(f, 1):
            line = raw.split("#", 1)[0].strip()
            if not line:
                continue
            fam, _, hexpart = line.partition(" ")
            if fam not in FAMILIES:
                raise SystemExit(f"{path}:{no}: unknown family '{fam}'")
            try:
                data = bytes.fromhex(hexpart)
            except ValueError:
                raise SystemExit(f"{path}:{no}: bad hex")
            frames.append((FAMILIES[fam], data))
    if not frames:
        raise SystemExit(f"{path}: no frames")
    return frames


def now_ms():
    return int(time.monotonic() * 1000) & 0xFFFFFFFF


class Bridge:
    def __init__(self, lib, frames, name):
        self.lib = lib
        self.frames = frames
        self.hub = ctypes.create_string_buffer(lib.dmm_hub_sizeof())
        lib.dmm_hub_init(self.hub)
        self.name = name.encode("ascii", "replace")
        self.i = 0

    def connect(self):
        self.lib.dmm_hub_connected(self.hub, self.name, now_ms())

    def disconnect(self):
        self.lib.dmm_hub_disconnected(self.hub)

    def next_frame(self):
        fam, data = self.frames[self.i % len(self.frames)]
        self.i += 1
        return self.lib.dmm_hub_frame(self.hub, fam, data, len(data), now_ms())

    def new_conn(self):
        c = ctypes.create_string_buffer(self.lib.dmm_conn_sizeof())
        self.lib.dmm_conn_init(c)
        return c

    def feed(self, conn, data):
        """Bytes from a client -> bytes to send back."""
        out = ctypes.create_string_buffer(4 * (LINE_MAX + 1))
        used = ctypes.c_size_t(0)
        reply = b""
        while data:
            n = self.lib.dmm_conn_feed(conn, self.hub, now_ms(), data,
                                       len(data), out, len(out),
                                       ctypes.byref(used))
            reply += out.raw[:n]
            if used.value == 0 and n == 0:
                break
            data = data[used.value:]
        return reply


def serve(args):
    lib = load_core(args.lib)
    br = Bridge(lib, load_frames(args.frames), args.name)
    if not args.no_meter:
        br.connect()

    sel = selectors.DefaultSelector()
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind((args.host, args.port))
    ls.listen(4)
    ls.setblocking(False)
    sel.register(ls, selectors.EVENT_READ, None)
    print(f"fake DMM bridge on {args.host}:{ls.getsockname()[1]} "
          f"({len(br.frames)} frames, every {args.interval}s)", flush=True)

    start = time.monotonic()
    next_t = start
    while True:
        t = time.monotonic()
        if args.duration and t - start >= args.duration:
            break
        sending = not args.no_meter and not (
            args.stop_after is not None and t - start >= args.stop_after)
        if sending and t >= next_t:
            rc = br.next_frame()
            if args.verbose:
                print(f"frame {br.i}: rc={rc}", flush=True)
            next_t = t + args.interval
        timeout = max(0.0, min(next_t - t, 0.2))
        for key, _ in sel.select(timeout):
            if key.data is None:
                try:
                    cs, _ = ls.accept()
                except OSError:
                    continue
                cs.setblocking(False)
                sel.register(cs, selectors.EVENT_READ, br.new_conn())
                continue
            cs = key.fileobj
            try:
                data = cs.recv(256)
            except OSError:
                data = b""
            if not data:
                sel.unregister(cs)
                cs.close()
                continue
            reply = br.feed(key.data, data)
            if reply:
                try:
                    cs.setblocking(True)
                    cs.sendall(reply)
                    cs.setblocking(False)
                except OSError:
                    sel.unregister(cs)
                    cs.close()
    for key in list(sel.get_map().values()):
        key.fileobj.close()


def main(argv=None):
    p = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    p.add_argument("--host", default="0.0.0.0")
    p.add_argument("--port", type=int, default=7060)
    p.add_argument("--frames", default=os.path.join(HERE, "frames", "demo.txt"))
    p.add_argument("--interval", type=float, default=0.5,
                   help="seconds between frames (meters send about 2/s)")
    p.add_argument("--name", default="OW18E", help="meter name in the line")
    p.add_argument("--stop-after", type=float, default=None,
                   help="stop sending frames after this many seconds")
    p.add_argument("--no-meter", action="store_true",
                   help="never connect a meter (why=no-meter)")
    p.add_argument("--duration", type=float, default=None,
                   help="exit after this many seconds")
    p.add_argument("--lib", default=LIB_PATH)
    p.add_argument("-v", "--verbose", action="store_true")
    args = p.parse_args(argv)
    try:
        serve(args)
    except KeyboardInterrupt:
        pass
    return 0


if __name__ == "__main__":
    sys.exit(main())

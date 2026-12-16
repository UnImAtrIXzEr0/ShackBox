#!/usr/bin/env python3
"""End-to-end check of fake_meter_bridge.py over real TCP sockets.

Runs the stand-in on a free local port and talks DMM1 to it like the radio
will: "R\\n" on one open connection, one line back each time.
Run: python3 test_fake_bridge.py   (or make -C ../test pc-check)
"""
import os
import re
import socket
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
SCRIPT = os.path.join(HERE, "fake_meter_bridge.py")

FN = "VDC|VAC|ADC|AAC|OHM|CAP|HZ|DUTY|TEMPC|TEMPF|DIODE|CONT|NCV|OTHER"
UNIT = "V|mV|A|mA|uA|ohm|kohm|Mohm|nF|uF|mF|Hz|kHz|MHz|%|C|F"
FLAG = "AUTO|HOLD|REL|MIN|MAX|LOWBAT"
OK_RE = re.compile(
    rf"^DMM1 seq=(\d+) ok=1 meter=[A-Za-z0-9._+-]+ fn=({FN}) "
    rf"val=(OL|-?\d+(\.\d+)?) unit=({UNIT}) flags=(-|({FLAG})(,({FLAG}))*)\n$")
FAIL_RE = re.compile(r"^DMM1 seq=(\d+) ok=0 why=(no-meter|stale|error)\n$")

failures = 0


def check(cond, what):
    global failures
    print(("ok   " if cond else "FAIL ") + what)
    if not cond:
        failures += 1


def start(*extra):
    p = subprocess.Popen([sys.executable, SCRIPT, "--host", "127.0.0.1",
                          "--port", "0", "--duration", "20", *extra],
                         stdout=subprocess.PIPE, text=True)
    first = p.stdout.readline()
    m = re.search(r":(\d+) ", first)
    if not m:
        p.kill()
        raise SystemExit("server did not start: " + first)
    return p, int(m.group(1))


class Client:
    def __init__(self, port):
        self.s = socket.create_connection(("127.0.0.1", port), timeout=3)
        self.buf = b""

    def ask(self, req=b"R\n", lines=1):
        self.s.sendall(req)
        out = []
        while len(out) < lines:
            while b"\n" not in self.buf:
                chunk = self.s.recv(512)
                if not chunk:
                    raise ConnectionError("closed")
                self.buf += chunk
            line, _, self.buf = self.buf.partition(b"\n")
            out.append(line.decode("ascii") + "\n")
        return out

    def close(self):
        self.s.close()


def valid(line):
    return len(line) <= 120 and bool(OK_RE.match(line) or FAIL_RE.match(line))


def main():
    # 1. normal: frames every 50 ms
    p, port = start("--interval", "0.05")
    try:
        c = Client(port)
        lines = []
        t_end = time.time() + 3
        while time.time() < t_end:
            lines += c.ask()
            time.sleep(0.03)
        check(all(valid(x) for x in lines), f"{len(lines)} answers all valid")
        oks = [x for x in lines if OK_RE.match(x)]
        check(len(oks) > 10, "mostly ok=1 lines")
        check(any("val=OL unit=kohm" in x for x in oks), "OL reading served")
        check(any("why=error" in x for x in lines), "bad frame gives why=error")
        check(any("fn=VAC val=-12.5 unit=mV" in x for x in oks), "BDM frame")
        check(any("val=13.862 unit=V" in x for x in oks), "UNI-T frame")
        check(any("val=13.86 unit=V" in x for x in oks), "old OWON frame")
        seqs = [int(re.search(r"seq=(\d+)", x).group(1)) for x in lines]
        check(seqs == sorted(seqs) and seqs[-1] > seqs[0], "seq only grows")
        two = c.ask(b"R\r\nR\n", lines=2)
        check(len(two) == 2 and all(valid(x) for x in two), "two requests")
        print("     sample:", oks[0], end="")
        c.close()
    finally:
        p.kill()
        p.wait()

    # 2. meter goes quiet -> stale after 3 s
    p, port = start("--interval", "0.05", "--stop-after", "0.3")
    try:
        c = Client(port)
        time.sleep(0.5)
        first = c.ask()[0]
        check(OK_RE.match(first) is not None or "why=error" in first,
              "fresh reading right after the last frame")
        time.sleep(3.2)
        late = c.ask()[0]
        check(FAIL_RE.match(late) and "why=stale" in late,
              "stale 3 s after the last frame")
        c.close()
    finally:
        p.kill()
        p.wait()

    # 3. no meter
    p, port = start("--no-meter")
    try:
        c = Client(port)
        line = c.ask()[0]
        check(line == "DMM1 seq=0 ok=0 why=no-meter\n", "no-meter")
        c.ask(b"X\n" * 3 + b"R" * 100 + b"\n", lines=0)  # ignored
        check(c.ask()[0] == line, "junk ignored, connection still usable")
        c.close()
    finally:
        p.kill()
        p.wait()

    print(f"{'PASS' if not failures else 'FAIL'}: {failures} failed")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

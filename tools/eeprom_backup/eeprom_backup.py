#!/usr/bin/env python3
"""Back up the IC-705's two settings/calibration EEPROMs through Open705's
read-only console command `eeprom ADDR COUNT`, with no programmer or clip.

Open705 (src/drivers/eeprom.c, src/rtos/remote_task.c) reads the EEPROMs
and never writes them. Its console command prints the stock firmware's
256 KiB address space as hex lines ("0a3c0: 12 34 ..."), at most 4096
bytes a call. This tool:

  1. reads the whole space twice (64 calls each) over the Wi-Fi console
     (TCP port 7050) or the USB serial console,
  2. refuses to save anything unless both reads are byte-for-byte equal,
  3. writes the logical image (eeprom_logical.bin) and the two raw chip
     images, de-interleaved the way eeprom.c maps addresses
     (IC705_EEPROM.bin and IC706_EEPROM.bin, 128 KiB each), the names
     Open705's install guide uses, plus SHA256SUMS.

The address map (from Open705's eeprom.c): the stock space is 64-byte
stripes, IC705 and IC706 in turn. For a logical address A:
chip = (A >> 6) & 1, chip address = (A >> 7) << 6 | (A & 63).

Read only: the only commands this sends are `log off` and `echo` (once, at
the start: the log's lines would come between the answers) and `eeprom`.
Usage:

  python3 eeprom_backup.py --tcp IC705.local [--password PW] [--out DIR]
  python3 eeprom_backup.py --serial /dev/ttyACM0 [--out DIR]   (pyserial)

MIT licence, W1BAW. Not tested on a real radio yet: check the result
(two equal reads, sizes, and that the files are not all 0xFF or 0x00).
"""
import argparse
import hashlib
import os
import random
import re
import socket
import sys
import time

SIZE = 0x40000          # the stock firmware's EEPROM address space
CHUNK = 4096            # the console command's limit
STRIPE = 64
CHIP_SIZE = SIZE // 2
PROMPT = b"ic705> "
LINE = re.compile(r"^([0-9a-fA-F]{5}):((?: [0-9a-fA-F]{2})+)\s*$")


class Link:
    """A byte pipe with read-until-prompt, over TCP or serial."""

    def __init__(self, tcp=None, serial_port=None, password=None, timeout=10.0):
        self.timeout = timeout
        self.buf = b""
        if tcp:
            host, _, port = tcp.partition(":")
            self.sock = socket.create_connection((host, int(port or 7050)), timeout=timeout)
            self.sock.settimeout(0.5)
            self.ser = None
        else:
            import serial  # pyserial
            self.ser = serial.Serial(serial_port, 115200, timeout=0.5)
            self.sock = None
        # Wait first: with a password set, the console asks for it at once,
        # and a stray newline sent now would be taken as a wrong password.
        got = self.until([PROMPT, b"password: "], timeout=2.0, quiet=True)
        if got is None:
            self.write(b"\r\n")
            got = self.until([PROMPT, b"password: "])
        if got.endswith(b"password: "):
            if password is None:
                raise SystemExit("the console asks for a password: use --password")
            self.write(password.encode() + b"\r\n")
            got = self.until([PROMPT, b"wrong password"])
            if got.endswith(b"wrong password"):
                raise SystemExit("wrong console password")
        self.log_off()

    def log_off(self):
        """No log lines as they come (the console follows the log from the
        start of every session): a line, and the prompt the console prints
        after it, between two answers would be taken for the next answer,
        which then looks empty. Lines already on their way end with a
        prompt of their own, so synced after it on a unique echo, as
        tools/ic705_update.py does."""
        mark = b"SYNC%08X" % random.getrandbits(32)
        self.write(b"\x15log off\r\necho " + mark + b"\r\n")   # Ctrl-U: half typed goes
        self.until([b"\n" + mark + b"\r\n"])                  # the answer, not the echo
        self.until([PROMPT])
        self.buf = b""

    def write(self, b):
        if self.sock:
            self.sock.sendall(b)
        else:
            self.ser.write(b)

    def _read(self):
        try:
            return self.sock.recv(65536) if self.sock else self.ser.read(65536)
        except socket.timeout:
            return b""

    def until(self, endings, timeout=None, quiet=False):
        end = time.monotonic() + (timeout or self.timeout)
        while time.monotonic() < end:
            for e in endings:
                i = self.buf.find(e)
                if i >= 0:
                    out, self.buf = self.buf[:i + len(e)], self.buf[i + len(e):]
                    return out
            self.buf += self._read()
        if quiet:
            return None
        raise SystemExit("no answer from the radio's console (timeout)")

    def command(self, text):
        self.write(text.encode() + b"\r\n")
        return self.until([PROMPT]).decode("ascii", "replace")


def parse_dump(text, addr, count):
    """The bytes of one `eeprom` answer, checked against what was asked."""
    if "did not answer" in text:
        raise SystemExit(f"the EEPROM did not answer at {addr:05x}")
    data = bytearray()
    expect = addr
    for line in text.splitlines():
        m = LINE.match(line.strip())
        if not m:
            continue
        at = int(m.group(1), 16)
        if at != expect:
            raise SystemExit(f"unexpected line address {at:05x}, wanted {expect:05x}")
        b = bytes(int(x, 16) for x in m.group(2).split())
        data += b
        expect += len(b)
    if len(data) != count:
        raise SystemExit(f"got {len(data)} bytes at {addr:05x}, wanted {count}")
    return bytes(data)


def read_all(link, label):
    out = bytearray()
    for addr in range(0, SIZE, CHUNK):
        text = link.command(f"eeprom {addr:x} {CHUNK}")
        out += parse_dump(text, addr, CHUNK)
        print(f"\r{label}: {len(out) * 100 // SIZE:3d}%", end="", flush=True)
    print()
    return bytes(out)


def split_chips(logical):
    """Logical stock-firmware image -> (IC705, IC706) raw chip images."""
    chips = [bytearray(CHIP_SIZE), bytearray(CHIP_SIZE)]
    for a in range(0, SIZE, STRIPE):
        chip = (a >> 6) & 1
        at = (a >> 7) << 6
        chips[chip][at:at + STRIPE] = logical[a:a + STRIPE]
    return bytes(chips[0]), bytes(chips[1])


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--tcp", help="host[:port] of the Wi-Fi console (port 7050)")
    g.add_argument("--serial", help="the USB serial port, e.g. /dev/ttyACM0 or COM5")
    ap.add_argument("--password", help="CONSOLE_PASSWORD from WIFI.TXT, if set")
    ap.add_argument("--out", default="ic705-eeprom-backup")
    args = ap.parse_args()

    link = Link(tcp=args.tcp, serial_port=args.serial, password=args.password)
    first = read_all(link, "read 1")
    second = read_all(link, "read 2")
    if first != second:
        diff = sum(1 for a, b in zip(first, second) if a != b)
        raise SystemExit(f"the two reads differ in {diff} bytes: nothing saved, try again")
    if first.count(0xFF) == SIZE or first.count(0x00) == SIZE:
        raise SystemExit("the image is all 0xFF or all 0x00: nothing saved, check the radio")

    os.makedirs(args.out, exist_ok=True)
    ic705, ic706 = split_chips(first)
    files = {"eeprom_logical.bin": first, "IC705_EEPROM.bin": ic705, "IC706_EEPROM.bin": ic706}
    sums = []
    for name, data in files.items():
        with open(os.path.join(args.out, name), "wb") as f:
            f.write(data)
        sums.append(f"{hashlib.sha256(data).hexdigest()}  {name}")
    with open(os.path.join(args.out, "SHA256SUMS"), "w") as f:
        f.write("\n".join(sums) + "\n")
    print("\n".join(sums))
    print(f"saved in {args.out}/ (both reads matched). Keep copies off the radio, in two places.")


if __name__ == "__main__":
    main()

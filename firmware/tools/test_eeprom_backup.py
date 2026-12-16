#!/usr/bin/env python3
"""Host test of tools/eeprom_backup/eeprom_backup.py against a fake USB
console that answers as src/remote/console.c does: the typed line echoed,
the answer, the prompt; and, while the log is followed (on at the start of
every session, "log off" ends it), a log line now and then between two
commands, with a prompt of its own after it (console.c follow_log).

    python3 tools/test_eeprom_backup.py

Prints "test_eeprom_backup: N checks, M failed" as the other tests do.
"""
import contextlib
import io
import random
import sys
import types
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "eeprom_backup"))
import eeprom_backup as E  # noqa: E402

checks = failed = 0


def ok(cond, what):
    global checks, failed
    checks += 1
    if not cond:
        failed += 1
        print("FAIL: " + what)


class FakeConsole:
    """pyserial's Serial, as the tool uses it, on a fake radio."""

    image = bytes(random.Random(705).getrandbits(8) for _ in range(E.SIZE))

    def __init__(self, port, baud, timeout=None):
        self.out = bytearray(b"\r\nIC-705 test\r\n" + E.PROMPT)
        self.line = b""
        self.follow = True
        self.commands = 0
        self.say_log()                  # the session's log, as it starts

    def say_log(self):
        self.out += b"\r  12.345 I   card eebackup: weekly check\r\n" + E.PROMPT

    def run(self, line):
        words = line.decode().split()
        if words == ["log", "off"]:
            self.follow = False
        elif words and words[0] == "echo":
            self.out += " ".join(words[1:]).encode() + b"\r\n"
        elif words and words[0] == "eeprom":
            a, n = int(words[1], 16), int(words[2])
            for i in range(0, n, 16):
                self.out += b"%05x:" % (a + i) + b"".join(b" %02x" % b for b in self.image[a + i:a + i + 16]) + b"\r\n"
        self.out += E.PROMPT
        self.commands += 1
        if self.follow and self.commands % 7 == 0:
            self.say_log()              # a line logged meanwhile

    def write(self, data):
        for c in data:
            ch = bytes([c])
            if ch in b"\r\n":
                if ch == b"\n" and not self.line:
                    continue            # the LF of a CR LF
                self.out += b"\r\n"
                line, self.line = self.line, b""
                self.run(line)
            elif c == 0x15:
                self.line = b""
            else:
                self.line += ch
                self.out += ch          # the echo

    def read(self, n):
        got, self.out = bytes(self.out[:n]), self.out[n:]
        return got


def main():
    sys.modules["serial"] = types.SimpleNamespace(Serial=FakeConsole)
    try:
        link = E.Link(serial_port="fake")
        with contextlib.redirect_stdout(io.StringIO()):     # its progress line
            whole = E.read_all(link, "read")
        ok(whole == FakeConsole.image, "the whole space, byte for byte, with the log's lines about")
    except SystemExit as e:
        ok(False, "the tool stopped: %s" % e)
    ok(E.split_chips(FakeConsole.image)[0][:64] == FakeConsole.image[:64], "chip IC705 starts with stripe 0")

    print("test_eeprom_backup: %d checks, %d failed" % (checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

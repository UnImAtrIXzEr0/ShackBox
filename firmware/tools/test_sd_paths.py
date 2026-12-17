#!/usr/bin/env python3
"""The SD card's names in one place, as a test (docs/SD_LAYOUT.md): no
source outside src/fs/sd_paths.h and sd_paths.c spells a card file or
folder name, so the card's layout changes in one place.

    python3 tools/test_sd_paths.py [SRC]

Reads the sources (SRC, default src/ next to this folder); builds and runs
nothing. Outside the path layer, a string literal in code (comments are
not looked at) may not be:

  - a fixed 8.3 file name ("LOG.TXT", "WORLD.MAP");
  - a card folder in a path: IC-705 or SHACKBOX alone, after a backslash,
    before a slash or after mtools' "::";
  - any literal inside a fat_*() call's arguments (a folder name such as
    "SAT" passed straight to fat_find_in).

A module's own name patterns ("SSTV%04u.BMP") are not fixed names and stay
with the module's name function. The host tests (src/tests) spell names on
purpose and are not looked at, nor the fetched third_party code.

Also checks that every name in sd_paths.h fits FAT's 8.3 (fat.c has no long
names), and that the checks above find what they should on samples.

Prints "test_sd_paths: N checks, M failed" as the C tests do (src/Makefile).
"""
import re
import sys
from pathlib import Path

checks = failed = 0

LAYER = {"fs/sd_paths.h", "fs/sd_paths.c"}
SKIP_DIRS = ("third_party/", "tests/", "build/")


def ok(cond, what):
    global checks, failed
    checks += 1
    if not cond:
        failed += 1
        print("FAIL: " + what)


def code_and_literals(src):
    """@src with comments blanked, and its string literals as (offset, text)
    with C escapes undone (enough for names: \\\\, \\", \\n)"""
    out, lits, i, n = [], [], 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append(re.sub(r"[^\n]", " ", src[i:j]))
            i = j
        elif src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c == "'":
            j = i + 1
            while j < n and src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            out.append(src[i:j + 1])
            i = j + 1
        elif c == '"':
            j, text = i + 1, []
            while j < n and src[j] != '"':
                if src[j] == "\\" and j + 1 < n:
                    text.append({"n": "\n", "t": "\t", "r": "\r", "0": "\0"}.get(src[j + 1], src[j + 1]))
                    j += 2
                else:
                    text.append(src[j])
                    j += 1
            lits.append((i, "".join(text)))
            out.append(src[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out), lits


NAME83 = re.compile(r"^[A-Z0-9_~$-]{1,8}\.[A-Z][A-Z0-9_~$-]{0,2}$")
# "IC-705" alone is also the radio's name (a banner): as a folder it is
# caught by the fat_ call rule
HOME = re.compile(r"(^SHACKBOX$)|\\(IC-705|SHACKBOX)\b|::(IC-705|SHACKBOX)\b|\b(IC-705|SHACKBOX)/", re.I)
# literals shaped like a file name that are not one
NOT_NAMES = {
    "P.AMP",                            # radio_ui.c: the power amplifier's button
}
# literals that are the program's name, not the folder (as "IC-705" alone
# is the radio's): as a folder they are caught by the fat_ call rule
NOT_FOLDERS = {
    "ShackBox",                         # pota.c: ADIF's PROGRAMID in a log file
}


def fat_call_spans(code):
    """(start, end) of each fat_*() call's arguments in @code"""
    spans = []
    for m in re.finditer(r"\bfat_[a-z_]+\s*\(", code):
        depth, j = 0, m.end() - 1
        for j in range(m.end() - 1, len(code)):
            if code[j] == "(":
                depth += 1
            elif code[j] == ")":
                depth -= 1
                if depth == 0:
                    break
        spans.append((m.end(), j))
    return spans


def problems(src):
    """what is wrong in C source @src: a list of (what, literal)"""
    code, lits = code_and_literals(src)
    spans = fat_call_spans(code)
    found = []
    for at, text in lits:
        if NAME83.match(text) and text not in NOT_NAMES:
            found.append(("a card file name", text))
        elif HOME.search(text) and text not in NOT_FOLDERS:
            found.append(("a card folder", text))
        elif any(a <= at < b for a, b in spans):
            found.append(("a name in a fat_ call", text))
    return found


def fits_83(name):
    base, dot, ext = name.partition(".")
    return (1 <= len(base) <= 8 and len(ext) <= 3 and (dot or not ext)
            and re.fullmatch(r"[A-Z0-9_~$!#%&'()@^`{}-]+", base) is not None
            and re.fullmatch(r"[A-Z0-9_~$!#%&'()@^`{}-]*", ext) is not None)


def self_test():
    ok(problems('x = "LOG.TXT";'), "a file name is found")
    ok(problems('LOGW("%s", "WORLD.MAP");'), "a file name as an argument is found")
    ok(not problems('/* "LOG.TXT" */ x = 1; // "APP.BIN"'), "comments are not looked at")
    ok(problems('fat_find_in(d, "SAT", 1, &c, &s);'), "a folder name in a fat_ call is found")
    ok(problems('fat_find_in(d,\n    "SAT", 1, &c, &s);'), "... on another line")
    ok(problems('t = "\\\\IC-705\\\\REC not made";'), "a \\IC-705 path in a message is found")
    ok(problems('t = "No \\\\SHACKBOX\\\\MAPS";'), "a \\SHACKBOX path is found")
    ok(problems('c = "mmd -i x ::IC-705";'), "an mtools path is found")
    ok(problems('fat_find_in(0, "IC-705", 1, &d, &s);'), "the old folder's name is found where it is a folder")
    ok(problems('n = "SHACKBOX";'), "the new folder's name alone is found")
    ok(not problems('n = "P.AMP";'), "a button's label shaped like a name passes")
    ok(not problems('field(&o, "PROGRAMID", "ShackBox");'), "the program's name in a file's text passes")
    ok(problems('fat_mkdir(d, "ShackBox", 0, 0, &n);'), "... but not as a folder in a fat_ call")
    ok(problems('t = "\\\\ShackBox\\\\MAPS";') and problems('n = "Shackbox";'),
       "... nor in a path, nor spelt any other way")
    ok(not problems('b = "IC-705 SD boot 0.5";'), "the radio's name in a banner is not a path")
    ok(not problems('v = "0.5"; f = "%04d.CSV"; m = "SSTV%04u.BMP";'), "versions and name patterns pass")
    ok(not problems('t = "IC-705 LVGL";'), "a title passes")
    ok(not problems("c = '\"'; x = \"a\";"), "a quote character does not start a literal")
    ok(fits_83("SHACKBOX") and fits_83("LOG.TXT") and fits_83("FPGATEST.BIN"), "8.3 names fit")
    ok(not fits_83("SHACKBOX1") and not fits_83("LOG.TEXT") and not fits_83("a.txt"),
       "names past 8.3, or in lower case, do not")


def main():
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "src"
    self_test()

    files = sorted(p for p in root.rglob("*") if p.suffix in (".c", ".h") and p.is_file())
    looked = 0
    for p in files:
        rel = p.relative_to(root).as_posix()
        if rel in LAYER or rel.startswith(SKIP_DIRS):
            continue
        looked += 1
        for what, text in problems(p.read_text(errors="replace")):
            ok(False, "%s: %s %r: use src/fs/sd_paths.h" % (rel, what, text))
    ok(looked > 100, "the sources were read (%d files)" % looked)

    hdr = root / "fs/sd_paths.h"
    ok(hdr.exists(), "fs/sd_paths.h is there")
    if hdr.exists():
        _, lits = code_and_literals(hdr.read_text())
        names = [t for _, t in lits if t and "\\" not in t and "%" not in t]
        ok(len(names) > 30, "sd_paths.h names the card's files (%d)" % len(names))
        for t in names:
            ok(fits_83(t), "sd_paths.h: %r fits 8.3 (fat.c has no long names)" % t)

    print("test_sd_paths: %d checks, %d failed" % (checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

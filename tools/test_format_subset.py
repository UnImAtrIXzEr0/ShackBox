#!/usr/bin/env python3
"""format()'s formats stay inside lib.c's printf subset (src/lib/lib.c
vformat: %s %c %d %u %x %X %%, an optional 0 flag, a width, an l).

    python3 tools/test_format_subset.py [SRC]

gcc checks format()'s arguments as printf's (lib.h: format(printf, 3,
4)), so "%-16s" or "%.1f" compiles, but vformat has no '-' flag, no
precision and no %f: it prints the '-' and goes on with the letters
after it as text, and every argument after that is read by the wrong
conversion (an integer taken for a %s: a NULL or wild pointer, and the
radio stops). So every string literal given to format() or vformat() in
src/ (the host tests and third_party excepted) must use the subset; a
string's padding on the right is lib's plain %16s. lv_snprintf (LVGL's
own) is not checked: it has the whole of printf.

Prints "test_format_subset: N checks, M failed" as the C tests do.
"""
import re
import sys
from pathlib import Path

CALL = re.compile(r"\b(?:v?format)\s*\(")
LIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
CONV = re.compile(r"%([^a-zA-Z%]*)(l?)([a-zA-Z%])")
OK_FLAGS = re.compile(r"0?[0-9]*")


def bad_convs(text):
    """the conversions of @text outside lib's subset"""
    out = []
    for m in CONV.finditer(text):
        flags, _, conv = m.groups()
        if conv == "%" and not flags:
            continue
        if not OK_FLAGS.fullmatch(flags) or conv not in "scduxX":
            out.append(m.group(0))
    return out


def call_args(text, start):
    """the text of a call's arguments, from its '(' at @start to the ')'"""
    depth, i, quote = 0, start, None
    while i < len(text):
        c = text[i]
        if quote:
            if c == "\\":
                i += 1
            elif c == quote:
                quote = None
        elif c in "\"'":
            quote = c
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if not depth:
                return text[start + 1:i]
        i += 1
    return text[start + 1:]


def formats(root):
    for p in sorted(root.rglob("*.c")) + sorted(root.rglob("*.h")):
        rel = p.relative_to(root).as_posix()
        if rel.startswith(("tests/", "third_party/")) or rel == "lib/lib.c":
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        for m in CALL.finditer(text):
            if text[max(0, m.start() - 1)] in "_.>":          # another name ending in format
                continue
            line = text.count("\n", 0, m.start()) + 1
            for lit in LIT.finditer(call_args(text, m.end() - 1)):
                yield rel, line, lit.group(1)


def main():
    root = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(__file__).resolve().parent.parent / "src"
    checks = failed = 0

    def ok(cond, what):
        nonlocal checks, failed
        checks += 1
        if not cond:
            failed += 1
            print("FAIL: " + what)

    # the checker itself, on samples
    ok(bad_convs("%s %c %d %u %x %X %08x %5d %lu %03lu 100%%") == [], "the subset passes")
    ok(bad_convs("%s %-16s %.1f %f %5.2s") == ["%-16s", "%.1f", "%f", "%5.2s"], "outside it, found")
    ok(call_args('format(t, n, "%s)", f(a, b)); x', 6) == 't, n, "%s)", f(a, b)', "a call's arguments")

    n = 0
    for rel, line, fmt in formats(root):
        n += 1
        bad = bad_convs(fmt)
        ok(not bad, "%s:%d: format \"%s\": %s not in lib.c's subset (vformat)" % (rel, line, fmt, " ".join(bad)))
    ok(n > 100, "formats found in src (%d)" % n)
    print("test_format_subset: %d checks, %d failed" % (checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

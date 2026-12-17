#!/usr/bin/env python3
"""A choice of two table strings used as one format: both must take the
same arguments (docs/LANGUAGES.md).

    python3 tools/test_tr_choice.py [SRC]

gcc checks tr(STR_X)'s format against the English (format_arg), but not
`cond ? tr(STR_A) : tr(STR_B)` passed as a format: the arguments that
follow fit one of the two, and the other can read an int as a %s (a NULL
pointer: the radio stops). So for every such choice in src/ (the host
tests and third_party excepted), both keys' English in src/ui/lang/en.txt
must read the arguments the same way: the shorter one's conversions are
the first ones of the longer (printf ignores arguments left over, so "no
channels" beside "%d channel%s" is fine; "%s" beside "%d spots%s" reads the
int as a string). The loader already makes a translation keep its English
key's conversions (ui/lang.c).

Prints "test_tr_choice: N checks, M failed" as the C tests do.
"""
import re
import sys
from pathlib import Path

CHOICE = re.compile(r"\?\s*tr\(\s*(STR_\w+)\s*\)\s*:\s*tr\(\s*(STR_\w+)\s*\)")
CONV = re.compile(r"%(?:%|[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|z|j|t|L)?([diouxXcspfeEgGaA]))")


def convs(text):
    """the conversions of a printf format, %% left out"""
    return [m.group(1) for m in CONV.finditer(text) if m.group(1)]


def prefix_ok(ca, cb):
    short, long_ = sorted((ca, cb), key=len)
    return long_[:len(short)] == short


def english(path):
    keys = {}
    for line in path.read_text(encoding="utf-8").splitlines():
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        keys["STR_" + k.strip()] = v
    return keys


def choices(root):
    for p in sorted(root.rglob("*.c")) + sorted(root.rglob("*.h")):
        rel = p.relative_to(root).as_posix()
        if rel.startswith(("tests/", "third_party/")):
            continue
        text = p.read_text(encoding="utf-8", errors="replace")
        for m in CHOICE.finditer(text):
            yield rel, text.count("\n", 0, m.start()) + 1, m.group(1), m.group(2)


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
    ok(convs("%d spots%s") == ["d", "s"], "conversions of \"%d spots%s\"")
    ok(convs("100%% %-3.1f %lu %*d") == ["f", "u", "d"], "conversions with flags, %% and *")
    ok(list(CHOICE.finditer("n ? tr(STR_A) : tr(STR_B), n")) != [], "a choice is found")
    ok(prefix_ok(["d", "s"], []) and not prefix_ok(["d", "s"], ["s"]), "the rule, on samples")

    en = english(root / "ui/lang/en.txt")
    ok(len(en) > 100, "en.txt read (%d keys)" % len(en))
    n = 0
    for rel, line, a, b in choices(root):
        n += 1
        if a not in en or b not in en:
            ok(False, "%s:%d: %s or %s not in en.txt" % (rel, line, a, b))
            continue
        ca, cb = convs(en[a]), convs(en[b])
        short, long_ = sorted((ca, cb), key=len)
        ok(long_[:len(short)] == short,
           "%s:%d: %s %r and %s %r read the arguments differently" % (rel, line, a, ca, b, cb))
    ok(n > 0, "choices found in src (%d)" % n)
    print("test_tr_choice: %d checks, %d failed" % (checks, failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())

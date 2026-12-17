#!/usr/bin/env python3
"""tools/lang_font.py, the font a translation needs: the subset has
exactly the characters the translation uses that the built-in fonts lack
(and printable ASCII with --ascii), in the file format src/ui/lang_font.h
reads; a character the font lacks is named. Also: the built-in set
(lang.c lang_builtin, lang_font.py BUILTIN) is what src/ui/fonts has, and
the Japanese translation (src/ui/lang/ja.txt) is one the radio takes whole.

Uses tools/fonts/AtkinsonHyperlegible-Regular.ttf (Latin) as the font, and
Pillow. Prints "test_lang_font.py: N checks, M failed" (src/Makefile).
"""
import contextlib
import io
import os
import re
import struct
import sys
import tempfile

TOOLS = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(TOOLS)
sys.path.insert(0, TOOLS)
import lang  # noqa: E402
import lang_font  # noqa: E402

FONT = os.path.join(TOOLS, "fonts", "AtkinsonHyperlegible-Regular.ttf")
checks = failed = 0


def ok(cond, what):
    global checks, failed
    checks += 1
    if not cond:
        failed += 1
        print("FAILED: " + what)


def parse(data):
    """a LANG.FNT as lang_font.c reads it: [(px, bpp, [code points])], each
    face's glyph entries checked against its bitmap"""
    ok(data[:8] == b"SBXFONT1", "the magic")
    size, faces = struct.unpack_from("<IB", data, 8)
    ok(size == len(data), "the size field is the file's")
    out, at = [], 16 + 16 * faces
    for f in range(faces):
        px, bpp, line, base, n, z, bitmap, z2 = struct.unpack_from("<BBBBHHII", data, 16 + 16 * f)
        ok(z == 0 and z2 == 0 and bitmap % 4 == 0 and base <= line and bpp in (2, 4), "face %d's entry" % f)
        cps_len = (2 * n + 3) & ~3
        cps = list(struct.unpack_from("<%dH" % n, data, at + 8 * n))
        ok(cps == sorted(set(cps)) and cps[0] >= 0x20, "face %d's characters rising" % f)
        for i in range(n):
            w, bw, bh, ox, oy = struct.unpack_from("<IBBbb", data, at + 8 * i)
            index = w & 0xFFFFF
            ok(index + (bw * bh * bpp + 7) // 8 <= bitmap, "glyph %d inside the bitmap" % i)
            ok(bw <= 2 * px and bh <= 2 * px, "glyph %d's box" % i)
        at += 8 * n + cps_len + bitmap
        out.append((px, bpp, cps))
    ok(at == len(data), "the faces fill the file")
    return out


def run(argv):
    """lang_font.main(@argv): (status, what it printed)"""
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        status = lang_font.main(argv)
    return status, out.getvalue()


def subset():
    english = dict(lang.load_english())
    with tempfile.TemporaryDirectory() as d:
        txt, fnt = os.path.join(d, "LANG.TXT"), os.path.join(d, "LANG.FNT")
        # é ü ß beyond the built-in fonts; ° and ← built in; a bad line's ñ
        # and a comment's ø not taken
        with open(txt, "w", encoding="utf-8") as f:
            f.write("# ø in a comment\nLANG_NAME=Café\nMENU_TILE_SET=Grüße 20° ←\\n2\n"
                    "MENU_TILE_SCAN=%d ñ\n")
        ok(lang.read(open(txt, "rb").read(), english).bad, "the ñ line is one the radio skips")
        want = sorted(map(ord, "éüß"))
        ok(lang_font.used_chars(txt) == want, "used: é ü ß only")
        status, said = run([FONT, txt, fnt, "--sizes", "14,12"])
        ok(status == 0, "made: " + said)
        faces = parse(open(fnt, "rb").read())
        ok([px for px, _, _ in faces] == [12, 14], "two sizes, smallest first")
        for px, bpp, cps in faces:
            ok(cps == want, "%d px: exactly the used characters, %s" % (px, cps))
            ok(bpp == 4, "4 bpp")
        ok("10 px font falls back to 12 px" in said and "28 px font falls back to 14 px" in said,
           "the sizes each built-in font takes: " + said)
        # --ascii: printable ASCII too
        status, _ = run([FONT, txt, fnt, "--sizes", "16", "--ascii", "--bpp", "2"])
        faces = parse(open(fnt, "rb").read())
        ok(status == 0 and faces[0][2] == sorted(set(want) | set(range(0x20, 0x7F))), "--ascii adds ASCII")
        ok(faces[0][1] == 2, "--bpp 2")
        # a character the font lacks: named, status 1, the rest written
        with open(txt, "a", encoding="utf-8") as f:
            f.write("MENU_TILE_SCOPE=日\n")
        status, said = run([FONT, txt, fnt])
        ok(status == 1 and "U+65E5" in said, "日 not in Atkinson: named")
        faces = parse(open(fnt, "rb").read())
        ok(all(cps == want for _, _, cps in faces), "the rest written")
        # nothing beyond the built-in fonts: no file needed
        with open(txt, "w", encoding="utf-8") as f:
            f.write("LANG_NAME=Plain 20°\n")
        os.remove(fnt)
        status, said = run([FONT, txt, fnt])
        ok(status == 0 and "no font needed" in said and not os.path.exists(fnt), "plain: none made")
        # too many sizes
        with contextlib.redirect_stderr(io.StringIO()):
            try:
                lang_font.main([FONT, txt, fnt, "--sizes", "10,12,14,16,18"])
                ok(False, "five sizes refused")
            except SystemExit as e:
                ok(e.code == 2, "five sizes refused")


def builtin_set():
    """lang.c's list, lang_font.py's and the six text fonts' characters agree"""
    src = open(os.path.join(REPO, "src", "ui", "lang.c"), encoding="utf-8").read()
    m = re.search(r"int lang_builtin\(uint32_t cp\)\n\{(.*?)\n\}", src, re.S)
    ok(m is not None, "lang_builtin() found")
    c_set = set(range(0x20, 0x7F)) | {int(h, 16) for h in re.findall(r"0x([0-9A-F]+)", m.group(1))}
    ok(c_set == lang_font.BUILTIN, "lang.c and lang_font.py: the same characters")
    for name in ("semi_10", "semi_12", "semi_14", "bold_16", "bold_18", "bold_28"):
        text = open(os.path.join(REPO, "src", "ui", "fonts", name + ".c"), encoding="utf-8").read()
        has = {int(h, 16) for h in re.findall(r"/\* U\+([0-9A-F]+) \*/", text)}
        ok(has == lang_font.BUILTIN, "%s has exactly the built-in set (%d, %d)" % (name, len(has),
                                                                                  len(lang_font.BUILTIN)))
        ok("lv_font_t ui_font_%s = {" % name in text and "const lv_font_t ui_font_" + name not in text,
           "%s is writable (its fallback set at start)" % name)


def japanese():
    path = os.path.join(REPO, "src", "ui", "lang", "ja.txt")
    english = dict(lang.load_english())
    data = open(path, "rb").read()
    r = lang.read(data, english)
    ok(r.used_by_radio and not r.bad, "ja.txt: the radio takes every line")
    ok(set(r.entries) == set(english), "ja.txt: every key (%d of %d)" % (len(r.entries), len(english)))
    ok(b"MACHINE-DRAFTED" in data and b"native" in data, "ja.txt says it needs a native speaker's review")
    ok(len(lang_font.used_chars(path)) <= lang_font.GLYPHS, "ja.txt: characters for one font")


subset()
builtin_set()
japanese()
print("test_lang_font.py: %d checks, %d failed" % (checks, failed))
sys.exit(1 if failed else 0)

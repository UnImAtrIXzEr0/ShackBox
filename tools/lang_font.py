#!/usr/bin/env python3
"""The font a translation needs (docs/LANGUAGES.md, Fonts): \\IC-705\\LANG.FNT
beside \\IC-705\\LANG.TXT, with only the characters the translation uses
that the built-in fonts lack, at a few sizes.

    python3 tools/lang_font.py FONT LANG.TXT OUT.FNT [--sizes 12,14,16] [--bpp 4] [--ascii]
    python3 tools/lang_font.py --chars LANG.TXT      the characters it would take

  FONT     a TTF or OTF with the script's letters, under an open licence:
           for Japanese Noto Sans JP (SIL OFL 1.1, docs/PROVENANCE.md)
  --sizes  the pixel sizes, 1 to 4 of them (src/ui/lang_font.h LFONT_FACES).
           Each built-in font uses the largest not above its own size
           (10 12 14 / 16 18 28), else the smallest
  --bpp    4 (16 levels, as the built-in fonts) or 2 (4 levels, half the
           memory)
  --ascii  printable ASCII too, though the built-in fonts already have it

Only the lines the radio would take count (tools/lang.py's rules). A
character the font has not: named, and the status is 1 (the radio would
show a gap there); the file is written all the same.

The file's format is in src/ui/lang_font.h; the radio reads it into heap
memory, so the summary line gives the bytes it will take. Pillow renders
the glyphs (mkfont.py's glyph(), as the built-in fonts were made); the
font's own character map is read here, so fontTools is not needed.
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lang  # noqa: E402

MAGIC = b"SBXFONT1"
FACES = 4               # lang_font.h LFONT_FACES
GLYPHS = 8000           # LFONT_GLYPHS
FILE_MAX = 512 * 1024   # LFONT_MAX
# lang.c lang_builtin(): what every built-in text font has
BUILTIN = set(range(0x20, 0x7F)) | {0xB0, 0xB1, 0xB7, 0x2190, 0x2192, 0x25B2, 0x25B6, 0x25BC, 0x25C0}
# the size lang_font.c gives each built-in font (ui/theme.h)
UI_SIZES = (10, 12, 14, 16, 18, 28)
# the memory a face takes besides its part of the file: lv_font_t,
# lv_font_fmt_txt_dsc_t, the cmap and glyph 0: about 88 bytes on ARM
FACE_OVERHEAD = 88


def used_chars(path, ascii_too=False):
    """the characters the radio would take from translation @path that the
    built-in fonts lack (with --ascii, printable ASCII too): sorted code
    points"""
    english = dict(lang.load_english())
    with open(path, "rb") as f:
        r = lang.read(f.read(), english)
    cps = {ord(c) for t in r.entries.values() for c in t if c != "\n"}
    cps -= BUILTIN
    if ascii_too:
        cps |= set(range(0x20, 0x7F))
    return sorted(cps)


def font_cmap(path):
    """the code points font @path (TrueType or OpenType, not a collection)
    has a glyph for: its 'cmap' table, format 4 or 12"""
    data = open(path, "rb").read()
    tables = {}
    n = struct.unpack_from(">H", data, 4)[0]
    for i in range(n):
        tag, _, off, length = struct.unpack_from(">4sIII", data, 12 + 16 * i)
        tables[tag] = (off, length)
    off = tables[b"cmap"][0]
    _, count = struct.unpack_from(">HH", data, off)
    subs = {}
    for i in range(count):
        pid, eid, sub = struct.unpack_from(">HHI", data, off + 4 + 8 * i)
        subs[(pid, eid)] = off + sub
    has = set()
    for key in ((3, 10), (0, 4), (0, 6), (3, 1), (0, 3), (0, 1), (0, 0)):
        if key not in subs:
            continue
        at = subs[key]
        fmt = struct.unpack_from(">H", data, at)[0]
        if fmt == 12:
            groups = struct.unpack_from(">I", data, at + 12)[0]
            for g in range(groups):
                first, last, gid = struct.unpack_from(">III", data, at + 16 + 12 * g)
                has.update(range(first, last + 1) if gid else range(first + 1, last + 1))
            return has
        if fmt == 4:
            segs = struct.unpack_from(">H", data, at + 6)[0] // 2
            ends = struct.unpack_from(">%dH" % segs, data, at + 14)
            starts = struct.unpack_from(">%dH" % segs, data, at + 16 + 2 * segs)
            deltas = struct.unpack_from(">%dh" % segs, data, at + 16 + 4 * segs)
            ro_at = at + 16 + 6 * segs
            ros = struct.unpack_from(">%dH" % segs, data, ro_at)
            for s in range(segs):
                for c in range(starts[s], ends[s] + 1):
                    if c == 0xFFFF:
                        continue
                    if ros[s]:
                        p = ro_at + 2 * s + ros[s] + 2 * (c - starts[s])
                        gid = struct.unpack_from(">H", data, p)[0]
                        gid = (gid + deltas[s]) & 0xFFFF if gid else 0
                    else:
                        gid = (c + deltas[s]) & 0xFFFF
                    if gid:
                        has.add(c)
            return has
    raise ValueError("%s: no Unicode cmap of format 4 or 12" % path)


def face(ttf, px, cps, bpp):
    """one face: (entry, part) bytes as lang_font.h has them"""
    from PIL import ImageFont
    import mkfont

    font = ImageFont.truetype(ttf, px)
    ascent, descent = font.getmetrics()
    glyphs, bitmap = [], bytearray()
    for cp in cps:
        adv, w, h, ox, oy, pix = mkfont.glyph(font, chr(cp), ascent)
        if bpp == 2:
            pix = [v >> 2 for v in pix]
        per = 8 // bpp
        pix = pix + [0] * (-len(pix) % per)
        packed = bytearray()
        for i in range(0, len(pix), per):
            b = 0
            for v in pix[i:i + per]:
                b = b << bpp | v
            packed.append(b)
        if w > 2 * px or h > 2 * px or abs(ox) > 2 * px or abs(oy) > 2 * px:
            raise ValueError("U+%04X at %d px: a box the radio would refuse" % (cp, px))
        glyphs.append(struct.pack("<IBBbb", len(bitmap) | min(adv, 4095) << 20, w, h, ox, oy))
        bitmap += packed
    bitmap += bytes(-len(bitmap) % 4)
    cp_part = struct.pack("<%dH" % len(cps), *cps)
    cp_part += bytes(-len(cp_part) % 4)
    line = min(ascent + descent, 255)
    entry = struct.pack("<BBBBHHII", px, bpp, line, min(descent, line), len(cps), 0, len(bitmap), 0)
    return entry, b"".join(glyphs) + cp_part + bytes(bitmap)


def make(ttf, cps, sizes, bpp):
    """the whole file (bytes)"""
    parts = [face(ttf, px, cps, bpp) for px in sizes]
    size = 16 + 16 * len(parts) + sum(len(p) for _, p in parts)
    head = MAGIC + struct.pack("<IBBBB", size, len(parts), 0, 0, 0)
    return head + b"".join(e for e, _ in parts) + b"".join(p for _, p in parts)


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("font", nargs="?")
    ap.add_argument("lang")
    ap.add_argument("out", nargs="?")
    ap.add_argument("--sizes", default="12,14,16")
    ap.add_argument("--bpp", type=int, default=4, choices=(2, 4))
    ap.add_argument("--ascii", action="store_true")
    ap.add_argument("--chars", action="store_true")
    a = ap.parse_args(argv)
    if a.chars:
        cps = used_chars(a.lang, a.ascii)
        print("".join(chr(c) for c in cps))
        print("%d characters" % len(cps), file=sys.stderr)
        return 0
    if not a.font or not a.out:
        ap.error("FONT, LANG.TXT and OUT.FNT")
    sizes = sorted({int(s) for s in a.sizes.split(",")})
    if not 1 <= len(sizes) <= FACES or not all(6 <= s <= 64 for s in sizes):
        ap.error("1 to %d sizes, each 6 to 64" % FACES)
    cps = used_chars(a.lang, a.ascii)
    if not cps:
        print("%s: nothing the built-in fonts lack: no font needed" % a.lang)
        return 0
    if len(cps) > GLYPHS:
        print("%s: %d characters, at most %d" % (a.lang, len(cps), GLYPHS))
        return 1
    has = font_cmap(a.font)
    missing = [c for c in cps if c not in has]
    cps = [c for c in cps if c in has]
    data = make(a.font, cps, sizes, a.bpp)
    with open(a.out, "wb") as f:
        f.write(data)
    print("%s: %d characters at %s px, %d bpp: %d bytes; %d bytes of the radio's heap"
          % (a.out, len(cps), " ".join(map(str, sizes)), a.bpp, len(data),
             len(data) - 16 - 16 * len(sizes) + FACE_OVERHEAD * len(sizes)))
    for s in UI_SIZES:
        below = [x for x in sizes if x <= s]
        print("  the built-in %d px font falls back to %d px" % (s, max(below) if below else min(sizes)))
    if len(data) > FILE_MAX:
        print("too big: the radio takes %d bytes at most (fewer sizes, or --bpp 2)" % FILE_MAX)
        return 1
    if missing:
        print("not in %s, a gap on the radio: %s" % (os.path.basename(a.font),
                                                     " ".join("U+%04X %s" % (c, chr(c)) for c in missing)))
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))

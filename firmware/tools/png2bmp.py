#!/usr/bin/env python3
"""A picture (PNG, or anything Pillow opens) as the start screen's BMP.

    python3 tools/png2bmp.py SPLASH.png SPLASH.BMP [--24] [--no-dither]

The radio shows \\IC-705\\SPLASH.BMP at start-up (src/app/splash.h): 480 x
272, uncompressed. By default this writes it 16-bit 5-6-5 (BI_BITFIELDS,
the rows top first: 261188 bytes, as the screen holds it), the colours
dithered (a 4 x 4 ordered dither) so gradients do not band; --24 writes
24-bit instead (391734 bytes, read a little slower). The picture must
already be 480 x 272: it is not scaled or cropped here.

Needs Pillow (pip install pillow).
"""
import argparse
import struct
import sys

W, H = 480, 272

# 4 x 4 Bayer matrix, 0..15
BAYER = [[0, 8, 2, 10], [12, 4, 14, 6], [3, 11, 1, 9], [15, 7, 13, 5]]


def quant(v, bits, t):
    """@v 0..255 to @bits bits, nudged by threshold @t (0..15) of a step."""
    levels = (1 << bits) - 1
    x = v * levels / 255.0 + (t + 0.5) / 16.0 - 0.5
    return max(0, min(levels, int(x + 0.5)))


def bmp565(px, dither):
    data = bytearray()
    for y in range(H):
        for x in range(W):
            r, g, b = px[x, y][:3]
            t = BAYER[y & 3][x & 3] if dither else 7.5
            v = quant(r, 5, t) << 11 | quant(g, 6, t) << 5 | quant(b, 5, t)
            data += struct.pack("<H", v)
    off = 14 + 40 + 12 + 2                      # the masks, then 2 bytes: the pixels 4-aligned
    head = b"BM" + struct.pack("<IHHI", off + len(data), 0, 0, off)
    head += struct.pack("<IiiHHIIiiII", 40, W, -H, 1, 16, 3, len(data), 2835, 2835, 0, 0)
    head += struct.pack("<III", 0xF800, 0x07E0, 0x001F) + b"\0\0"
    return head + bytes(data)


def bmp24(px):
    stride = (W * 3 + 3) & ~3
    data = bytearray()
    for y in range(H - 1, -1, -1):              # bottom row first, as usual for 24 bits
        row = bytearray()
        for x in range(W):
            r, g, b = px[x, y][:3]
            row += bytes((b, g, r))
        data += row + b"\0" * (stride - len(row))
    off = 54
    head = b"BM" + struct.pack("<IHHI", off + len(data), 0, 0, off)
    head += struct.pack("<IiiHHIIiiII", 40, W, H, 1, 24, 0, len(data), 2835, 2835, 0, 0)
    return head + bytes(data)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("src")
    ap.add_argument("dst")
    ap.add_argument("--24", dest="b24", action="store_true", help="24-bit instead of 16-bit 5-6-5")
    ap.add_argument("--no-dither", action="store_true", help="16-bit: round each colour, no dither")
    a = ap.parse_args()
    try:
        from PIL import Image
    except ImportError:
        sys.exit("png2bmp: needs Pillow (pip install pillow)")
    im = Image.open(a.src).convert("RGB")
    if im.size != (W, H):
        sys.exit(f"png2bmp: {a.src} is {im.size[0]} x {im.size[1]}, not {W} x {H}")
    px = im.load()
    out = bmp24(px) if a.b24 else bmp565(px, not a.no_dither)
    with open(a.dst, "wb") as f:
        f.write(out)
    print(f"{a.dst}: {W} x {H}, {24 if a.b24 else 16} bits, {len(out)} bytes")


if __name__ == "__main__":
    main()

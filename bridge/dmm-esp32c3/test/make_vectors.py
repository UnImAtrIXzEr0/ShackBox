#!/usr/bin/env python3
"""Build the hand-made meter frames used by test_dmm.c.

No published source gives raw example frames with their readings, so the
test frames are built here from the protocol descriptions (see
docs/PROVENANCE.md). This encoder is written separately from the C decoder
(different language, written from the tables, not from the C code) so that
a misread table in one is not silently mirrored in the other. Run it and
compare with the literals in test_dmm.c:

    python3 make_vectors.py
"""


def hx(b):
    return " ".join(f"{x:02X}" for x in b)


# ---- OWON plus: three little-endian u16 words ---------------------------
def owon_plus(func, scale, dec, flags, value):
    w0 = (func << 6) | (scale << 3) | dec
    w2 = (0x8000 | -value) if value < 0 else value
    return bytes([w0 & 0xFF, w0 >> 8, flags & 0xFF, flags >> 8,
                  w2 & 0xFF, w2 >> 8])


# ---- old OWON B35: 14-byte text ------------------------------------------
def owon_old(sign, digits, dp, mode, b8, b9, b10):
    return (sign + digits + " " + dp).encode() + bytes([mode, b8, b9, b10, 0,
                                                         0x0D, 0x0A])


# ---- BDM: segments -> 88-bit map -> XOR ----------------------------------
KEY = [0x41, 0x21, 0x73, 0x55, 0xA2, 0xC1, 0x32, 0x71, 0x66, 0xAA, 0x3B]
DIGIT_BITS = [[24, 25, 36, 37, 26, 38, 39], [32, 33, 44, 45, 34, 46, 47],
              [40, 41, 52, 53, 42, 54, 55], [48, 49, 60, 61, 50, 62, 63]]
# glyph -> segment list in DIGIT_BITS order, from the source's CHAR_MAP
GLYPH = {
    "0": "1110111", "1": "0010010", "2": "1011101", "3": "1011011",
    "4": "0111010", "5": "1101011", "6": "1101111", "7": "1010010",
    "8": "1111111", "9": "1111011", "L": "0100101", " ": "0000000",
    "?": "0000001",  # not a glyph: for the malformed test
}
DP_BITS = [35, 43, 51]
SYM = {"minus": 27, "buzz": 28, "rel": 30, "lowbat": 31, "diode": 56,
       "degc": 57, "degf": 58, "hold": 59, "nF": 64, "uF": 65, "mF": 66,
       "F": 67, "ac": 68, "pct": 69, "min": 70, "max": 71, "A": 72, "dc": 73,
       "mV": 74, "V": 75, "M": 76, "k": 77, "ohm": 78, "Hz": 79, "mA": 84,
       "uA": 85, "auto": 87}


def bdm(text, dp=None, syms=(), type_byte=3, header=(0x1B, 0x84)):
    bits = [0] * 88
    for k, ch in enumerate(text):
        for b, s in zip(DIGIT_BITS[k], GLYPH[ch]):
            bits[b] = int(s)
    if dp is not None:
        bits[DP_BITS[dp]] = 1
    for s in syms:
        bits[SYM[s]] = 1
    d = [0] * 11
    for i, v in enumerate(bits):
        if v:
            d[i // 8] |= 0x80 >> (i % 8)
    # bits 0..23 are not segments: header and type byte
    d[0] = header[0] ^ KEY[0]
    d[1] = header[1] ^ KEY[1]
    d[2] = type_byte
    return bytes(x ^ k for x, k in zip(d, KEY))


# ---- UNI-T ----------------------------------------------------------------
def unit(code, rng, disp, fa=0, fb=0, fc=0, bad_sum=False):
    assert len(disp) == 7
    body = bytes([0xAB, 0xCD, 0x10, code, ord(rng)]) + disp.encode() + \
        bytes([0, 0, fa, fb, fc])
    s = sum(body) & 0xFFFF
    if bad_sum:
        s ^= 1
    return body + bytes([s >> 8, s & 0xFF])


def unit_frame(payload):
    body = bytes([0xAB, 0xCD, len(payload) + 2]) + payload
    s = sum(body) & 0xFFFF
    return body + bytes([s >> 8, s & 0xFF])


VECTORS = [
    ("OWON_VDC", owon_plus(0, 4, 3, 0x04, 12345)),
    ("OWON_VAC_NEG_MV", owon_plus(1, 3, 1, 0, -1234)),
    ("OWON_OHM_OL", owon_plus(4, 5, 7, 0x03, 0)),
    ("OWON_CAP_NF", owon_plus(5, 1, 2, 0x38, 470)),
    ("OWON_CAP_PF", owon_plus(5, 0, 1, 0, 1234)),
    ("OWON_TEMPC_NEG", owon_plus(8, 4, 1, 0, -250)),
    ("OWON_HZ_KHZ", owon_plus(6, 5, 3, 0x04, 1000)),
    ("OWON_DIODE", owon_plus(10, 4, 3, 0, 562)),
    ("OWON_HFE", owon_plus(12, 4, 0, 0, 100)),
    ("OWON_FN14", owon_plus(14, 4, 0, 0, 0)),
    ("OLD_VDC", owon_old("+", "0500", "1", 0x30, 0, 0, 0x80)),
    ("OLD_VAC_MV", owon_old("-", "1234", "4", 0x08, 0, 0x40, 0x80)),
    ("OLD_KOHM_OL", owon_old("+", "?00?", "0", 0x20, 0, 0x20, 0x20)),
    ("BDM_VDC", bdm("1234", 0, ["V", "dc", "auto"])),
    ("BDM_VAC_MV_NEG", bdm(" 125", 2, ["minus", "mV", "V", "ac"])),
    ("BDM_KOHM_OL", bdm(" 0L ", None, ["k", "ohm", "auto"])),
    ("BDM_CAP_UF", bdm(" 470", 1, ["uF", "F", "hold"])),
    ("BDM_BAD_GLYPH", bdm("12?4", 0, ["V", "dc"])),
    ("BDM_TWO_BASES", bdm("1234", 0, ["V", "A"])),
    ("BDM_TYPE2", bdm("1234", 0, ["V", "dc"], type_byte=2)),
    ("UNIT_VDC", unit(2, "1", "  1.234")),
    ("UNIT_MOHM_OL", unit(6, "4", "   O.L ")),
    ("UNIT_CAP_UF", unit(9, "2", "  47.0 ", fa=0x03, fb=0x04)),
    ("UNIT_DCMV_NEG", unit(3, "0", " -12.34", fb=0x02)),
    ("UNIT_BAD_SUM", unit(2, "1", "  1.234", bad_sum=True)),
    ("UNIT_FN31", unit(31, "0", "  1.234")),
    ("UNIT_RANGE8", unit(2, "8", "  1.234")),
    ("UNIT_TWO_DOTS", unit(2, "1", "  1.2.3")),
    ("UNIT_NCV", unit(20, "0", "      3")),
    ("UNIT_NAME", unit_frame(b"UT60BT")),
]

def demo():
    """Frames for pc/fake_meter_bridge.py: a 12 V battery sagging under a
    load on an OWON (DC V), then one frame of each other family."""
    out = ["# Hand-built frames (python3 test/make_vectors.py --demo);",
           "# not captured from a meter. Format: <family> <hex bytes>",
           "# families: owon+ owon-old bdm unit"]
    for mv in (12650, 12640, 12610, 12480, 12350, 12330, 12360, 12500,
               12600, 12640):
        out.append("owon+ " + hx(owon_plus(0, 4, 3, 0x04, mv)))
    out.append("owon+ " + hx(owon_plus(4, 5, 7, 0x04, 0)))   # OL kohm
    out.append("owon-old " + hx(owon_old("+", "1386", "2", 0x30, 0, 0, 0x80)))
    out.append("bdm " + hx(bdm(" 125", 2, ["minus", "mV", "V", "ac"])))
    out.append("unit " + hx(unit(2, "1", " 13.862")))
    out.append("owon+ " + hx(bytes([0xA0, 0x03, 0, 0, 0, 0])))  # bad: error
    return "\n".join(out) + "\n"


if __name__ == "__main__":
    import sys
    if sys.argv[1:] == ["--demo"]:
        sys.stdout.write(demo())
    else:
        for name, b in VECTORS:
            print(f"{name:16s} {len(b):2d}  {hx(b)}")

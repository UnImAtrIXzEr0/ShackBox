#!/usr/bin/env python3
"""The receive filters' analog prototypes (src/dsp/filt_proto.h), and their
responses (MIT, ShackBox's own).

    python3 tools/filters/design.py --header src/dsp/filt_proto.h
    python3 tools/filters/design.py --check src/dsp/filt_proto.h
    python3 tools/filters/design.py --report [--json FILE]

Needs numpy and scipy (on the PC only: the radio takes the header).

The SHARC's receive machines (src/dsp/ssb.c, am.c) filter with a low-pass
of biquads that filt.c's lp_design() makes at run time, for any cut-off the
ARM's passband word asks, from an analog prototype with its cut-off at
1 rad/s: sections

    H_k(s) = (s^2 + z0) / (s^2 + p1 s + p0)

each scaled to a gain of 1 at DC, through the bilinear transform with the
cut-off prewarped (Oppenheim and Schafer, Discrete-Time Signal Processing,
3rd ed., 2010, section 7.1.2). This tool makes those prototypes. A shape
is one prototype; the width and the shift come from the passband word, so
one table serves every bandwidth (no per-bandwidth coefficient tables).

Two shapes, chosen with the SHARC's 70 word (ours, src/dsp/main.c):

  SHARP (0, the default, what the program always had): the elliptic
      (Cauer) low-pass of order 8, 0.5 dB ripple, 80 dB stopband,
          scipy.signal.ellip(8, 0.5, 80, 1, analog=True)
      Its edge (1 rad/s) is the end of the ripple band. The header's SHARP
      rows are the ones filt.c had, which this tool must reproduce (--check).
  SOFT (1): the inverse Chebyshev (Chebyshev type II) low-pass of order 10,
      80 dB stopband, scipy.signal.cheby2(10, 80, 1, analog=True), scaled
      so that it is 6 dB down where SHARP is: the same width at -6 dB, as
      a receiver's bandwidth is quoted. Monotonic passband (no ripple, a
      rounded shoulder, like an analog crystal filter), an equiripple
      stopband, and much less ringing (the step settles to 1 % about twice
      as fast), for the price of a gentler skirt: 60 dB down at about 1.4
      times the -6 dB edge instead of 1.2. Order 10, five sections, keeps
      the other sideband at least 80 dB down from 1.5 times the low-pass's
      cut-off, as SHARP is (in ssb.c's Weaver demodulator, the other
      sideband's audio lies beyond the low-pass's cut-off).

Both are textbook approximations: T. W. Parks and C. S. Burrus, Digital
Filter Design (Wiley, 1987), chapter 7 (Butterworth, Chebyshev I and II,
elliptic); the Weaver demodulator, D. K. Weaver, "A Third Method of
Generation and Detection of Single-Sideband Signals", Proc. IRE 44 (12),
1956, pp. 1703-1705.

Sections: pole pairs in order of rising Q (the sharpest last), zero pairs
in order of rising z0 (frequency), paired in that order; the rule filt.c's
SHARP table was made with. Float32 behaviour of the result (what the
SHARC computes) is checked by src/tests/test_rx_filt.c on the real code.
"""
import argparse
import json
import sys

import numpy as np
from scipy import signal

FS = 48000.0

# filt.c's SHARP table as it was before this tool: --check holds the tool to it
SHARP_BEFORE = [
    (1.760005996, 0.529910839, 0.133505753),
    (2.207976672, 0.367644763, 0.475036655),
    (4.225032151, 0.187412049, 0.826059218),
    (30.382475048, 0.054690926, 1.008610561),
]


def sections(z, p):
    """(z0, p1, p0) rows from an analog prototype's zeros and poles (even
    order, every zero on the imaginary axis)."""
    zp = sorted({round(abs(x.imag), 12) for x in z if x.imag > 0})
    pp = [x for x in p if x.imag > 0]
    if len(zp) != len(pp) or len(pp) * 2 != len(p):
        raise ValueError("need an even order with a zero pair for every pole pair")
    rows = []
    for x in pp:
        p0 = abs(x) ** 2
        p1 = -2.0 * x.real
        rows.append((p1, p0))
    rows.sort(key=lambda r: np.sqrt(r[1]) / r[0])         # Q = sqrt(p0) / p1
    return [(w * w, p1, p0) for w, (p1, p0) in zip(zp, rows)]


def analog_response(rows, w):
    """|H(jw)| of a prototype's rows, each with a gain of 1 at DC"""
    s = 1j * np.asarray(w, dtype=float)
    h = np.ones_like(s)
    for z0, p1, p0 in rows:
        h *= (s * s + z0) / (s * s + p1 * s + p0) * (p0 / z0)
    return np.abs(h)


def edge(rows, db):
    """the lowest w where the prototype is db down (bisection on a grid)"""
    w = np.linspace(0.01, 4.0, 400001)
    a = 20 * np.log10(analog_response(rows, w))
    return float(w[np.argmax(a < -db)])


def scale(rows, k):
    """the prototype with its frequencies times k"""
    return [(z0 * k * k, p1 * k, p0 * k * k) for z0, p1, p0 in rows]


def sharp():
    z, p, _ = signal.ellip(8, 0.5, 80, 1, analog=True, output="zpk")
    return sections(z, p)


def soft():
    z, p, _ = signal.cheby2(10, 80, 1, analog=True, output="zpk")
    rows = sections(z, p)
    return scale(rows, edge(sharp(), 6.0) / edge(rows, 6.0))


SHAPES = [("SHARP", sharp), ("SOFT", soft)]


def header():
    shapes = [(n, f()) for n, f in SHAPES]
    nmax = max(len(r) for _, r in shapes)
    out = ["/* The receive low-pass's analog prototypes, for filt.c's lp_design().",
           "   Made by tools/filters/design.py --header; do not edit (see there for",
           "   the designs and their sources). Rows: z0, p1, p0 of",
           "   (s^2 + z0) / (s^2 + p1 s + p0), cut-off 1 rad/s. */",
           "",
           "#ifndef FILT_PROTO_H",
           "#define FILT_PROTO_H",
           ""]
    for i, (n, _) in enumerate(shapes):
        out.append(f"#define LP_{n} {i}")
    out += [f"#define LP_SHAPES {len(shapes)}",
            f"#define LP_NBQ {nmax}                /* the most sections a shape has */",
            "",
            "/* the tables: in filt.c alone */",
            "#ifdef FILT_PROTO_TABLES",
            "static const int proto_n[LP_SHAPES] = { "
            + ", ".join(str(len(r)) for _, r in shapes) + " };",
            "",
            "static const float proto[LP_SHAPES][LP_NBQ][3] = {"]
    for n, rows in shapes:
        out.append(f"  {{                             /* {n} */")
        for z0, p1, p0 in rows + [(0.0, 0.0, 0.0)] * (nmax - len(rows)):
            out.append(f"    {{ {z0:.9f}f, {p1:.9f}f, {p0:.9f}f }},")
        out.append("  },")
    out += ["};", "#endif", "", "#endif", ""]
    return "\n".join(out)


def digital(rows, hz):
    """filt.c's lp_design() in float64: the biquads (b0 b1 b2 a1 a2)"""
    w = np.pi * hz / FS
    c = np.cos(w) / np.sin(w)
    c2 = c * c
    sos = []
    for z0, p1, p0 in rows:
        a0 = c2 + p1 * c + p0
        g = p0 / z0 / a0
        sos.append([(c2 + z0) * g, (2 * z0 - 2 * c2) * g, (c2 + z0) * g,
                    1.0, (2 * p0 - 2 * c2) / a0, (c2 - p1 * c + p0) / a0])
    return np.array(sos)


def response(rows, hz, f):
    _, h = signal.sosfreqz(digital(rows, hz), worN=np.asarray(f, float), fs=FS)
    return h


def metrics(rows, hz):
    f = np.linspace(1.0, min(4 * hz, 0.49 * FS), 20000)
    h = response(rows, hz, f)
    a = 20 * np.log10(np.abs(h) + 1e-300)
    ph = np.unwrap(np.angle(h))
    gd = -np.gradient(ph, 2 * np.pi * f)
    e6 = f[np.argmax(a < -6)]
    pb = f < 0.8 * e6
    sos = digital(rows, hz)
    n = int(0.2 * FS)
    st = signal.sosfilt(sos, np.ones(n))
    settle = np.nonzero(np.abs(st / st[-1] - 1) > 0.01)[0][-1] / FS
    return {
        "cut_hz": hz,
        "e1_hz": float(f[np.argmax(a < -1)]),
        "e6_hz": float(e6),
        "e60_hz": float(f[np.argmax(a < -60)]),
        "e80_hz": float(f[np.argmax(a < -80)]),
        "pb_var_db": float(a[f < 0.95 * hz].max() - a[f < 0.95 * hz].min()),   # ripple, or droop
        "gd_pp_ms": float(np.ptp(gd[pb]) * 1e3),
        "settle_ms": float(settle * 1e3),
        "overshoot_pct": float((st.max() / st[-1] - 1) * 100),
    }


def report(json_path=None):
    # the stock filters (radio.c's 20 / 21 words), as low-pass cut-offs:
    # SSB 3.0 / 2.4 / 1.8 k, CW 1.2 k / 500 / 250, AM 9 / 6 / 3 k (each side)
    cases = [("SSB 3.0k", 1500), ("SSB 2.4k", 1200), ("SSB 1.8k", 900),
             ("CW 1.2k", 600), ("CW 500", 250), ("CW 250", 125),
             ("AM 9k", 4500), ("AM 6k", 3000), ("AM 3k", 1500)]
    out = {"shapes": {}, "cases": []}
    for n, f in SHAPES:
        out["shapes"][n] = [list(r) for r in f()]
    print(f"{'filter':10s} {'shape':6s} {'-1dB':>7s} {'-6dB':>7s} {'-60dB':>7s} {'-80dB':>7s} "
          f"{'pb var':>7s} {'gd p-p':>7s} {'settle':>7s} {'over':>6s}")
    for name, hz in cases:
        for n, f in SHAPES:
            m = metrics(f(), hz)
            m.update(name=name, shape=n)
            out["cases"].append(m)
            print(f"{name:10s} {n:6s} {m['e1_hz']:7.0f} {m['e6_hz']:7.0f} {m['e60_hz']:7.0f} "
                  f"{m['e80_hz']:7.0f} {m['pb_var_db']:6.2f}d {m['gd_pp_ms']:5.2f}ms "
                  f"{m['settle_ms']:5.1f}ms {m['overshoot_pct']:5.1f}%")
    if json_path:
        with open(json_path, "w") as fp:
            json.dump(out, fp, indent=1)


def check(path):
    with open(path) as fp:
        have = fp.read()
    if have != header():
        sys.exit(f"design.py: {path} is not what --header makes")
    for got, want in zip(sharp(), SHARP_BEFORE):
        if any(abs(a - b) > 1e-8 * max(1.0, abs(b)) for a, b in zip(got, want)):
            sys.exit(f"design.py: SHARP row {got} is not filt.c's {want}")
    print(f"design.py: {path} matches; SHARP is filt.c's table")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--header", metavar="FILE", help="write the prototypes' header")
    ap.add_argument("--check", metavar="FILE", help="check a header against the designs")
    ap.add_argument("--report", action="store_true", help="print each shape's figures")
    ap.add_argument("--json", metavar="FILE", help="with --report: the figures as JSON")
    a = ap.parse_args()
    if a.header:
        with open(a.header, "w") as fp:
            fp.write(header())
    if a.check:
        check(a.check)
    if a.report:
        report(a.json)
    if not (a.header or a.check or a.report):
        ap.print_help()


if __name__ == "__main__":
    main()

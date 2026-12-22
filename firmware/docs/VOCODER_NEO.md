# Vocoder backend: mbelib-neo (VOCODER_BACKEND=neo)

Status: **the default** (Dennis, 2026-12-22: the best-sounding vocoder,
licence question set aside for now; `VOCODER_BACKEND=own` gives the old
one). With the RAM changes below it builds and leaves 53 KB free, heap unchanged. Nothing
here has run on a radio.

## What it is

`make VOCODER_BACKEND=neo` replaces ShackBox's own speech coders (the
AMBE+2 / D-STAR AMBE analysis and synthesis in `vocoder/ambe_enc.c`,
`ambe_dec.c`, `imbe_dec.c`, `imbe_ana.c`) with
[mbelib-neo](https://github.com/arancormonk/mbelib-neo) for decoding and
encoding:

| Codec | Used by | neo call |
|---|---|---|
| AMBE+2 3600x2450 | DMR, YSF DN/VD2, NXDN, dPMR | `mbe_processAmbe3600x2450Frame`, `mbe_encodeAmbe2450ParmsShort` |
| D-STAR AMBE 3600x2400 | D-STAR | `mbe_decodeDStarDVData` + `mbe_processAmbe3600x2400Frame`, `mbe_encodeAmbe2400ParmsShort` + `mbe_encodeDStarDVData` |
| IMBE 7200x4400 | P25 Phase 1, YSF VW | `mbe_processImbe7200x4400Frame`, `mbe_encodeImbe4400ParmsShort` |

The calls the modes and the voc task make (`ambe.h`, `imbe.h`) do not
change; `vocoder/voc_neo.c` maps them onto neo. The frame layer
(`ambe_frame.c`, `imbe_frame.c`: interleave, Golay, Hamming, scrambling) is
ours either way and stays bit-exact with MMDVMHost. M17 / Codec2
(`c2dec.c`, `c2enc.c`) is not touched.

The library is **not committed**. The Makefile fetches it at a fixed
commit, the state the DV-Audiometer uses:

- mbelib-neo `2c67e24173963651e8e237c2032fa6c9714bbd9d` (v2.6.15-3)
- plus `firmware/patches/mbelib-neo/0001-imbe-annex-f-l23-b6-step.patch`
  (IMBE, L=23, b6 step 0.068 -> 0.058 as in TIA-102.BABA Annex F; upstream
  PR 263, merged after 2.6.15, not yet released)
- `0002-ambe2450-share-dct-cache.patch`, `0003-dct-cache-pack.patch` and
  `0004-imbe-tables-bytes.patch` (ShackBox, RAM only, same values: one
  cosine cache for both AMBE variants, packed; IMBE bit tables as bytes)
- pffft-neo `fd97fd6368c3fbf392b27671140aee0c95d9f587`, built scalar
  (`PFFFT_SIMD_DISABLE`)

Built with `-Os` (`NEO_OPT`), softfp/NEON like the other vocoder code,
`-fno-fast-math`, `-ffp-contract=off`; `malloc`/`free` go to the FreeRTOS
heap (`vocoder/voc_neo_sys.c`, the encoders' state is allocated once and
then reset), stdio is a no-op, libm comes from the toolchain.

## Checks (host, 2026-12-22)

Run on the PC with `voc_neo.c` compiled for x86 against the same neo
commit and patch:

- **Decoding = neo, bit for bit.** Real DVSI-encoded announcements
  (DMRGateway, ircDDBGateway, P25Gateway; 2444 frames each) through
  ShackBox's frame layer and `voc_neo.c` give neo's own output to within
  1 LSB (rounding of neo's float path) for AMBE+2, D-STAR and IMBE; every
  frame decoded as voice.
- **Encoding.** 551 frames of clean speech per codec: every encoded frame
  survives MMDVMHost's FEC regenerate unchanged (AMBE+2, D-STAR, IMBE),
  and decodes as voice.
- **Speech quality (PESQ-NB, encode + decode, same speech):**

| Codec | ShackBox own | neo (this build) |
|---|---|---|
| AMBE+2 | 2.83 | 2.98 |
| D-STAR | 2.78 | 2.95 |
| IMBE | 2.95 | 3.01 |

  The bigger gain is receiving real D-STAR stations: on DVSI-encoded
  D-STAR frames the own decoder scores 1.80, neo 3.25 (same announcement
  as reference). The own D-STAR decoder follows classic mbelib, not DVSI.

Not checked: anything on the ARM at run time (speed in the voc task, stack
use within its 32 KB, heap use), anything on a radio.

## RAM

As fetched, neo made `.bss` end about 124 KB past the MMU table (157 KB with
the 32 KB margin `tools/ram_margin.py` asks for). Now it ends at
`0x206eeac4`, 53 KB free (own vocoder: 127 KB free), with the heap at its
576 KB, from:

| Change | Saves | Output |
|---|---|---|
| decoder and encoder of each codec in one translation unit (`vocoder/neo_*.c`), tables kept once; 0002: AMBE+2 uses AMBE 2400's identical cosine cache | ~89 KB | identical |
| 0003: IDCT cosines packed per Ji instead of a cube | ~20 KB | identical |
| 0004: IMBE `bo`/`hoba` (bit positions 0..56) as bytes, not int | ~30 KB | identical |
| pffft built scalar (`-DPFFFT_SIMD_DISABLE`) instead of NEON | ~39.5 KB | within 1 LSB |

Exact (NEON pffft) does not fit: it leaves 14.7 KB free, 17.7 KB short of
the margin. The heap would have to give up about 18 KB (576 -> 558 KB). On
the radio (2026-12-16) BBS and HOME left 183,696 bytes at a 512 KB heap,
so about 230,800 at 558 KB; SSTV asks `heap_room()` for its task (8.7 KB),
picture (163.9 KB), decoder (14.9 KB), receiver work area (about 14 KB) and
the 32 KB margin, about 234,600 bytes. So SSTV after BBS and HOME would be
refused, and neo's own heap use (below) comes on top. Scalar pffft is the
same library's own non-SIMD path.

neo takes from the heap while running: its three encoders' state
(allocated once) and the unvoiced FFT plan (about 8 KB).

Effect of the RAM changes on the output (host, same frames as above):
decoding within 1 LSB of unpatched neo for all three codecs; AMBE+2 and
IMBE encoding bit-identical; D-STAR encoding drifts from frame 231 on
(the encoder's search follows a different path after one float rounding
differs), same quality (PESQ 2.94 both).

## Licence: read before merging or shipping

- mbelib-neo is **GPL-2.0-or-later** (pffft-neo: BSD-like, fine).
- ShackBox's mode and vocoder files from OpenDMR (`src/modes`,
  `src/vocoder`) are BSD **with a non-commercial clause**; see
  `docs/LICENSES.md`. A non-commercial restriction is an "additional
  restriction" the GPL forbids, so an APP.BIN that links both **cannot be
  distributed** as it stands (GPL section 6 / 7). Private builds for your
  own radio are fine; publishing a binary is not.
- Ways out: the OpenDMR authors (va3bpf for the ShackBox/Open705 copies)
  relicense those files without the clause; or the neo build stays
  private / for testing only; or the frame-layer and mode files that the
  neo build links are replaced by non-restricted code.
- The upstream ShackBox project's rules (CLAUDE.md: "MIT only", "no GPL
  code read or copied") rule this out for upstream ShackBox; this is a
  fork decision.
- Patents: neo's own README notes that AMBE/IMBE may be covered by DVSI
  patents in some countries; the own vocoder carries the same question.

The neo source is fetched at build time and not committed. Until the
licence question is settled, a binary for publishing must be built with
`VOCODER_BACKEND=own`, which gives an image with no GPL code in it.

# Provenance of data files

Where the data that ShackBox ships (or makes with its tools) came from, and
under what terms. Code from other projects is listed in NOTICE.md.

## World map (`card/WORLD.MAP`)

The world map page's picture, `\IC-705\WORLD.MAP` on the card (5,620 bytes;
360 x 180 pixels, a degree a pixel; layout in `src/app/world_map.h`).

- **Source:** Natural Earth, 1:110m Cultural Vectors, Admin 0 – Countries
  (`ne_110m_admin_0_countries.geojson`) and 1:110m Physical Vectors, Lakes
  (`ne_110m_lakes.geojson`), from the `natural-earth-vector` repository at
  tag `v5.1.2`
  (`https://raw.githubusercontent.com/nvkelso/natural-earth-vector/v5.1.2/geojson/`).
- **Checked by SHA-256** (in `tools/mkworldmap.py`):
  - countries `6866c877d39cba9c357620878839b336d569f8c662d3cfab4cb1dbe2d39c977f`
  - lakes `eb02ecc86c82004fccbf979058bfabbbd6c2d07968c7844d38eb1c9152d2ffc9`
- **Licence:** public domain. "All versions of Natural Earth raster + vector
  map data found on this website are in the public domain. You may use the
  maps in any manner, including modifying the content and design, electronic
  dissemination, and offset printing."
  (naturalearthdata.com/about/terms-of-use; the repository's LICENSE.md.)
  Made with Natural Earth.
- **Made by:** `python3 tools/mkworldmap.py -o card/WORLD.MAP` (Pillow): the
  polygons drawn four samples a pixel each way, each pixel the majority:
  sea, land, polar land, coast, borders between countries, lakes. The
  result is committed so a build needs no network; running the tool again
  makes the same file.

## Callsign prefixes (`src/app/prefix_tab.c`)

The approximate places of digital voice callers on the world map, who send
no position: a call's prefix to a point in its country (or call district).

- **Prefixes:** the ITU's allocation of international call sign series
  (Radio Regulations, Appendix 42), written out by hand in
  `tools/mkprefix.py`, with a few prefixes amateurs use for territories
  (Alaska, Hawaii, Puerto Rico, Guam, the Canaries, Balearics, Madeira,
  Azores, Sardinia, Sicily, Liechtenstein, Falklands, Bermuda, Hong Kong,
  Gibraltar, Newfoundland, Labrador, Yukon, Prince Edward Island) and
  Fiji's 3D2. Facts, not copied from any program or list.
- **Points:** Natural Earth 1:110m countries' label points (`LABEL_Y`,
  `LABEL_X`; the same public-domain file and hash as the world map), else
  points near the capital typed into the tool for countries too small for
  that scale; the USA's ten call districts, Canada's VE areas and
  Australia's VK states by a point in each region's populated part, typed
  into the tool.
- **Made by:** `python3 tools/mkprefix.py` (writes `src/app/prefix_tab.c`,
  committed).
- **Approximate:** a country's label point, or a district's; a call kept
  after its holder moved is placed where it was issued. The map draws these
  dots hollow.

## SSTV PD, Scottie and Robot modes (`src/app/sstv_pd.c`, `src/tests/test_sstv_pd.c`, `src/tests/test_sstv_modes.c`)

The receiver's timings, VIS codes, picture sizes, frequencies and colour
conversion for the PD, Scottie (S1, S2, DX) and Robot (36, 72) modes, and
the test-only encoders that check it.

- **Source:** JL Barber (N7CXI), Silicon Pixels, "Proposal for SSTV Mode
  Specifications", presented at the Dayton SSTV forum, 20 May 2000 (the
  PD modes' data credited there to their author, Don Rotier; the modes by
  Don Rotier and Paul Turner; the Scottie and Robot data taken by the
  paper from the Robot 1200C's firmware). Read from the copy at
  `https://www.darc.de/fileadmin/filemounts/distrikte/q/ortsverbaende/01/images/SSTV/Dayton_Paper.pdf`
  (14 pages, SHA-256
  `b3747964d8b3599c7f2236717f3e6519b57a5dd86942b7f509478efcbf616d49`),
  read 2026-12-16. Used from it: the calibration header and VIS (1900 Hz
  300 ms, 1200 Hz 10 ms, 1900 Hz 300 ms; start bit 1200 Hz, seven bits LSB
  first, 1100 Hz a one and 1300 Hz a zero, even parity, stop bit 1200 Hz,
  each 30 ms; the picture right after the stop bit); the PD VIS codes
  (PD50 93, PD90 99, PD120 95, PD160 98, PD180 96, PD240 97, PD290 94),
  sizes (320x256, 320x256, 640x496, 512x400, 640x496, 640x496, 800x616),
  scan times (91.520, 170.240, 121.600, 195.584, 183.040, 244.480,
  228.800 ms) and transmission times (49.7, 90.0, 126.1, 160.9, 187.1,
  248.0, 288.7 s: the test checks the table gives these); the timing
  sequence (sync 20.000 ms at 1200 Hz, porch 2.080 ms at 1500 Hz, Y of
  the first line, R-Y and B-Y averaged over the two lines, Y of the second
  line); 1500..2300 Hz for 0..255 (3.1372549 Hz a step); Appendix B's Y,
  R-Y, B-Y to RGB and back (ITU-R BT.601 scaling).
  Added 2026-12-16 from the same copy: the Scottie modes' VIS codes
  (Scottie 1 60, Scottie 2 56, Scottie DX 76), RGB scanned green, blue,
  red, 256 lines of 320, colour scan times (138.240, 88.064, 345.6 ms) and
  transmission times (109.6, 71.1, 268.9 s, checked by the test), and the
  timing sequence: a 9.0 ms 1200 Hz "starting" sync on the first line
  only, then each line separator 1.5 ms 1500 Hz, green, separator 1.5 ms
  1500 Hz, blue, sync 9.0 ms 1200 Hz, porch 1.5 ms 1500 Hz, red (the sync
  between blue and red). Robot 36: VIS 8, Y, R-Y, B-Y, 240 lines, 36 s;
  each line sync 9.0 ms 1200 Hz, porch 3.0 ms 1500 Hz, Y 88.0 ms,
  separator 4.5 ms (1500 Hz on even lines, 2300 Hz on odd), porch 1.5 ms
  1900 Hz, then 44 ms of R-Y (even lines) or B-Y (odd), each averaged over
  the two lines. Robot 72: VIS 12, 240 lines, 72 s; sync 9.0 ms 1200 Hz,
  porch 3.0 ms 1500 Hz, Y 138 ms, separator 4.5 ms 1500 Hz, porch 1.5 ms
  1900 Hz, R-Y 69 ms, separator 4.5 ms 2300 Hz, porch 1.5 ms 1500 Hz, B-Y
  69 ms. The paper gives no width for the Robot modes; 320 pixels a line is
  our choice. Not from it, our own: Robot 36's lines counted even from the
  first after the VIS; the separators' tones are sent by the test encoder
  but not used by the receiver (it goes by the line's count).
- **Licence / terms:** the paper says it presents the specifications "for
  use or publication by anyone who finds them useful". Facts and numbers
  only are used; no text or code from it, or from any SSTV program, was
  copied. No GPL/LGPL SSTV source (QSSTV, slowrx, MMSSTV-derived code) was
  read.
- **Tables made here:** the mixer's cosine at 1700 Hz, the 31-tap
  Hamming-windowed low-pass (1300 Hz at 12 kHz) and the arctangent table in
  `sstv_pd.c` were computed by a short script from their formulas (given
  in the comments); nothing else is external.
- **Checked against:** only our own encoders in the tests, written from the
  same paper. Not against another SSTV program, a recording, or a station
  on the air.

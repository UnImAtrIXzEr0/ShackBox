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

## Japan's band plan (`src/drivers/tx_guard.c`, `tx_guard_bands_jp`)

The transmit guard's Japanese plan (`tx region jp`): the edges of Japan's
amateur allocations from 1.9 MHz to 430 MHz.

- **Source:** the Ministry of Internal Affairs and Communications' use
  classification for the amateur service, 「アマチュア業務に使用する電波の
  型式及び周波数の使用区別」, 令和5年3月22日 総務省告示第80号 (in force
  2023-09-25), last amended by 令和7年7月17日 総務省告示第259号 (which
  changed only the 2.4, 5.7 and 10 GHz repeater segments), as drawn in the
  MIC's own chart of it
  (`https://www.soumu.go.jp/main_content/001040318.pdf`, "最終改正 令和７年
  ７月17日総務省告示第259号").
- **Checked against:** the JARL band plan in force from 2025-07-17
  (`https://www.jarl.org/Japanese/A_Shiryo/A-3_Band_Plan/bandplan20250717.pdf`);
  every edge the IC-705 covers agrees. Both read 2026-12-16.
- **Licence:** facts (frequency edges from a government notice), typed in
  by hand; no text or table copied.
- **Not legal advice:** a programmer's reading, not checked by anyone
  licensed in Japan. The segments by emission within each band, the
  500 Hz limit in 1907.5-1912.5 kHz, the 2 kHz limit in 10.12-10.15 MHz
  and the J model's power limits are not modelled.

## SHARC C runtime constants (`src/dsp/rt`)

Not a data file, but the only outside constants in DSPPROG.BIN's runtime:
the MODE1 bit masks in `crt0.s` (RND32 bit 16 set; bits 0-7, 10, 13-15,
21-24 cleared), the fixed register values (M5 = M13 = 0, M6 = M14 = 1,
M7 = M15 = -1, L registers 0), the stack layout (I7 the stack pointer at
the top word, I6 the frame pointer) and the call sequence.

- **Source:** Analog Devices, *SHARC Processor Programming Reference*,
  rev 2.4 (82-000500-01), Table A-1 and the Register Listing; *ADSP-21000
  Family C Tools Manual*, 3rd ed. (1995), sections 3.2.7, 4.2.1 and 4.2.3.
  Facts about the hardware and the compiler's interface, taken from the
  documents, not code; the full list is in `src/dsp/rt/README.md`.
- **Not used:** the sharc-toolchain's own runtime sources (no licence);
  only their symbol names and section names and sizes were looked at.

## SSTV PD modes (`src/app/sstv_pd.c`, `src/tests/test_sstv_pd.c`)

The PD-mode receiver's timings, VIS codes, picture sizes, frequencies and
colour conversion, and the test-only encoder that checks it.

- **Source:** JL Barber (N7CXI), Silicon Pixels, "Proposal for SSTV Mode
  Specifications", presented at the Dayton SSTV forum, 20 May 2000 (the
  PD modes' data credited there to their author, Don Rotier; the modes by
  Don Rotier and Paul Turner). Read from the copy at
  `https://www.darc.de/fileadmin/filemounts/distrikte/q/ortsverbaende/01/images/SSTV/Dayton_Paper.pdf`
  (55 pages, SHA-256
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
- **Licence / terms:** the paper says it presents the specifications "for
  use or publication by anyone who finds them useful". Facts and numbers
  only are used; no text or code from it, or from any SSTV program, was
  copied. No GPL/LGPL SSTV source (QSSTV, slowrx, MMSSTV-derived code) was
  read.
- **Tables made here:** the mixer's cosine at 1700 Hz, the 31-tap
  Hamming-windowed low-pass (1300 Hz at 12 kHz) and the arctangent table in
  `sstv_pd.c` were computed by a short script from their formulas (given
  in the comments); nothing else is external.
- **Checked against:** only our own encoder in the test, written from the
  same paper. Not against another SSTV program, a recording, or a station
  on the air.

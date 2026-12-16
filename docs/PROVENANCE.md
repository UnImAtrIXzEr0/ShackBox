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

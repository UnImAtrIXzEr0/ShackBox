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

## Satellites (`src/app/sat_*.c`, `docs/sat/SATS.TXT`, `sim/card/IC-705/SAT/`)

- **SGP4/SDP4** (`sat_sgp4.c`): a C port of ShackBox's own Rust crate
  `crates/sat` (MIT), which was written from the published equations:
  F. R. Hoots and R. L. Roehrich, *Models for Propagation of NORAD Element
  Sets*, Spacetrack Report No. 3 (1980, US government work), and D. A.
  Vallado, P. Crawford, R. Hujsak and T. S. Kelso, *Revisiting Spacetrack
  Report #3*, AIAA 2006-6753. Vallado's own code was not read. Constants:
  WGS-72 (the model's own), WGS-84 for the observer (NIMA TR8350.2), the
  IAU 1982 sidereal time, c = 299792.458 km/s.
- **Double maths** (`sat_math.c`): our own. The argument reduction's
  split of pi/2 into three parts (PIO2_1, PIO2_2, PIO2_2T) uses the values
  published in fdlibm's `e_rem_pio2.c` (Sun Microsystems, freely
  redistributable with its notice; the numbers only, not its code), and the
  cube root's first guess the well-known exponent-third bit trick.
- **Test vectors** (`src/tests/data/sat/SGP4-VER.TLE`, `tcppver.out`):
  the verification element sets and reference states published with Vallado
  et al. 2006 (CelesTrak), as copied inside the MIT-licensed python-sgp4
  2.27 package (the two data files only; none of its code used). Test data,
  not shipped.
- **Reference passes** (`src/tests/data/sat/passes_ref.txt`): computed by
  ShackBox's library (`crates/sat/tests/ref_passes.py`, NumPy, its own
  frame and a one-second scan); not shipped.
- **Example downlinks** (`docs/sat/SATS.TXT`, also the simulator's card):
  facts from AMSAT's FM Satellite Frequency Summary (updated 2026-11-15)
  and Linear Satellite Frequency Summary (updated 2026-10-31), amsat.org,
  read 2026-12-16; ISS 145.800 FM (ARISS) from the same FM page. Marked in
  the file as examples, to be checked before use.
- **Element sets for the simulator** (`sim/card/IC-705/SAT/TLE.TXT`):
  eight satellites from CelesTrak's "Amateur Radio" group, fetched
  2026-12-16 (orbital elements from the US Space Force's public catalogue,
  redistributed by CelesTrak); the NORAD numbers in SATS.TXT were checked
  against it. Stale within weeks: for the simulator's screenshots only.
  The release does not ship it (`SAT` is a private folder in
  `tools/release.py`).

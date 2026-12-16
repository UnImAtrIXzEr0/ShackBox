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

## PSK31 Varicode (`src/app/psk_dec.c`)

The PSK receive page's character table (128 codes, ASCII 0 to 127).

- **Source:** G3PLX's Varicode, published with PSK31 (Peter Martinez, G3PLX,
  "PSK31: A New Radio-Teletype Mode", Radio Communication, December 1998
  and January 1999), as printed in the ARRL's "PSK31 Spec" (prepared by
  Steven L. Karty, N5SK; arrl.org/psk31-spec, read 2026-12-16) and checked
  code by code against the table in Wikipedia's "Varicode" article (read
  the same day). The ARRL page's flattened layout gives `Z` the code of
  `Y`, shifts `Z` to `` ` `` one place, and prints `p` as `1111111` (the
  code of `I`); Wikipedia's table, with every code different, is the one
  used. Typed as data from the published table; no program's source (fldigi
  and the other GPL PSK31 programs included) was read.
- **The same table** as ShackBox's library (shackbox-modes,
  `crates/psk/src/varicode.rs`, branch `psk31-rx`), compared there entry by
  entry with Wikipedia's.
- **Licence:** a published standard's code table; facts.

The receiver itself (`src/app/psk_dec.c`) is our own, a C port of the
library's `crates/psk/src/rx.rs`, written from the published descriptions
above (and Steve Ford, WB8IMY, "PSK31 - Has RTTY's Replacement Arrived?",
QST, May 1999). The test signal (`src/tests/host/psk_gen.c`) is written from
the same descriptions.

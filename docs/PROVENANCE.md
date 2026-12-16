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

## Time zones (`src/app/tz_tab.c`, `src/app/tz.c`)

The automatic UTC offset (SET > Time Set > UTC Offset Mode: Auto (GPS)):
which time zone a GPS position is in, and that zone's daylight saving.

- **Zones, offsets and DST rules:** the IANA tz database (public domain:
  "This database is in the public domain"; www.iana.org/time-zones), as it
  stands from 2026-12 (tzdata 2026f). The zone names (`America/New_York`),
  standard offsets and the rules in `tz.c` (`tz_rules[]`, the database's
  `Rule` lines written as month, "Sun>=8"/"lastSun", time and wall /
  standard / UTC) were typed in from it. Changes before December 2026 are
  not kept (for example British Columbia, Alberta, Manitoba and Morocco
  ending DST in 2026): the radio only needs the rules from its own date on.
- **Where each zone is:** rectangles typed in by hand in `tools/mktz.py`
  from geographic facts (the latitude or longitude of a state, province or
  country border, a river, a city), not traced or copied from any map or
  boundary dataset. In particular no data from timezone-boundary-builder
  (ODbL, share-alike) or OpenStreetMap is used. The first rectangle that
  holds the position wins, so exceptions come first (Arizona before the
  Mountain band, Saskatchewan, the Indiana and Kentucky counties, Michigan's
  western Upper Peninsula and so on).
- **Checked:** `tools/mktz_vectors.py` writes `src/tests/tz_vectors.h`
  from the PC's own copy of the database (Python's `zoneinfo`): each zone's
  offset on 15 December 2026, 15 January and 15 July 2027-2030, and the
  minute before and the minute of every change to the end of 2030 (2,892
  values, 206 zones). `test_tz` checks `tz.c` against all of them, plus the
  US, EU, Australian and New Zealand changes at their exact minutes and
  about 170 places by their well-known coordinates.
- **Made by:** `python3 tools/mktz.py` (writes `src/app/tz_tab.c`,
  committed; `make test` fails if it is out of date). After a tzdata
  release that changes a rule: edit `tools/mktz.py` or `tz_rules[]`, run
  both tools, and the tests show what moved.
- **Approximate:**
  - Borders are coarse: within roughly 10-50 km of a zone border (and
    more in places: the Navajo Nation, which keeps DST inside Arizona;
    Lloydminster; NW Ontario along the Rainy River; the Aegean islands
    by Turkey; Kashmir; Indochina's borders with China) the neighbour's
    zone may be picked. Where neighbours share a rule and offset only the
    name shown is wrong (a Dutch border town may show `Europe/Berlin`).
  - Where no rectangle holds the position (the open sea, and the few
    places not listed: Antarctica, some small islands) the nautical
    offset, round(longitude / 15) hours, is used and shown as
    "Sea UTC-3 (approx.)".
  - Not followed: Lord Howe Island's half-hour DST, the Palestinian
    territories' own rules (they get Israel's), and any rule the database
    adds after tzdata 2026f.
  - The radio shows the zone it picked (SET > Time Set > Time Zone, and a
    line on the CLOCK page); UTC Offset Mode: Manual overrides it.
- **Privacy:** the position is used only for the lookup, kept in RAM (the
  last place looked up, to see a move), never written to the card, logged
  or sent. The only thing saved is the choice, Manual or Auto (one byte in
  `SETTINGS.BIN`).
- **Size:** 206 zones and 464 rectangles: 9,540 bytes of constant data in
  `APP.BIN` (the rectangles 10 bytes each, the zones 8 and their names);
  the code (`tz.c`, `tz_clock.c`) about 2.9 KB more, and 32 bytes of RAM.

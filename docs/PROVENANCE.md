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

## D-STAR position reports (`src/modes/dprs.c`)

How D-STAR callers' positions are read from the slow data, for the CLOCK
page's map (receive only; the positions are shown on screen and kept
nowhere else). Formats only: no code was taken from any program, and no
GPL D-STAR software was read.

- **JARL, D-STAR standard STD 7.0**
  (`https://www.jarl.com/d-star/STD7_0.pdf`, read 2026-12-16): 6.1.3, the
  slow data's mini headers (0x3X "simple data", 1 to 5 characters a block;
  D-PRS is carried as simple data); 6.2 and 6.6, the frame a gateway sends
  for a lost packet (data E7 84 76 with the silence voice frame
  9E 8D 32 88 26 1A 3F 61 E8), taken as frames lost; 6.7, the GPS mode's
  lines (1 to 3 NMEA sentences, an 8-character call, a 20-character
  message); 6.8, D-PRS ("$$CRC" and four characters, the call with its
  SSID, APRS fields, "_" for a time not known).
- **Pete Loveall AE5PL, "APRS and D-STAR = D-PRS"** (2007,
  `https://www.aprs-is.net/images/D-PRS.pdf`): the GPS-A CRC (the CCITT CRC
  of the radio header, reflected 0x1021 from 0xFFFF, inverted) over the line
  from the call's first character to the carriage return, which is included;
  the identification line "MYCALL I,GPS MESSAGE" with its comma ninth; a
  GPS sentence not in lock not shown. Its example line
  `$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/` is a test fixture
  (`src/tests/test_dprs.c`, `src/tests/test_dstar_pos.c`); its CRC was also
  checked by an independent script.
- **TAPR, APRS Protocol Reference 1.0.1**: position reports (chapter 8)
  and compressed positions (chapter 9; its example `/5L!!<*e7>` for 49 deg
  30 min N, 72 deg 45 min W is a test fixture).
- **NMEA 0183 GGA, RMC, GLL**: the widely published example sentences
  (`$GPGGA,123519,4807.038,N,...*47`, `$GPRMC,123519,A,...*6A`,
  `$GPGLL,4916.45,N,12311.12,W,225444,A*31`) are test fixtures; their
  checksums were checked by an independent script.
- The calls in the simulator script `sim/scripts/dprs.txt` are made up.

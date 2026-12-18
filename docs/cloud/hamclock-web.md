# cloud/hamclock-web: HamClock web page (library and browser side)

Built by a cloud session on 2026-12-18 with no radio. PC-tested only.
Not merged into master; the local session reviews and merges, and adds
the firmware endpoint. Item: "HamClock web page (Bruce, 2026-12-18)".
Design and formats: docs/HAMCLOCK_WEB.md.

## What was built

- `crates/hamclock` (no_std, no allocation, no floating point):
  - `spots`: heard stations, one entry per call and source (FT8, FT4,
    WSPR, APRS, DV), placed by a sent position, a grid centre or a call
    prefix's point; the newest report kept; the oldest given up when full;
    expiry.
  - `feed`: the page's JSON (own position and grid, UTC, frequency, band
    and mode, solar values each with its time, stations newest first).
    Always whole JSON, never half a record, at any buffer size.
  - `grid` (Maidenhead 2-8 characters, both ways), `band` (names 2200 m to
    70 cm), `time` (UTC dates and ISO time tags).
  - `solar`: readers for NOAA SWPC's planetary K JSON (2026 object layout
    and the older header-row layout), 10.7 cm flux JSON, GOES X-ray JSON,
    daily solar and daily geomagnetic text files; `Solar::merge` keeps the
    newer value. With them a small JSON walker (`jscan`) and an integer
    decimal parser (`num`).
- `crates/shackbox-ffi`: `src/hamclock_if.rs`, `include/shackbox_hamclock.h`
  (`sbx_hamclock_clear/count/expire/spot/solar_file/solar_clear/
  solar_get/json`), `c/test_hamclock.c` (in the Makefile). 96 stations,
  about 5 KB of `.bss`. Integers and pointers only; `abi_guard` lists the
  new file and header.
- `web/hamclock.html` + `web/hamclock.js`: the page (map from the radio's
  `WORLD.MAP`, day/grey line/night and sub-solar point computed in the
  browser, own position, stations by source/fix/age, clocks, radio and
  solar header, station list when there is room, tap for distance and
  bearing, centre on own longitude, optional "NOAA from here" fetch by the
  browser). Responsive from phone portrait to ultra-wide.
- Docs: docs/HAMCLOCK_WEB.md (feed format, wiring proposal, page, solar
  research: sources, terms, HTTPS), docs/PROVENANCE.md rows.

## Tests that ran

All on 2026-12-18, on this branch (master 8561dde2 plus these commits):

- `cargo test -j 2 --workspace --release` (Windows host): 1228 passed,
  0 failed, 27 ignored (the ignored ones are real-recording tests,
  including the new `real_swpc_files`).
- `crates/hamclock`: 28 unit tests (number parser, time tags against
  Python's datetime, every day 1970-2105, Maidenhead both ways through
  every subsquare pattern, bands, the table, the JSON walker on broken,
  deep and cut input); `tests/feed.rs` (the feed parsed by an independent
  strict JSON parser at every buffer size from 0 up: whole JSON or
  nothing, the newest first, never fewer stations in a bigger buffer; the
  documented example byte for byte; unknown parts left out; 64 longest
  records); `tests/solar.rs` (each reader on made-up SWPC files in both
  K-index layouts, merging, wrong files refused, every cut of each file,
  every flipped byte of the text files).
- Ignored test run by hand on the real SWPC files of 2026-12-18 (not
  committed): all five read; the page's JS readers gave the same values.
- `cargo clippy -j 2 --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` in WSL (gcc, Open705 clone for
  `modes.h`): all C tests pass, `test_hamclock: ok` included.
- `node web/test/hamclock.test.js firmware/card/WORLD.MAP`: ok (also
  `node web/test/o7map.test.js`: ok). `web/test/webptt.test.js` fails on
  this Windows checkout only because `core.autocrlf` gives its vectors file
  CRLF endings: not from this branch, not changed.
- Headless Chrome screenshots against a mock radio (a node script serving
  a made-up feed and the real WORLD.MAP; not committed) at 1600x900,
  2560x1080, 800x480, 600x1000 and with no map and no radio: map, night
  and grey line, sun, stations, labels, header, list placement and the
  fall-backs looked right. (A 390-pixel-wide window could not be tested:
  headless Chrome lays out wider than that.)

## Not done / not tested

- Nothing in the firmware: no web server endpoints, no decoder calls to
  `sbx_hamclock_spot`, no solar fetching. Never run on a radio; the
  feed's size and the page's load on the radio's web server are unmeasured.
- The radio's Wi-Fi module was not checked for HTTPS (TLS) client support;
  SWPC requires HTTPS, so the radio cannot fetch it until that is known.
  The ESP32 companion path is documented, not built.
- The page's "NOAA from here" fetch was not run live in a browser (its
  readers were run in node on real SWPC files, and SWPC's CORS header was
  checked with curl).
- The "Centre on me" view was checked by the node projection test only,
  not in a screenshot (it needs a click or local storage).
- No propagation estimates (MUF, band conditions): only the raw solar
  numbers.
- The map is the 1-degree `WORLD.MAP`: blocky on a large screen (smoothed
  when scaled). A finer map would be a second, larger file.
- Prefix-placed DV stations need the firmware's prefix table; the library
  only stores the point it is given.

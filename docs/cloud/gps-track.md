# cloud/gps-track: GPS track logger

Built by a cloud session on 2026-12-17 with no radio. PC-tested only.
Not merged into master; Bruce's local session reviews and merges. Part of
the stock-parity item "GPS track logger". Claimed as cloud/gps-track at
about 19:17 UTC, before CLAUDE.md (14:16 ET note) queued a "cloud/gpslog"
for a later cloud session: the same commits are also pushed as
cloud/gpslog so that session skips it. Merge either name, not both.

## What was built

- `crates/track` (no_std, no allocation, `libm` only):
  - `Decimator`: which fixes to keep. The first; any fix 25 m or more
    from the last kept point; a turn of 20 degrees or more while moving
    (1 m/s or faster) and at least 5 m on; a heartbeat every 5 minutes
    while parked. GPS jitter while parked is not logged. Fixes off the
    globe or not later than the last kept are dropped. A gap of more than
    10 minutes marks a new segment. All settable (`Policy`).
  - `short_distance_m` (equirectangular, across the date line).
  - Text for the card: `gpx_begin` / `gpx_point` / `gpx_end` (GPX 1.1,
    `ele` and `time`; segment breaks; the track name XML-escaped) and
    `CSV_HEADER` / `csv_point` (UTC time, lat, lon, altitude m, km/h,
    course; a power cut loses at most the last line). UTC dates from
    seconds since 1970 by the usual era/day-of-era arithmetic.
- `crates/shackbox-ffi`: `src/track_if.rs`, `include/shackbox_track.h`
  (`sbx_track_init/begin/offer/end/counts`), `c/test_track.c`. Integers
  and pointers only; `abi_guard` covers both files.

## Tests that ran (all pass)

- `cargo test --workspace --release` (master with this branch): 128 test
  binaries, 767 passed, 0 failed, 21 ignored (those are other crates'
  real-recording tests); 7 in `crates/track/tests/track.rs`.
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (with a clone of Open705): all C
  tests pass, `test_track` included.
- `crates/track/tests/track.rs`: UTC dates against Python's datetime
  (1970, 2000-02-29, 2024-02-29, 2026, 2100-02-28, 2106) and every day for
  140 years advancing by one; distances (0.001 degree, one minute, at 60
  degrees north, across the date line); exact CSV and GPX lines, escaping,
  segment breaks, buffers too small; a simulated drive (20 m/s east for
  5 min: a point every 2 s; the corner kept; south for 2 min) then an hour
  parked with +-3 m jitter: exactly 12 heartbeats; segments, bad fixes,
  time going backwards, slow turns ignored; a whole 2000-fix GPX file with
  a power-off gap: balanced tags, 2 segments (also parsed once by
  Python's xml.etree by hand: 2 segments, 668 points).

## Not done / not tested

- Not wired into the firmware (GPS fixes in, a file on the card, a
  setting to turn it on); no real GPS data was used.
- GPX has no speed or course (not in GPX 1.1's core); the CSV has them.
- A GPX file cut off by a power loss has no closing tags (most programs
  still read it; the CSV form is the safe one).

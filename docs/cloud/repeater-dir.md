# cloud/repeater-dir: repeater directory by GPS

Built by a cloud session on 2026-12-17 with no radio. PC-tested only.
Not merged into master; Bruce's local session reviews and merges. Part of
the stock-parity item "the repeater directory by GPS".

## What was built

- `crates/repeaters` (no_std, no allocation; uses `aprs`'s great-circle
  distance and bearing):
  - `Reader`: the user's repeater CSV one line at a time (format in
    `docs/REPEATERS.md`: header by name in any order, `#` comments,
    quoted fields, offset or input, CTCSS, DCS, mode, call, name,
    latitude/longitude), integer fixed-point parsing (kHz, 0.1 Hz, 1e-7
    degree), bad lines counted and skipped.
  - `Nearest<N>`: keeps the N nearest that pass a filter (largest
    distance, bands, modes, and "ahead": a cone around the course, with
    anything within 5 km always kept), in distance order, without holding
    the file in memory.
- `crates/shackbox-ffi`: `src/rptdir_if.rs`, `include/shackbox_rptdir.h`
  (`sbx_rptdir_begin/line/count/get/stats`, 16 kept, 72-byte struct),
  `c/test_rptdir.c`. Integers and pointers only; `abi_guard` covers both.
- `docs/REPEATERS.md`: the file format for users. No list ships.

## Tests that ran (all pass)

- `cargo test --workspace --release`: 106 test binaries, 584 tests, 0
  failed (10 in `crates/repeaters/tests/repeaters.rs`, 1 layout test in
  the ffi crate).
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (with a clone of Open705): all C
  tests pass, `test_rptdir` included (layout; a 7-line file with a
  comment, a CR line end, a D-STAR repeater and a far one filtered out, a
  bad line counted; distances and fields read back).
- `crates/repeaters/tests/repeaters.rs`: fixed-point numbers and bad
  ones; lines with empty fields, quotes with commas, bad values,
  unclosed quotes, too many columns; header in any order with Input and
  DCS; a header without a position column refused; every mode name;
  Boston to New York 306 km at 225-240 degrees; the 8 nearest of 60
  random repeaters equal a brute-force sort (50 rounds); band, mode and
  distance filters; the ahead cone (east kept, west and north dropped, a
  close one behind kept, across north); a whole file; 200 000 random
  lines without a panic.

## Not done / not tested

- No real repeater list was tried (none can be shipped or fetched here).
- Not wired into the firmware (reading the card file, a screen, GPS
  position and course); the card path is the firmware's choice.
- The band filter uses US band edges (only for filtering a list).

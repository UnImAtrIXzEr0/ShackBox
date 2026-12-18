# cloud/aprs-qsy: frequencies in APRS packets (QSY from beacons)

Built by a cloud session on 2026-12-17 with no radio. PC-tested only.
Not merged into master; Bruce's local session reviews and merges. Part of
the stock-parity item "APRS alerts and QSY from beacons" (the QSY half;
alerts not done).

## What was built

- `crates/aprs/src/freq.rs` (no_std, no allocation, no floats), from
  WB4APR's APRS frequency spec (AFRS, 2019):
  - `from_comment`: `FFF.FFFMHz` / `FFF.FF MHz` (unit case-insensitive)
    at the start of a comment, after a 7-byte data extension (`CSE/SPD`,
    `PHGphgd`, `DFSshgd`, `RNGrrrr`) with or without a `/` or space, or
    after a Mic-E radio type byte; microwave forms `A96.000MHz` (A-O) and
    `__1.296GHz`; then the optional fields in any order until the first
    word that is not one: `Tnnn`/`Cnnn` (mapped to the standard CTCSS
    tone, e.g. T107 = 107.2 Hz), `Dnnn` (DCS), `1750`, `Toff`, lower case
    = narrow, `+xxx`/`-xxx` (10 kHz; `-000` forced simplex), `Rnnm`/`Rnnk`,
    `FFF.FFFrx`, `D-STAR` and `D-STAR>CALLSN A`.
  - `from_object_name`: frequency objects (`146.94-ab`, `147.105xy`); the
    object's comment then starts with the fields, and a frequency in the
    comment is its receive side (crossband).
  - `from_packet`: positions, objects (EchoLink/IRLP style too), status
    text (with or without a `DDHHMMz` time) and `QSY FFF.FFFMHz` messages
    with `!` (now), `?` (ask) or `.` (on TUNE).
- `crates/shackbox-ffi`: `src/aprsfreq_if.rs`, `include/shackbox_aprsfreq.h`
  (`sbx_aprs_freq(dst, info, n, out)`: one packet's information field in,
  a 68-byte struct out), `c/test_aprsfreq.c`. Integers and pointers only;
  `abi_guard` covers both files.
- Read only: the screen decides whether to tune (and should always ask
  for a `QSY ...!` from someone else); nothing here touches transmit.

## Tests that ran (all pass)

- `cargo test --workspace --release`: 104 test binaries, 585 tests, 0
  failed (12 in `crates/aprs/tests/freq.rs`).
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (with a clone of Open705): all C
  tests pass, `test_aprsfreq` included (struct layout; a position, a
  frequency object, a QSY message, a D-STAR status; no frequency; NULLs).
- `crates/aprs/tests/freq.rs`: every comment example in the spec;
  optional fields (Toff, forced simplex, 1750 wide and narrow, largest
  offset, alternate receive, unit case, stop at the first non-field);
  all 50 CTCSS tones from their whole hertz; all data extensions and
  delimiters in the spec; every microwave letter in the spec's table and
  the GHz form; D-STAR forms; things that are not frequencies; position,
  object (frequency name, crossband, EchoLink), status, timestamped
  status and QSY messages through the real AX.25 frame decoder and APRS
  parser; 200 000 random strings without a panic.

## Not done / not tested

- Never run against packets heard on the air or from APRS-IS; only the
  spec's examples and packets written here.
- The standard offset when none is sent (region rules) is left to the
  radio; nothing picks the repeater's input frequency.
- The spec says the QSY message format is not fixed yet; other programs
  may use other wording.
- Not wired into the firmware's APRS station list or a TUNE button.
- "APRS alerts" (the other half of the item) is not built.

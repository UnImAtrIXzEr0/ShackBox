# cloud/dstar-dr: D-STAR DR mode logic (routes, header, repeater list)

Cloud session, 2026-12-17. No radio; everything below ran on a PC.
Not merged: Bruce's local session reviews and merges. Part of the stock
parity item "D-STAR DR". Library only; nothing here transmits.

Overlap: the general repeater directory by GPS is on branch
`cloud/repeater-dir` (`crates/repeaters`, all modes, any CSV). This crate
keeps only what DR mode needs on top: module and gateway calls, the Icom
style list columns, and the 8 nearest D-STAR repeaters. If both merge,
the nearest search could move to `crates/repeaters` later.

## What was built

- `crates/dstar-dr` (no_std, no allocation, `libm` only):
  - Call fields (8 characters, upper case, A-Z 0-9 `/` space) and
    repeater fields (call padded to 7 + module letter, `N0RPT  B`; the
    gateway is module G).
  - `Route` (UR, RPT1, RPT2): simplex (`CQCQCQ`, `DIRECT`, `DIRECT`),
    local CQ, gateway CQ to another repeater (`/` + call in 6 places +
    module; 7-character calls refused, they do not fit), callsign routing,
    and gateway-software commands (link `REF001CL`, unlink/echo/info
    `       U/E/I`), plus `kind()` for the screen.
  - The 41-byte radio header (flags 1-3, RPT2, RPT1, YOUR, MY1, MY2,
    P_FCS = CRC-16 X.25 low byte first; flag 1 bit 6 unless RPT1 is
    DIRECT) and its reader with the CRC check; a reply route to a heard
    station (callsign routing back through the same module; RPT1/RPT2 in
    either order; heard direct, answer direct).
  - `ListReader`: a repeater list one line at a time, header by name:
    our CSV `Name,Call,Module,Frequency,Offset,Latitude,Longitude` (MHz,
    signed offset, decimal degrees; documented in the crate and the C
    header) or the Icom style (`Repeater Call Sign`, `Gateway Call Sign`,
    `Frequency`, `Dup`, `Offset`, `Latitude`, `Longitude`, `Name`).
    **The Icom column names are from memory: not checked against a real
    file** (a web search on 2026-12-17 found the IC-705 manual's CSV
    pages but not the column list). `#` comments, quoted fields; bad lines
    counted.
  - `Nearest<N>`: the N nearest with a position (haversine), optional
    distance limit, nearest first.
- `crates/shackbox-ffi`: `src/dstar_if.rs`, `include/shackbox_dstar.h`
  (`sbx_dstar_route/header/parse/reply`, `sbx_dstar_list_*`,
  `sbx_dstar_near_*`; a 56-byte struct with a layout test),
  `c/test_dstar.c`. Integers and pointers only (abi_guard covers it).

## Sources

- Header layout, CRC and the DIRECT rule: the JARL D-STAR specification's
  header description, as commonly published; checked against 4 headers
  made by running Open705's `dstar_header_make` once as a tool (only the
  bytes are kept: that file carries VA3BPF's non-commercial clause, so no
  code of it is used or linked).
- Routing conventions (`/` gateway CQ, callsign routing, RPT2 = gateway):
  Icom's D-STAR manuals and common practice. Reflector commands: a
  gateway-software convention, not in the JARL specification; no gateway
  code was read (ircDDBGateway and others are GPL).

## Tests that ran (all pass)

- `cargo test --workspace --release` (master 4eaedcc + this branch):
  136 test binaries, 829 passed, 0 failed, 26 ignored (the ignored ones are other crates' real-recording
  tests).
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (Open705 clone next to the repo):
  every C test passes, `test_dstar` included.
- `crates/dstar-dr` (2 unit + 10 integration tests): CRC-16/X-25 check
  value 906E; call and module fields; every route kind and its refusals
  (bad module, 7-character gateway call, CQCQCQ as a station); the 8-
  character link ambiguity (a UR ending in letter + L reads as a link, as
  a gateway would take it); 4 headers byte-for-byte against the
  reference; header round trip and all 328 single-bit flips refused; reply
  routes (both RPT orders, simplex); our list format (quotes, missing
  position kept but never "nearest", bad lines); Icom style with
  DUP-/DUP+/OFF; distances (Boston-New York about 306 km, across the date
  line); the 8 nearest of 60 random repeaters equal a full sort in 50
  rounds, with and without a 40 km limit; 200,000 random lines without a
  panic.
- `c/test_dstar.c`: every route through C, a header (reference P_FCS
  03 06), parse, reply, one flipped bit refused, a 6-line list read line
  by line (3 repeaters, 1 bad), nearest first.
- All calls are made up (N0CALL, N0RPT, KA1RPT, N1ABC...).

## Not done / not tested

- Nothing on a radio: no DR screen, no real repeater, no reflector, no
  real Icom list file. Whether a repeater sends RPT1/RPT2 swapped on its
  output is handled both ways but not observed.
- Terminal/AP mode and the rest of the D-STAR gateway side are not here.
- Transmit stays the firmware's, behind its transmit switch, power cap,
  SWR trip and watchdog.

## Not reached this run

- Item 5 of this session's list (a PC-testable piece of USB audio or
  D-STAR Terminal/AP mode framing) was not started: Terminal/AP mode runs
  Icom's own gateway protocol, for which no public specification was
  found in the time left, and nothing half-done is pushed. For the next
  cloud run.

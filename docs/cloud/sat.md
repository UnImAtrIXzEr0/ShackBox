# cloud/sat: satellite tracking, receive side

Branch `cloud/sat` (cloud session, 2026-12-17). Step (1) of "Satellite
mode" in CLAUDE.md: orbit prediction, pass list, sky plot and Doppler, as a
`no_std`, allocation-free crate plus its C interface. **Nothing here
transmits or tunes the radio, and nothing has run on a radio.** No changes
to `firmware/`, `site/` or `CLAUDE.md`.

## What was built

`crates/sat` (`no_std`, no allocation, `libm` only; builds for
`armv7a-none-eabihf`):

- `tle`: two-line element sets: every field SGP4 needs, both column-69
  check digits, Alpha-5 catalog numbers, two-digit years (57-99 = 19xx),
  range checks, errors by kind. `CardFile` reads a card file of several
  sets (CelesTrak's 3LE text: optional name line, `0 ` prefix, `#`
  comments, blank lines, CR LF), reports a broken set with its line number
  and carries on; a broken set cannot swallow the next set's lines.
- `sgp4` + `deep`: SGP4 with the SDP4 deep-space terms (lunar-solar
  secular and long-period terms, 12- and 24-hour resonance integration),
  WGS-72, Vallado 2006's "improved" mode, the published error codes. All
  `f64` (the module doc says why `f32` is not good enough).
- `look`: observer from GPS latitude, longitude and height (WGS-84);
  TEME to Earth-fixed by mean sidereal time (IAU 1982); azimuth, elevation,
  range, range rate, the point under the satellite; Doppler-corrected
  receive frequency `f (1 - rr/c)`.
- `pass`: passes (AOS, TCA, LOS, azimuths, highest elevation, cut-by-the-
  window flags) above a minimum elevation: 30 s coarse search, bisection to
  0.1 s, golden-section peak around the best sample, short passes between
  samples found from local peaks; sky-plot tracks and the polar plot
  position.
- `time`: civil dates, Unix milliseconds, GMST.

C interface `crates/shackbox-ffi/src/sat_if.rs`, `include/shackbox_sat.h`
(`sbx_sat_*`): load from card-file text, load errors, count/find/info,
observer, look, rx frequency, passes, track, sky xy. Integers and pointers
only (times Unix ms `int64_t`, angles centidegrees, positions
microdegrees); the `abi_guard` test covers it. Table of 32 satellites,
25,224 bytes static. Host C test `c/test_sat.c` (in `make test`).

Docs: `docs/SATELLITES.md` (the card file, keeping it fresh, what is
computed); sources and test data in `docs/PROVENANCE.md`.

## Tests that ran (all pass)

`cargo test --workspace --release`: 542 passed, 0 failed, 17 ignored
(whole workspace after merging master with ACARS). `cargo clippy
--workspace --all-targets`: no warnings. `cargo build --release -p
shackbox-ffi --target armv7a-none-eabihf`: builds. `make -C
crates/shackbox-ffi/c test` (Open705 develop cloned beside the repo for
`modes.h`): all ten host programs pass, `test_sat` included.

In `crates/sat` (27 tests):

- **Published SGP4 verification** (`tests/verify.rs`): all 33 cases of
  Vallado et al. 2006 (`SGP4-VER.TLE` / `tcppver.out`): 32 propagated (23
  deep space), 666 points, every one within 20 µm and 2 µm/s of the
  published TEME position and velocity (the file prints 10 µm and 1 µm/s),
  plus 1e-10 km per day of propagation (needed only by one case run 1281
  days through the resonance integrator: 0.12 mm, libm rounding over ~2,500
  steps). The seven published error cases give the published errors in
  order (1, 1, 6, 6, 4, 3, 6). The test rounds each epoch the way the
  reference driver does (a Julian date near 2.4 million); with our own,
  more precise epoch case 23333 (eccentricity 0.97) differs by 4 mm. That
  was traced by comparing every constant with python-sgp4's (MIT) public
  attributes as a black box, then re-running with the reference's epoch:
  5 µm.
- **Look angles against Skyfield 1.55** (MIT, black box; `tests/look.rs`):
  ISS, a made-up polar orbiter, a Molniya and a geostationary set; Boston,
  both sides of the date line at Fiji, 85 N, 89.5 S at 2800 m; every 7
  min for a day: 2884 points, 260 above the horizon. Largest differences:
  elevation 0.012°, azimuth 0.016° (times cos el), range rate 0.95 m/s
  above the horizon (1.4 Hz at 435 MHz), sub-point 0.002°, height 0.1 m.
  Skyfield uses apparent sidereal time and its own UT1; we use mean
  sidereal time and UT1 = UTC.
- Geometry with points placed around the observer (overhead, north,
  east, south on the horizon, below the horizon to the west) at six places
  including both sides of the date line and 0.1° from each pole: exact
  azimuth, elevation and range, zero range rate. This found azimuth coming
  out as exactly 360.0 (fixed: now 0).
- Geodetic round trip at the poles, the date line and up to geostationary
  height: 1e-9° and 1 mm.
- Range rate against a five-point numerical derivative of range: within
  27 mm/s; SGP4's own velocity differs from the derivative of its position
  by up to about 21 mm/s (measured), so 5 cm/s is the bound (0.07 Hz).
- Doppler: sign (higher approaching), size `f v / c` (3404.4 Hz at
  145.8 MHz and 7 km/s), and over a day of ISS passes at 437.8 MHz:
  −10,087..+10,145 Hz, inside the 11,829 Hz bound for 8.1 km/s.
- Passes against brute-force stepping every second: ISS from Boston
  (13 passes in 2 days above 0°, 11 above 10°), from Fiji at 179.99 E,
  179.99 W and 180 (10 each), the polar orbiter at 89.9 N (15 in a day) and
  89.5 S above 5° (14), a Molniya from Boston (5 in 2 days): same count,
  AOS and LOS within the brute force's 1 s plus 0.05 s, peak within 0.02°.
  This found two weaknesses, now fixed: the peak search could settle below
  a sampled point on a long low pass, and missed a peak at the window's
  edge. A pass only 1.9 s long (shorter than the 30 s step) is found;
  windows starting or ending mid-pass; a geostationary satellite stays up
  all day from under it and never rises from the far side; the ISS never
  rises at 89.9 N; a decaying satellite stops the search with its error.
- TLE input: the example set field by field; every single digit changed
  to every other digit on both lines (well over 700 edits) is refused;
  wrong line order, cut lines, catalog mismatch, out-of-range values,
  letters in numbers, non-ASCII, bad check character; Alpha-5 limits (I and
  O refused); year 56/57/00; card files with names, comments, CR LF, a
  broken set, a long name, stray lines.
- C interface (Rust tests, 4): whole flow, a set refused at its epoch
  (published case 33334) loads but is marked unusable and reports its
  error, the table full, struct layouts against the header.

Speed on the PC (x86-64, release): 0.36 µs a propagation (ISS), 1.0 µs
(Molniya a day out), 10.5 µs (Molniya 30 days out: the resonance
integrator restarts from the epoch each call); a 7-day ISS pass search
from Boston (45 passes) 20 ms.

## Not done, not tested

- **No radio, no real pass observed.** Nothing here was compared with a
  real satellite's signal or a real station's Doppler; the GPS feed, the
  clock and the screen are the firmware's.
- Not measured on the ARM: time per propagation and per pass search (the
  Cortex-A9 will be several times slower than the PC figures above), stack
  use, and whether 25 KB of static table fits the firmware's RAM budget.
- Uplink (transmit) Doppler and split operation: left out on purpose
  (receive side only; transmit is step 3 of Satellite mode and needs the
  transmit switch, power cap and watchdog).
- Firmware wiring: reading the card file, the pass list and sky plot
  screens, keeping the receiver tuned through a pass. Where the file lives
  on the card is for the firmware's path module.
- Element-set age is reported (`epoch_ms`) but the crate does not warn on
  old sets itself.
- Earth orientation: polar motion and the equation of the equinoxes are
  left out (under 15 m and about 1 s of rotation: about 0.004° here).
- The deep-space resonance integration restarts from the epoch on every
  call (same numbers as the published code's cache, more time far from the
  epoch).
- No mutation testing was run on this crate.
- The site's workbench list and the README were not touched (CLAUDE.md:
  they wait until this runs on a radio).

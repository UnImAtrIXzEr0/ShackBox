# Provenance of test data and fixtures

Every fixture, vector or asset taken from outside this repository is listed
here with its source and licence. Our own code is MIT (see LICENSE).

| Where | What | Source | Licence |
|---|---|---|---|
| `crates/wspr/tests/encode.rs` (`AJ4VD`, `known_message_bytes`) | Packed message bytes and 162 channel symbols for AJ4VD EL89 3 dBm | Example output in the README of swharden/WsprSharp, used as data to check against; no code copied | MIT |
| `crates/wspr/src/lib.rs` (`SYNC`, polynomials) | WSPR sync vector and convolutional code polynomials | Protocol constants from "The WSPR Coding Process" (K1JT), typed from the description; confirmed by the known answer above | Protocol data |
| `crates/aprs/tests` | Generated in the tests; APRS parsing checked against aprslib output | aprslib | see crate tests |
| `crates/logbook/src/band.rs` | ADIF band names and edges (2190M to 23CM) | Band plans as listed in the ADIF 3 band enumeration (adif.org); typed as plain facts, not copied text. Not checked against the spec in this session: check before relying on edge cases | Public facts |
| `crates/logbook/src/adif.rs` | ADIF field syntax (`<NAME:len>value`, `<EOH>`, `<EOR>`), POTA fields (`MY_SIG`, `MY_SIG_INFO`, `SIG`, `SIG_INFO`) | ADIF 3 specification, from knowledge of the format; no code copied | Public format |
| `crates/aprs/src/map.rs` (`COS_Q15`) | cos(0..90 degrees) in Q15 | Generated with Python `round(cos(radians(d)) * 32768)`; checked in tests against the real cosine. `111,195 m/degree` is 6,371 km mean Earth radius times pi/180 | Computed facts |
| `libm` 0.2 (cw, wspr dependency) | no_std maths functions | crates.io `libm`, from the Rust project; licence confirmed with `cargo metadata` | MIT |

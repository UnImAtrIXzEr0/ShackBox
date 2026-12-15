# Provenance of test data and fixtures

Every fixture, vector or asset taken from outside this repository is listed
here with its source and licence. Our own code is MIT (see LICENSE).

| Where | What | Source | Licence |
|---|---|---|---|
| `crates/wspr/tests/encode.rs` (`AJ4VD`, `known_message_bytes`) | Packed message bytes and 162 channel symbols for AJ4VD EL89 3 dBm | Example output in the README of swharden/WsprSharp, used as data to check against; no code copied | MIT |
| `crates/wspr/src/lib.rs` (`SYNC`, polynomials) | WSPR sync vector and convolutional code polynomials | Protocol constants from "The WSPR Coding Process" (K1JT), typed from the description; confirmed by the known answer above | Protocol data |
| `crates/aprs/tests` | Generated in the tests; APRS parsing checked against aprslib output | aprslib | see crate tests |

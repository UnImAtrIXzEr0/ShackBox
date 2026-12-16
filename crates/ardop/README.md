# ardop

ARDOP (Amateur Radio Digital Open Protocol) for Shackbox: `no_std`, no heap.

Status and test results are in the crate documentation (`src/lib.rs`) and in
`docs/FEATURES.md` at the top of the repository. It has been tested against
ardopcf on a PC (audio files and live sessions through pipes, see
`src/lib.rs`), never against a station on the air, and nothing transmits
on a radio.

## Credits and licence

This crate is MIT (see `LICENSE` at the top of the repository).

It is written from the ARDOP specification (Rick Muething, revision
2.0, 2017-11-27, released by its author to the public domain) and from
ardopcf, <https://github.com/pflarue/ardop>, which is MIT licensed:

    Copyright (c) 2014-2024 Rick Muething, John Wiseman, Peter LaRue

Parts are ported from ardopcf's C source (frame tables, CRCs, call sign
packing, waveform templates, the transmit filter, the ARQ rules); the MIT
notice and permission text that covers them is in `LICENSE-ardopcf` in this
directory, as the MIT licence requires. ardopcf's `lib/` directory holds
third-party code under other licences; none of it was read or used. Exactly
what came from where is listed in `docs/PROVENANCE.md`.

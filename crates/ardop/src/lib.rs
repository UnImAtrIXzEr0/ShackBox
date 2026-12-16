//! ARDOP (Amateur Radio Digital Open Protocol) for Shackbox.
//!
//! - [`frames`]: frame type codes and parameters, the frame-type header,
//!   CRC-16 and CRC-8, session IDs, bandwidth negotiation.
//! - [`rs`]: Reed-Solomon over GF(256).
//! - [`station`]: call signs and grid squares packed into six bytes.
//! - [`encode`]: frames as bytes (header, count, data, CRC, RS).
//! - [`tx`]: the modulator, frame bytes to 12 kHz audio.
//! - [`rx`]: the demodulator, 12 kHz audio to frames.
//! - [`arq`]: the ARQ session state machine.
//!
//! Sources: the ARDOP specification (rev 2.0, 2017, public domain) and
//! ardopcf (<https://github.com/pflarue/ardop>, MIT, "Copyright (c)
//! 2014-2024 Rick Muething, John Wiseman, Peter LaRue"); see
//! `docs/PROVENANCE.md`. ardopcf's `lib/` directory (its Reed-Solomon code
//! among others) is under other licences and was not read, so the
//! Reed-Solomon conventions here are assumed, not checked (see [`rs`]).
//!
//! `no_std`, no allocation; tested on a PC with `cargo test`. Nothing here
//! has been tried against another ARDOP station or program.
#![cfg_attr(not(test), no_std)]

pub mod arq;
pub mod encode;
pub mod frames;
pub mod rs;
pub mod rx;
pub mod station;
pub mod tx;

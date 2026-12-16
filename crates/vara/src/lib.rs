//! Receive-only VARA HF monitor for ShackBox. Nothing here transmits.
//!
//! A port to Rust of the signal-derived approach of vara-by-ear
//! (github.com/whatthebaud/vara-by-ear, MIT): VARA draws its interleavers,
//! hop patterns, pilots and whitening from two generator seeds, and those
//! seeds are worked out from the received audio instead of being built in.
//! See docs/VARA_RX.md for the pipeline, what is learned and what is
//! assumed, and how to adapt it when VARA changes.
//!
//! What this crate receives: the 500 Hz tone-shift levels 1 to 3 and the
//! callsign frame after a CQ, from 12 kHz receiver audio. Not done: PSK and
//! OFDM levels, 2300/2750 Hz tone shift, control frames, Morse ID, the
//! text-compression phrase list's learning.
//!
//! - [`format`]: every assumption about VARA's format, isolated.
//! - [`dsp`]: 12 kHz audio to 750 Hz complex baseband.
//! - [`rng`], [`tables`]: the generator and the tables drawn from it.
//! - [`turbo`], [`crc`]: the code and the checksum.
//! - [`fsk`]: finding a frame by its pilots and reading its soft bits.
//! - [`seeds`]: learning the two seeds from received frames.
//! - [`store`]: the learned seeds in a caller's buffer (the SD card).
//! - [`frame`]: what a decoded frame says.
//! - [`rx`]: the streaming receiver tying it together.
//!
//! `no_std`, no allocation, no panics on any input.
#![cfg_attr(not(test), no_std)]

pub mod crc;
pub mod dsp;
pub mod format;
pub mod frame;
pub mod fsk;
pub mod rng;
pub mod rx;
pub mod seeds;
pub mod store;
pub mod tables;
pub mod turbo;

pub use rx::{Burst, Decoded, Event, Guess, Receiver, Stats};

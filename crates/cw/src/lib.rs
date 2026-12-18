//! CW for ShackBox: Morse tables, a text keyer and an adaptive decoder.
//!
//! - [`morse`]: characters and prosigns to dots and dashes, and back.
//! - [`keyer`]: queued text to key-down/key-up at a tick rate you choose,
//!   with WPM, Farnsworth spacing and weight. On the radio the ARM switches
//!   Open705's CW key line from this; `tx.c` already shapes the keying
//!   (5 ms raised cosine), so the keyer only does timing.
//! - [`decoder`]: CW audio (the SSB/CW audio tap) to text, with an adaptive
//!   threshold and speed tracking.
//! - [`sidetone`]: text to keyed sine audio for the speaker only (the
//!   start-up greeting); never a key line or PTT.
//!
//! `no_std`, no allocation; everything is tested on a PC with `cargo test`.
#![cfg_attr(not(test), no_std)]

pub mod decoder;
pub mod keyer;
pub mod morse;
pub mod sidetone;

/// Length of a dit, seconds, at `wpm` words a minute ("PARIS" timing).
pub fn dit_seconds(wpm: f32) -> f32 {
    1.2 / wpm
}

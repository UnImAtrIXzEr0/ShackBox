//! RTTY for Shackbox: ITA2 Baudot, an FSK decoder and a transmit modulator.
//!
//! - [`baudot`]: the five-bit code, letters and figures.
//! - [`decoder`]: audio (the SSB audio tap) to text. Two narrow filters at
//!   the mark and space tones, a squelch from two reference filters away
//!   from the signal, and bit timing taken afresh from each start bit so
//!   that a clock off by a percent or two does not matter.
//! - [`modulator`]: queued text to the frequency samples Open705's FM
//!   transmitter takes (24 kHz, Q15 of 4000 Hz), phase continuous, with
//!   exact whole-sample bit lengths.
//!
//! One start bit, five data bits (least significant first), 1.5 stop bits,
//! at 45.45, 50, 75 or 100 baud; shift 170 Hz by default. Not done:
//! finding the tones by itself (give it the mark frequency and shift),
//! other shifts' automatic detection, fading and multipath.
//!
//! `no_std`, no allocation; everything is tested on a PC with `cargo test`.
#![cfg_attr(not(test), no_std)]

pub mod baudot;
pub mod decoder;
pub mod modulator;

/// A signalling rate.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Baud {
    /// 45.45 baud (22 ms bits): amateur RTTY.
    B45_45,
    B50,
    B75,
    B100,
}

impl Baud {
    /// Bits a second.
    pub fn rate(self) -> f32 {
        match self {
            Baud::B45_45 => 500.0 / 11.0,
            Baud::B50 => 50.0,
            Baud::B75 => 75.0,
            Baud::B100 => 100.0,
        }
    }

    /// Samples in one bit at `sample_rate`, exact when it is a whole number
    /// (it is at 24 kHz for all four).
    pub fn bit_samples(self, sample_rate: u32) -> f32 {
        sample_rate as f32 / self.rate()
    }

    /// Codes used by the C interface: 0..=3.
    pub fn from_code(c: i32) -> Option<Baud> {
        match c {
            0 => Some(Baud::B45_45),
            1 => Some(Baud::B50),
            2 => Some(Baud::B75),
            3 => Some(Baud::B100),
            _ => None,
        }
    }
}

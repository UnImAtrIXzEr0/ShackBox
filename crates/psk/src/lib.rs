//! PSK31, PSK63 and PSK125 (BPSK with Varicode) for ShackBox.
//!
//! - [`varicode`]: G3PLX's Varicode as in ITU-R M.2034.
//! - [`modulator`]: queued text to audio samples. A 0 bit is a phase
//!   reversal, a 1 bit steady carrier; the amplitude follows a cosine
//!   through zero at each reversal (no splatter), the preamble is
//!   reversals (idle), the tail steady carrier then a smooth fade.
//! - [`rx`]: audio to text. A mixer at the chosen audio frequency, a
//!   wide capture filter feeding a squared-signal frequency estimator
//!   (AFC, about +-50 Hz), a filter matched to the shaped symbol,
//!   differential detection, symbol timing from the envelope dips at
//!   reversals, a fine decision-directed AFC and a squelch on how clean
//!   the phase changes are, so noise prints nothing.
//!
//! Symbol rates 31.25, 62.5 and 125 baud. Sample rates 8000, 12000,
//! 16000, 24000 and 48000 Hz (whole samples per symbol at all three
//! rates). Not done: QPSK, two signals at once, a waterfall.
//!
//! `no_std`, no allocation; tested on a PC with `cargo test`.
#![cfg_attr(not(test), no_std)]

pub mod modulator;
pub mod rx;
pub mod varicode;

/// The symbol rate.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Mode {
    /// 31.25 baud.
    Psk31,
    /// 62.5 baud.
    Psk63,
    /// 125 baud.
    Psk125,
}

impl Mode {
    /// Symbols a second.
    pub fn baud(self) -> f32 {
        match self {
            Mode::Psk31 => 31.25,
            Mode::Psk63 => 62.5,
            Mode::Psk125 => 125.0,
        }
    }

    /// Samples in one symbol at `rate` (8000, 12000, 16000, 24000 or
    /// 48000), or `None` for another rate.
    pub fn symbol_samples(self, rate: u32) -> Option<u32> {
        if !matches!(rate, 8000 | 12_000 | 16_000 | 24_000 | 48_000) {
            return None;
        }
        let div = match self {
            Mode::Psk31 => 1,
            Mode::Psk63 => 2,
            Mode::Psk125 => 4,
        };
        // rate / 31.25 = rate * 4 / 125, exact for the rates above.
        Some(rate * 4 / 125 / div)
    }

    /// Codes used by the C interface: 0 PSK31, 1 PSK63, 2 PSK125.
    pub fn from_code(c: i32) -> Option<Mode> {
        match c {
            0 => Some(Mode::Psk31),
            1 => Some(Mode::Psk63),
            2 => Some(Mode::Psk125),
            _ => None,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn symbol_lengths_are_whole_and_right() {
        for &r in &[8000u32, 12_000, 16_000, 24_000, 48_000] {
            for m in [Mode::Psk31, Mode::Psk63, Mode::Psk125] {
                let n = m.symbol_samples(r).unwrap();
                assert!((n as f32 * m.baud() - r as f32).abs() < 1e-3, "{m:?} {r}");
                assert_eq!(n % 16, 0, "the receiver takes 16 points a symbol");
            }
        }
        assert_eq!(Mode::Psk31.symbol_samples(11_025), None);
        assert_eq!(Mode::Psk31.symbol_samples(8000), Some(256));
    }
}

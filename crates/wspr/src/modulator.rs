//! Channel symbols to the frequency samples Open705's transmitter takes.
//!
//! Open705's SHARC FM-modulates a frequency given at 24 kHz as Q15 of
//! 4000 Hz (`LINK_RATE`, `LINK_DEV_FULL`). A WSPR symbol is 8192 samples at
//! 12 kHz, so exactly 16384 at 24 kHz, and the tone step 12000/8192 Hz is
//! exactly 12 units in that scale: no rounding anywhere. The four tones sit
//! symmetrically around the carrier offset, 18 units below to 18 above.

use crate::SYMBOLS;

/// Frequency samples in a symbol (24 kHz).
pub const SAMPLES_PER_SYMBOL: u32 = 16_384;
/// Frequency samples in a transmission.
pub const TOTAL_SAMPLES: u32 = SYMBOLS as u32 * SAMPLES_PER_SYMBOL;
/// Tone spacing in the Q15-of-4000-Hz scale.
pub const TONE_STEP_Q15: i32 = 12;

/// Hands out the frequency samples of one transmission.
#[derive(Clone, Debug)]
pub struct Modulator {
    symbols: [u8; SYMBOLS],
    pos: u32,
    offset_q15: i32,
}

impl Modulator {
    pub const fn new() -> Self {
        Modulator {
            symbols: [0; SYMBOLS],
            pos: TOTAL_SAMPLES, // finished until `start`
            offset_q15: 0,
        }
    }

    /// Shift all tones by `hz` (the audio offset above the dial frequency;
    /// +-3000 at most).
    pub fn set_offset_hz(&mut self, hz: i32) {
        self.offset_q15 = hz.clamp(-3000, 3000) * 8192 / 1000;
    }

    /// Begin a transmission from the first symbol.
    pub fn start(&mut self, symbols: &[u8; SYMBOLS]) {
        self.symbols = *symbols;
        self.pos = 0;
    }

    /// Stop now: no more samples.
    pub fn abort(&mut self) {
        self.pos = TOTAL_SAMPLES;
    }

    /// Still has samples to give.
    pub fn busy(&self) -> bool {
        self.pos < TOTAL_SAMPLES
    }

    /// Symbols finished so far (0..=162).
    pub fn symbols_sent(&self) -> usize {
        (self.pos / SAMPLES_PER_SYMBOL) as usize
    }

    /// The next frequency sample, or `None` when the transmission is done.
    pub fn next_sample(&mut self) -> Option<i16> {
        if self.pos >= TOTAL_SAMPLES {
            return None;
        }
        let sym = self.symbols[(self.pos / SAMPLES_PER_SYMBOL) as usize] as i32;
        self.pos += 1;
        Some((self.offset_q15 + sym * TONE_STEP_Q15 - 3 * TONE_STEP_Q15 / 2) as i16)
    }
}

impl Default for Modulator {
    fn default() -> Self {
        Self::new()
    }
}

/// Seconds from `unix_seconds` until the next WSPR start: one second into
/// an even UTC minute (0 when it is that second now).
pub const fn seconds_to_start(unix_seconds: u32) -> u32 {
    let into = unix_seconds % 120;
    if into <= 1 {
        1 - into
    } else {
        121 - into
    }
}

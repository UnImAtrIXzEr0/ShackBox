//! Channel symbols to the frequency samples Open705's transmitter takes.
//!
//! Open705's SHARC FM-modulates a frequency given at 24 kHz as Q15 of
//! 4000 Hz. An FT8 symbol is 1920 samples at 12 kHz, so exactly 3840 at
//! 24 kHz. The tone step of 6.25 Hz is 51.2 units in that scale, so each tone
//! is rounded to the nearest unit (error under 0.02 Hz).
//!
//! Frequency steps between tones are smoothed with a Gaussian pulse of
//! bandwidth-time product 2 spanning three symbols (GFSK), so the signal
//! does not splatter. The smoothing weights are an integer table filled in
//! `start`; the per-sample work is integer only. Symbols before the first
//! and after the last repeat the end tones.

use crate::SYMBOLS;

/// Frequency samples in a symbol (24 kHz).
pub const SAMPLES_PER_SYMBOL: u32 = 3_840;
/// Frequency samples in a transmission (12.64 s).
pub const TOTAL_SAMPLES: u32 = SYMBOLS as u32 * SAMPLES_PER_SYMBOL;

/// Table steps per symbol: 3840 / 64 = 60 samples per step.
const STEPS: usize = 64;
const STEP_SAMPLES: u32 = SAMPLES_PER_SYMBOL / STEPS as u32;
const TABLE: usize = 3 * STEPS + 1;
const BT: f32 = 2.0;

/// Hands out the frequency samples of one transmission.
#[derive(Clone, Debug)]
pub struct Modulator {
    symbols: [u8; SYMBOLS],
    pos: u32,
    offset_q15: i32,
    /// Gaussian pulse, Q15, over -1.5..1.5 symbols.
    pulse: [i32; TABLE],
    built: bool,
}

/// Frequency of tone `k` above the lowest, Q15 of 4000 Hz: round(51.2 k).
const fn tone_q15(k: i32) -> i32 {
    (k * 256 + 2) / 5
}

impl Modulator {
    pub const fn new() -> Self {
        Modulator {
            symbols: [0; SYMBOLS],
            pos: TOTAL_SAMPLES, // finished until `start`
            offset_q15: 0,
            pulse: [0; TABLE],
            built: false,
        }
    }

    /// Frequency of the lowest tone above the dial frequency, in Hz
    /// (0..=3000 less the 44 Hz the eight tones span).
    pub fn set_offset_hz(&mut self, hz: i32) {
        self.offset_q15 = hz.clamp(0, 3000) * 8192 / 1000;
    }

    fn build(&mut self) {
        if self.built {
            return;
        }
        // g(t) = (erf(c (t + 1/2)) - erf(c (t - 1/2))) / 2, c = pi sqrt(2/ln2) BT
        let c = core::f32::consts::PI * libm::sqrtf(2.0 / core::f32::consts::LN_2) * BT;
        for (i, p) in self.pulse.iter_mut().enumerate() {
            let t = i as f32 / STEPS as f32 - 1.5;
            let g = 0.5 * (libm::erff(c * (t + 0.5)) - libm::erff(c * (t - 0.5)));
            *p = libm::roundf(g * 32768.0) as i32;
        }
        self.built = true;
    }

    /// Begin a transmission from the first symbol.
    pub fn start(&mut self, symbols: &[u8; SYMBOLS]) {
        self.build();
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

    /// Symbols finished so far (0..=79).
    pub fn symbols_sent(&self) -> usize {
        (self.pos / SAMPLES_PER_SYMBOL) as usize
    }

    fn tone_at(&self, i: i32) -> i32 {
        let j = i.clamp(0, SYMBOLS as i32 - 1) as usize;
        tone_q15((self.symbols[j] & 7) as i32)
    }

    /// The next frequency sample, or `None` when the transmission is done.
    pub fn next_sample(&mut self) -> Option<i16> {
        if self.pos >= TOTAL_SAMPLES {
            return None;
        }
        let i = (self.pos / SAMPLES_PER_SYMBOL) as i32;
        let s = self.pos % SAMPLES_PER_SYMBOL;
        self.pos += 1;
        let step = (s / STEP_SAMPLES) as usize;
        let frac = (s % STEP_SAMPLES) as i32;
        let mut acc = 0i32;
        // Pulse centred on symbol i+d, evaluated at the time of this sample.
        for d in -1i32..=1 {
            let idx = step + STEPS * (1 - d) as usize;
            let w = (self.pulse[idx] * (STEP_SAMPLES as i32 - frac) + self.pulse[idx + 1] * frac)
                / STEP_SAMPLES as i32;
            acc += w * self.tone_at(i + d);
        }
        // The three weights sum to 32768 up to table rounding.
        Some((self.offset_q15 + ((acc + 16384) >> 15)) as i16)
    }
}

impl Default for Modulator {
    fn default() -> Self {
        Self::new()
    }
}

/// Seconds from `unix_seconds` until the next FT8 slot start (UTC seconds
/// 0, 15, 30, 45), 0 when it is that second now. Transmission starts 0.5 s
/// into the slot; the caller adds that.
pub const fn seconds_to_slot(unix_seconds: u32) -> u32 {
    let into = unix_seconds % 15;
    if into == 0 {
        0
    } else {
        15 - into
    }
}

//! Bell 202 AFSK at 1200 baud: mark 1200 Hz, space 2200 Hz, NRZI.
//!
//! Over FM the tones ride on the discriminator, so the receiver here takes
//! the discriminator (5 units a Hz) and the transmitter gives back the
//! instantaneous frequency in Hz. At 24 kHz a bit is exactly 20 samples,
//! and both tones fit a 120-entry table (1200 Hz steps 6, 2200 Hz steps 11).
//!
//! Receiver: DC blocker, two quadrature correlators one bit long, a
//! per-tone peak/valley AGC so FM twist (pre-emphasis or not) doesn't bias
//! the decision, and a digital PLL that samples mid-bit.

use crate::{DEV_FULL_HZ, SAMPLE_RATE};

pub const BAUD: u32 = 1200;
pub const SAMPLES_PER_BIT: usize = (SAMPLE_RATE / BAUD) as usize; // 20
pub const MARK_HZ: f32 = 1200.0;
pub const SPACE_HZ: f32 = 2200.0;
const TABLE: usize = 120;
const MARK_STEP: usize = 6; // 1200 / 24000 * 120
const SPACE_STEP: usize = 11; // 2200 / 24000 * 120

/// One correlator's AGC: fast attack, slow release, on peak and valley.
#[derive(Clone, Copy)]
struct Agc {
    peak: f32,
    valley: f32,
}

impl Agc {
    const fn new() -> Self {
        Agc {
            peak: 0.0,
            valley: 0.0,
        }
    }
    fn norm(&mut self, x: f32) -> f32 {
        const FAST: f32 = 0.3;
        const SLOW: f32 = 0.0012;
        if x > self.peak {
            self.peak += (x - self.peak) * FAST;
        } else {
            self.peak += (x - self.peak) * SLOW;
        }
        if x < self.valley {
            self.valley += (x - self.valley) * FAST;
        } else {
            self.valley += (x - self.valley) * SLOW;
        }
        let span = self.peak - self.valley;
        if span <= 1e-6 {
            0.0
        } else {
            (x - 0.5 * (self.peak + self.valley)) / span
        }
    }
}

pub struct Demod {
    cos: [f32; TABLE],
    sin: [f32; TABLE],
    phase: usize,
    hist: [[f32; 4]; SAMPLES_PER_BIT], // mark I, mark Q, space I, space Q
    pos: usize,
    dc_x: f32,
    dc_y: f32,
    agc_m: Agc,
    agc_s: Agc,
    level: bool,
    pll: i32,
    last_level: bool,
}

/// PLL step: the 32-bit phase wraps once a bit.
const PLL_STEP: i32 = ((1u64 << 32) / SAMPLES_PER_BIT as u64) as i32;
/// How far a data transition pulls the PLL toward mid-bit.
const PLL_INERTIA: f32 = 0.74;

impl Demod {
    pub const fn new() -> Self {
        Demod {
            cos: [0.0; TABLE],
            sin: [0.0; TABLE],
            phase: 0,
            hist: [[0.0; 4]; SAMPLES_PER_BIT],
            pos: 0,
            dc_x: 0.0,
            dc_y: 0.0,
            agc_m: Agc::new(),
            agc_s: Agc::new(),
            level: false,
            pll: 0,
            last_level: false,
        }
    }

    pub fn init(&mut self) {
        *self = Demod::new();
        for i in 0..TABLE {
            let a = 2.0 * core::f32::consts::PI * i as f32 / TABLE as f32;
            self.cos[i] = libm::cosf(a);
            self.sin[i] = libm::sinf(a);
        }
    }

    /// One discriminator sample in; a received data bit (after NRZI) out
    /// once a bit.
    pub fn push(&mut self, x: i16) -> Option<u8> {
        // DC blocker: a carrier off frequency shifts the discriminator.
        let xf = x as f32;
        let y = xf - self.dc_x + 0.995 * self.dc_y;
        self.dc_x = xf;
        self.dc_y = y;

        let im = (self.phase * MARK_STEP) % TABLE;
        let is = (self.phase * SPACE_STEP) % TABLE;
        self.phase = (self.phase + 1) % TABLE;
        self.hist[self.pos] = [
            y * self.cos[im],
            y * self.sin[im],
            y * self.cos[is],
            y * self.sin[is],
        ];
        self.pos = (self.pos + 1) % SAMPLES_PER_BIT;

        let mut s = [0.0f32; 4];
        for h in &self.hist {
            s[0] += h[0];
            s[1] += h[1];
            s[2] += h[2];
            s[3] += h[3];
        }
        let m = libm::sqrtf(s[0] * s[0] + s[1] * s[1]);
        let sp = libm::sqrtf(s[2] * s[2] + s[3] * s[3]);
        let d = self.agc_m.norm(m) - self.agc_s.norm(sp);
        let level = d > 0.0; // true = mark

        let before = self.pll;
        self.pll = self.pll.wrapping_add(PLL_STEP);
        let mut out = None;
        if before > 0 && self.pll < 0 {
            // NRZI: no change = 1, change = 0.
            let bit = (level == self.last_level) as u8;
            self.last_level = level;
            out = Some(bit);
        }
        if level != self.level {
            self.pll = (self.pll as f32 * PLL_INERTIA) as i32;
        }
        self.level = level;
        out
    }
}

impl Default for Demod {
    fn default() -> Self {
        Self::new()
    }
}

/// Where the transmitter is in a frame.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum Stage {
    Idle,
    Preamble,
    Data,
    Tail,
    Done,
}

/// Longest frame the modulator holds, FCS included.
pub const TX_MAX: usize = 340;

pub struct Modulator {
    sin: [f32; 256],
    frame: [u8; TX_MAX],
    len: usize,
    stage: Stage,
    flags_left: u16,
    byte: usize,
    bit: u8,
    ones: u8,
    stuff_pending: bool,
    mark: bool,
    phase: f32,
    sample_in_bit: usize,
    /// Peak deviation of the tones, Hz.
    pub deviation_hz: f32,
    /// Flags before the frame (TXDELAY): 30 flags = 200 ms.
    pub preamble_flags: u16,
    /// Flags after the frame.
    pub tail_flags: u16,
}

impl Modulator {
    pub const fn new() -> Self {
        Modulator {
            sin: [0.0; 256],
            frame: [0; TX_MAX],
            len: 0,
            stage: Stage::Idle,
            flags_left: 0,
            byte: 0,
            bit: 0,
            ones: 0,
            stuff_pending: false,
            mark: true,
            phase: 0.0,
            sample_in_bit: 0,
            deviation_hz: 3000.0,
            preamble_flags: 30,
            tail_flags: 3,
        }
    }

    pub fn init(&mut self) {
        for i in 0..256 {
            self.sin[i] = libm::sinf(2.0 * core::f32::consts::PI * i as f32 / 256.0);
        }
        self.stage = Stage::Idle;
    }

    /// Queue a frame (without FCS; it is added here). False if too long or
    /// a frame is still going out.
    pub fn send(&mut self, frame: &[u8]) -> bool {
        if self.busy() || frame.len() + 2 > TX_MAX {
            return false;
        }
        self.frame[..frame.len()].copy_from_slice(frame);
        let fcs = crate::crc::crc16_x25(frame).to_le_bytes();
        self.frame[frame.len()] = fcs[0];
        self.frame[frame.len() + 1] = fcs[1];
        self.len = frame.len() + 2;
        self.stage = Stage::Preamble;
        self.flags_left = self.preamble_flags.max(1);
        self.byte = 0;
        self.bit = 0;
        self.ones = 0;
        self.stuff_pending = false;
        self.sample_in_bit = 0;
        true
    }

    /// A frame is queued or going out.
    pub fn busy(&self) -> bool {
        !matches!(self.stage, Stage::Idle | Stage::Done)
    }

    /// Everything queued has been sent.
    pub fn done(&self) -> bool {
        self.stage == Stage::Done
    }

    pub fn clear_done(&mut self) {
        if self.stage == Stage::Done {
            self.stage = Stage::Idle;
        }
    }

    /// The next raw (pre-NRZI) bit, or None when the frame is finished.
    fn next_bit(&mut self) -> Option<u8> {
        loop {
            match self.stage {
                Stage::Idle | Stage::Done => return None,
                Stage::Preamble | Stage::Tail => {
                    let b = (0x7Eu8 >> self.bit) & 1;
                    self.bit += 1;
                    if self.bit == 8 {
                        self.bit = 0;
                        self.flags_left -= 1;
                        if self.flags_left == 0 {
                            if self.stage == Stage::Preamble {
                                self.stage = Stage::Data;
                            } else {
                                self.stage = Stage::Done;
                            }
                        }
                    }
                    return Some(b);
                }
                Stage::Data => {
                    if self.stuff_pending {
                        self.stuff_pending = false;
                        self.ones = 0;
                        return Some(0);
                    }
                    if self.byte >= self.len {
                        self.stage = Stage::Tail;
                        self.flags_left = self.tail_flags.max(1);
                        self.bit = 0;
                        continue;
                    }
                    let b = (self.frame[self.byte] >> self.bit) & 1;
                    self.bit += 1;
                    if self.bit == 8 {
                        self.bit = 0;
                        self.byte += 1;
                    }
                    if b == 1 {
                        self.ones += 1;
                        if self.ones == 5 {
                            self.stuff_pending = true;
                        }
                    } else {
                        self.ones = 0;
                    }
                    return Some(b);
                }
            }
        }
    }

    /// The next transmitter frequency sample, Hz; 0 (carrier) when idle.
    pub fn next_hz(&mut self) -> f32 {
        if self.sample_in_bit == 0 {
            match self.next_bit() {
                Some(0) => self.mark = !self.mark, // NRZI: 0 changes tone
                Some(_) => {}
                None => return 0.0,
            }
        }
        self.sample_in_bit = (self.sample_in_bit + 1) % SAMPLES_PER_BIT;
        let f = if self.mark { MARK_HZ } else { SPACE_HZ };
        self.phase += f / SAMPLE_RATE as f32;
        if self.phase >= 1.0 {
            self.phase -= 1.0;
        }
        let idx = (self.phase * 256.0) as usize & 255;
        self.deviation_hz * self.sin[idx]
    }

    /// The next sample in Open705's transmit format: Q15 of `DEV_FULL_HZ`.
    pub fn next_sample(&mut self) -> i16 {
        let v = self.next_hz() / DEV_FULL_HZ * 32767.0;
        v.clamp(-32767.0, 32767.0) as i16
    }
}

impl Default for Modulator {
    fn default() -> Self {
        Self::new()
    }
}

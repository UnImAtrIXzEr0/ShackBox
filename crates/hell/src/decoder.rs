//! Feld Hell receiver: audio in, columns of pixels out.
//!
//! The tone is mixed to zero, low-passed, and its envelope followed. A peak
//! and a valley follower scale it to a 0..255 grey level. Two percentile
//! trackers (a low one for the noise floor, a high one for the tone) decide
//! whether a signal is there, and nothing is output until the tone stands
//! well above the floor. The grey level goes to the
//! [`Slicer`], which finds the pixel clock and makes columns; where a column
//! starts is not in the signal, so `slip_one` moves it a pixel until the
//! picture reads.

use crate::slicer::Slicer;
use crate::ROWS;

/// Envelope level below which nothing counts as a tone.
const FLOOR: f32 = 20.0;
const OPEN_RATIO: f32 = 5.0;
const CLOSE_RATIO: f32 = 3.5;
// Steps of the percentile trackers: a step up of q*u when the level is
// above, a step down of (1-q)*u when below.
const Q_HI: f32 = 0.8;
const Q_LO: f32 = 0.2;
const Q_HI_UP: f32 = Q_HI;
const Q_HI_DOWN: f32 = 1.0 - Q_HI;
const Q_LO_UP: f32 = Q_LO;
const Q_LO_DOWN: f32 = 1.0 - Q_LO;

pub struct Decoder {
    w_c: f32,
    w_s: f32,
    c: f32,
    s: f32,
    n: u32,
    i1: f32,
    q1: f32,
    i2: f32,
    q2: f32,
    lp: f32,
    hi: f32,
    lo: f32,
    pk: f32,
    vl: f32,
    hold: f32,
    up_a: f32,
    rate: f32,
    boost: f32,
    boost_decay: f32,
    settled: u32,
    warm: u32,
    slicer: Slicer,
    open: bool,
}

impl Decoder {
    /// `sample_rate` of 8000, 12000, 24000 or 48000 Hz; the tone at `tone_hz`.
    pub fn new(sample_rate: u32, tone_hz: f32) -> Self {
        Self::with_pixel_rate(sample_rate, tone_hz, crate::PIXEL_RATE)
    }

    /// As [`Decoder::new`] for a sender at another pixel rate (245 a second
    /// is seen on the air); the receive filter follows it.
    pub fn with_pixel_rate(sample_rate: u32, tone_hz: f32, pixel_rate: f32) -> Self {
        let fs = sample_rate as f32;
        let w = 2.0 * core::f32::consts::PI * tone_hz / fs;
        Decoder {
            w_c: libm::cosf(w),
            w_s: libm::sinf(w),
            c: 1.0,
            s: 0.0,
            n: 0,
            i1: 0.0,
            q1: 0.0,
            i2: 0.0,
            q2: 0.0,
            lp: 1.0 - libm::expf(-2.0 * core::f32::consts::PI * (0.653 * pixel_rate) / fs),
            hi: 0.0,
            lo: 0.0,
            pk: 0.0,
            vl: 0.0,
            hold: 1.0 / (fs * 3.0),
            up_a: 1.0 - libm::expf(-1.0 / (fs * 0.004)),
            rate: 1.0 / (fs * 3.0),
            boost: 0.05,
            boost_decay: libm::expf(-1.0 / (fs * 0.3)),
            settled: 0,
            warm: (fs * 0.3) as u32,
            slicer: Slicer::with_pixel_rate(sample_rate, pixel_rate),
            open: false,
        }
    }

    /// Move the start of a column one pixel later.
    pub fn slip_one(&mut self) {
        self.slicer.slip_one();
    }

    /// True while a tone stands above the noise.
    pub fn signal_present(&self) -> bool {
        self.open
    }

    /// Feed audio; each finished column goes to `out`, top pixel first, 0
    /// (off) to 255 (on).
    pub fn push(&mut self, x: &[i16], out: &mut dyn FnMut(&[u8; ROWS])) {
        for &v in x {
            // Mix to baseband with a rotating phasor.
            let (c, s) = (self.c, self.s);
            self.c = c * self.w_c - s * self.w_s;
            self.s = s * self.w_c + c * self.w_s;
            self.n += 1;
            if self.n >= 256 {
                self.n = 0;
                let r = 1.0 / libm::sqrtf(self.c * self.c + self.s * self.s);
                self.c *= r;
                self.s *= r;
            }
            let (i, q) = (v as f32 * c, -(v as f32) * s);
            self.i1 += (i - self.i1) * self.lp;
            self.q1 += (q - self.q1) * self.lp;
            self.i2 += (self.i1 - self.i2) * self.lp;
            self.q2 += (self.q1 - self.q2) * self.lp;
            let e = 2.0 * libm::sqrtf(self.i2 * self.i2 + self.q2 * self.q2);

            // Percentile trackers: the high one settles where 20% of the
            // levels are above it (q = 0.8), the low one where 20% are below. A text
            // is on about 40% of the time, so they sit on the tone and the
            // floor; noise alone leaves them a fixed small ratio apart.
            self.settled = self.settled.saturating_add(1);
            if self.settled == 1 {
                self.hi = e.max(1.0);
                self.lo = self.hi;
            }
            self.boost *= self.boost_decay;
            let u = self.rate + self.boost;
            if e > self.hi {
                self.hi *= 1.0 + Q_HI_UP * u;
            } else {
                self.hi *= 1.0 - Q_HI_DOWN * u;
            }
            if e > self.lo {
                self.lo *= 1.0 + Q_LO_UP * u;
            } else {
                self.lo *= 1.0 - Q_LO_DOWN * u;
            }
            // A tone appearing out of nothing: do not wait for the climb.
            if e > 1.5 * self.hi {
                self.hi += (e - self.hi) * self.up_a;
            }
            self.lo = self.lo.max(1.0);
            self.hi = self.hi.max(self.lo);
            let floor = self.lo.max(FLOOR);
            let ratio = self.hi / floor;
            if self.open && ratio < CLOSE_RATIO {
                self.open = false;
            } else if !self.open && ratio > OPEN_RATIO && self.settled > self.warm {
                self.open = true;
            }
            // Pixel scale: the peak and the valley of the envelope, followed
            // quickly one way and slowly the other.
            if self.settled == 1 {
                self.pk = e;
                self.vl = e;
            }
            if e > self.pk {
                self.pk += (e - self.pk) * self.up_a;
            } else {
                self.pk -= (self.pk - e) * self.hold;
            }
            if e < self.vl {
                self.vl += (e - self.vl) * self.up_a;
            } else {
                self.vl += (e - self.vl) * self.hold;
            }
            let level = if self.open {
                ((e - self.vl) / (self.pk - self.vl).max(1.0)).clamp(0.0, 1.0)
            } else {
                0.0
            };

            // Clock and columns.
            self.slicer.push(level, self.open, out);
        }
    }
}

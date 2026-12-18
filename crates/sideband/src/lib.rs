//! DSB (double sideband, suppressed carrier) and ISB (independent
//! sideband: different audio on the upper and the lower sideband) on
//! complex baseband, for receive and transmit. No allocation.
//!
//! Complex baseband here means I/Q samples with the (suppressed) carrier at
//! 0 Hz: the upper sideband is the positive frequencies, the lower sideband
//! the negative ones. 12, 24 or 48 kHz.
//!
//! How it works: one complex band-pass filter `h(n) = lp(n) e^(j w0 n)`
//! passes only the audio band (by default 300..2700 Hz) on the positive
//! side; its conjugate passes the same band on the negative side. `lp` is a
//! windowed-sinc low-pass (Blackman window). The real part of `h` is
//! symmetric and the imaginary part antisymmetric, so each output costs
//! about N/2 multiply-adds per filter. The opposite sideband of a tone at
//! `f` lies at `-f`, at least twice the low band edge away from the
//! passband, where the filter's stop band is: that is the sideband
//! rejection (measured in the tests, about 70 dB or better).
//!
//! - Receive DSB ([`Rx::new`] with [`Mode::Dsb`]): the in-phase part through
//!   the real band-pass, with a Costas loop (on by default) that finds the
//!   suppressed carrier's phase and a small frequency error (up to
//!   +-50 Hz; a frequency-locked loop on the squared signal pulls it in); without it a phase error `p` scales the audio by `cos p`.
//! - Receive ISB ([`Mode::Isb`]): two outputs, upper and lower sideband
//!   (for the stereo headphone jack, lower left and upper right is the
//!   caller's choice). [`Mode::Usb`] and [`Mode::Lsb`] give one of them.
//! - Transmit ([`Tx`]): one audio channel to DSB (I only) or to one
//!   sideband, two channels to ISB. DSB and ISB occupy twice the bandwidth
//!   of SSB. Each ISB channel is sent at half level so the sum stays in
//!   range. The carrier is suppressed by the band-pass (no DC passes).
//!
//! TRANSMIT IS LIBRARY ONLY. These functions only compute samples. Nothing
//! here keys a radio, and the ShackBox firmware has no SSB/IQ audio
//! transmit path yet. When it does, every use of [`Tx`] must sit behind the
//! firmware's transmit switch (OFF by default), the maximum transmit power
//! cap, the SWR trip and the transmit watchdog, and be checked on the bench
//! (dummy load, low power, spectrum) before anything goes on the air.
#![cfg_attr(not(test), no_std)]

use core::f32::consts::PI;

/// Longest filter (48 kHz).
pub const MAX_TAPS: usize = 1023;

/// The sample rates taken.
pub const RATES: [u32; 3] = [12_000, 24_000, 48_000];

/// Filter length for a rate: the same 21 ms at every rate, so the same
/// transition width in hertz. `None` for a rate not taken.
pub fn taps_for(rate: u32) -> Option<usize> {
    match rate {
        12_000 => Some(255),
        24_000 => Some(511),
        48_000 => Some(1023),
        _ => None,
    }
}

/// What to demodulate or make.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
/// `repr(u8)` with `Dsb` first, so an all-zero `Rx` or `Tx` (see
/// [`Rx::zero`]) is valid memory: the C interface builds them in place in a
/// zero-filled buffer.
#[repr(u8)]
pub enum Mode {
    /// Double sideband, suppressed carrier: one audio channel.
    Dsb,
    /// Independent sidebands: upper and lower, two audio channels.
    Isb,
    /// Upper sideband only.
    Usb,
    /// Lower sideband only.
    Lsb,
}

/// Why a setting was refused.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Error {
    /// Not 12, 24 or 48 kHz.
    Rate,
    /// Band edges out of range (see [`Band::check`]).
    Band,
}

/// The audio band, in hertz, of each sideband.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Band {
    pub lo: u32,
    pub hi: u32,
}

impl Band {
    /// 300..2700 Hz.
    pub const DEFAULT: Band = Band { lo: 300, hi: 2700 };

    /// The rules: `lo` from 100 Hz, `hi` up to 6 kHz and at most a quarter
    /// of the rate below Nyquist, and at least 500 Hz between them.
    pub fn check(self, rate: u32) -> Result<(), Error> {
        let max_hi = (rate / 2).saturating_sub(rate / 8).min(6000);
        if self.lo < 100 || self.hi > max_hi || self.hi < self.lo.saturating_add(500) {
            return Err(Error::Band);
        }
        Ok(())
    }
}

/// The complex band-pass: `hr` (symmetric) and `hi` (antisymmetric), in
/// natural order, `n` taps used.
#[derive(Clone)]
struct BandPass {
    hr: [f32; MAX_TAPS],
    hi: [f32; MAX_TAPS],
    n: usize,
}

impl BandPass {
    const fn zero() -> Self {
        Self {
            hr: [0.0; MAX_TAPS],
            hi: [0.0; MAX_TAPS],
            n: 0,
        }
    }

    fn design(&mut self, rate: u32, n: usize, band: Band) {
        let n = n.min(MAX_TAPS);
        self.n = n;
        let fs = rate as f32;
        // Widen by half the Blackman window's transition so the band edges
        // are in the flat part rather than at -6 dB.
        let tw = 2.0 * fs / n as f32;
        let fc = (band.hi - band.lo) as f32 / 2.0 + tw / 2.0;
        let f0 = (band.hi + band.lo) as f32 / 2.0;
        let c = (n / 2) as f32;
        let mut sum = 0.0f32;
        let m = (n - 1) as f32;
        for (k, (r, i)) in self.hr.iter_mut().zip(self.hi.iter_mut()).enumerate() {
            if k >= n {
                *r = 0.0;
                *i = 0.0;
                continue;
            }
            let t = k as f32 - c;
            let x = 2.0 * fc / fs;
            let sinc = if t == 0.0 {
                x
            } else {
                libm::sinf(PI * x * t) / (PI * t)
            };
            let ph = 2.0 * PI * k as f32 / m;
            let w = 0.42 - 0.5 * libm::cosf(ph) + 0.08 * libm::cosf(2.0 * ph);
            let lp = sinc * w;
            sum += lp;
            let a = 2.0 * PI * f0 / fs * t;
            *r = lp * libm::cosf(a);
            *i = lp * libm::sinf(a);
        }
        if sum != 0.0 {
            for v in self.hr.iter_mut().chain(self.hi.iter_mut()) {
                *v /= sum;
            }
        }
    }

    fn hr(&self) -> &[f32] {
        self.hr.get(..self.n).unwrap_or(&[])
    }
    fn hi(&self) -> &[f32] {
        self.hi.get(..self.n).unwrap_or(&[])
    }
}

/// Convolution output (newest sample last in `w`) with a symmetric `h`.
fn conv_sym(h: &[f32], w: &[f32]) -> f32 {
    let c = h.len() / 2;
    let (Some(h0), Some(lo), Some(hi)) = (h.get(..c), w.get(..c), w.get(c + 1..)) else {
        return 0.0;
    };
    let mid = h.get(c).copied().unwrap_or(0.0) * w.get(c).copied().unwrap_or(0.0);
    h0.iter()
        .zip(lo.iter().zip(hi.iter().rev()))
        .fold(mid, |s, (h, (a, b))| s + h * (a + b))
}

/// Convolution output with an antisymmetric `h` (`h[n-1-k] = -h[k]`).
fn conv_anti(h: &[f32], w: &[f32]) -> f32 {
    let c = h.len() / 2;
    let (Some(h0), Some(lo), Some(hi)) = (h.get(..c), w.get(..c), w.get(c + 1..)) else {
        return 0.0;
    };
    // y = sum_j h[n-1-j] w[j] = -sum_j h[j] w[j].
    -h0.iter()
        .zip(lo.iter().zip(hi.iter().rev()))
        .fold(0.0, |s, (h, (a, b))| s + h * (a - b))
}

/// A history of the last `n` samples, kept twice so the window is one
/// slice (oldest first).
#[derive(Clone)]
struct Ring {
    buf: [f32; 2 * MAX_TAPS],
    pos: usize,
    n: usize,
}

impl Ring {
    const fn zero() -> Self {
        Self {
            buf: [0.0; 2 * MAX_TAPS],
            pos: 0,
            n: 0,
        }
    }
    fn reset(&mut self, n: usize) {
        self.n = n.min(MAX_TAPS);
        self.pos = 0;
        self.buf = [0.0; 2 * MAX_TAPS];
    }
    fn push(&mut self, x: f32) -> &[f32] {
        if self.n == 0 {
            return &[];
        }
        if let Some(v) = self.buf.get_mut(self.pos) {
            *v = x;
        }
        if let Some(v) = self.buf.get_mut(self.pos + self.n) {
            *v = x;
        }
        self.pos = (self.pos + 1) % self.n;
        self.buf.get(self.pos..self.pos + self.n).unwrap_or(&[])
    }
}

fn q15(x: i16) -> f32 {
    f32::from(x) / 32768.0
}

/// Float to Q15 with clipping (NaN gives 0).
pub fn to_q15(x: f32) -> i16 {
    let v = x * 32768.0;
    if v.is_nan() {
        0
    } else if v >= 32767.0 {
        32767
    } else if v <= -32768.0 {
        -32768
    } else {
        libm::roundf(v) as i16
    }
}

/// The Costas loop's natural frequency and its frequency limit.
const LOOP_HZ: f32 = 6.0;
const MAX_OFFSET_HZ: f32 = 50.0;
/// Time constant of the frequency-locked loop that pulls the Costas loop
/// in from a larger error, in seconds.
const FLL_S: f32 = 0.3;
/// The frequency aid stops once the lock measure is above this (noise
/// lowers the measure, so it is set low).
const FLL_BELOW: f32 = 0.25;

/// Receive demodulator. Build with [`Rx::new`] or, for a static, with
/// [`Rx::zero`] and [`Rx::configure`] (no large value on the stack).
pub struct Rx {
    bp: BandPass,
    ri: Ring,
    rq: Ring,
    rate: u32,
    mode: Mode,
    band: Band,
    costas: bool,
    theta: f32,
    omega: f32,
    kp: f32,
    ki: f32,
    pow: f32,
    diff: f32,
    zr: f32,
    zi: f32,
    cross: f32,
    mag: f32,
    kf: f32,
    alpha: f32,
}

impl Rx {
    /// All zero; [`Rx::configure`] before use (until then it outputs 0).
    pub const fn zero() -> Self {
        Self {
            bp: BandPass::zero(),
            ri: Ring::zero(),
            rq: Ring::zero(),
            rate: 0,
            mode: Mode::Dsb,
            band: Band::DEFAULT,
            costas: true,
            theta: 0.0,
            omega: 0.0,
            kp: 0.0,
            ki: 0.0,
            pow: 0.0,
            diff: 0.0,
            zr: 0.0,
            zi: 0.0,
            cross: 0.0,
            mag: 0.0,
            kf: 0.0,
            alpha: 0.0,
        }
    }

    pub fn new(rate: u32, mode: Mode) -> Result<Self, Error> {
        let mut r = Self::zero();
        r.configure(rate, mode)?;
        Ok(r)
    }

    /// Set the rate and mode, the default band and the carrier loop on, and
    /// clear all state.
    pub fn configure(&mut self, rate: u32, mode: Mode) -> Result<(), Error> {
        let n = taps_for(rate).ok_or(Error::Rate)?;
        self.rate = rate;
        self.mode = mode;
        self.band = Band::DEFAULT;
        self.bp.design(rate, n, self.band);
        self.ri.reset(n);
        self.rq.reset(n);
        let fs = rate as f32;
        let wn = 2.0 * PI * LOOP_HZ / fs;
        self.kp = 2.0 * 0.707 * wn;
        self.ki = wn * wn;
        self.alpha = 1.0 / (0.05 * fs);
        self.kf = 1.0 / (FLL_S * fs);
        self.costas = true;
        self.reset_loop();
        Ok(())
    }

    /// Change the audio band; keeps the history and the loop.
    pub fn set_band(&mut self, band: Band) -> Result<(), Error> {
        let n = taps_for(self.rate).ok_or(Error::Rate)?;
        band.check(self.rate)?;
        self.band = band;
        self.bp.design(self.rate, n, band);
        Ok(())
    }

    pub fn band(&self) -> Band {
        self.band
    }

    pub fn mode(&self) -> Mode {
        self.mode
    }

    /// DSB only: track the carrier (on at start). Off holds phase 0, as
    /// for a receiver locked to the transmitter.
    pub fn set_costas(&mut self, on: bool) {
        self.costas = on;
        self.reset_loop();
    }

    fn reset_loop(&mut self) {
        self.theta = 0.0;
        self.omega = 0.0;
        self.pow = 0.0;
        self.diff = 0.0;
        self.zr = 0.0;
        self.zi = 0.0;
        self.cross = 0.0;
        self.mag = 0.0;
    }

    /// The carrier frequency error the loop has found, in hertz.
    pub fn offset_hz(&self) -> f32 {
        self.omega * self.rate as f32 / (2.0 * PI)
    }

    /// DSB lock measure, -1..1: the smoothed power of the in-phase output
    /// minus that of the quadrature one, over their sum. Locked with no
    /// noise it is 1; noise in the band lowers it (about 0.3 at 11 dB SNR
    /// in the tests), so it is a quality figure, not a yes/no.
    pub fn lock(&self) -> f32 {
        if self.pow > 1e-9 {
            (self.diff / self.pow).clamp(-1.0, 1.0)
        } else {
            0.0
        }
    }

    /// Samples of delay from input to output (the filter's half length).
    pub fn delay(&self) -> usize {
        taps_for(self.rate).unwrap_or(0) / 2
    }

    /// One complex sample in; out `(a, b)`: DSB `(audio, 0)`, ISB
    /// `(upper, lower)`, USB `(upper, 0)`, LSB `(lower, 0)`.
    pub fn process(&mut self, i: f32, q: f32) -> (f32, f32) {
        match self.mode {
            Mode::Dsb => (self.dsb(i, q), 0.0),
            m => {
                let wi = self.ri.push(i);
                let a = conv_sym(self.bp.hr(), wi);
                let wq = self.rq.push(q);
                let b = conv_anti(self.bp.hi(), wq);
                let (up, lo) = (a - b, a + b);
                match m {
                    Mode::Isb => (up, lo),
                    Mode::Lsb => (lo, 0.0),
                    _ => (up, 0.0),
                }
            }
        }
    }

    fn dsb(&mut self, i: f32, q: f32) -> f32 {
        let (s, c) = libm::sincosf(self.theta);
        let ii = i * c + q * s;
        let qq = q * c - i * s;
        let a = 2.0 * conv_sym(self.bp.hr(), self.ri.push(ii));
        if !self.costas {
            return a;
        }
        let b = 2.0 * conv_sym(self.bp.hr(), self.rq.push(qq));
        let p = a * a + b * b;
        self.pow += self.alpha * (p - self.pow);
        let floor = self.pow.max(1e-9);
        let e = (a * b / floor).clamp(-1.0, 1.0);
        self.diff += self.alpha * (a * a - b * b - self.diff);
        // Frequency aid: (a + jb)^2 has lost the audio's sign and turns at
        // twice the remaining frequency error, so the angle between two
        // samples of it, divided by two, is that error (radians a sample).
        let (zr, zi) = (a * a - b * b, 2.0 * a * b);
        // Both are smoothed so quiet moments and the filters' start do
        // not give wild angles; it only helps until the phase loop holds.
        self.cross += self.alpha * (zi * self.zr - zr * self.zi - self.cross);
        self.mag +=
            self.alpha * (p * libm::sqrtf(self.zr * self.zr + self.zi * self.zi) - self.mag);
        self.zr = zr;
        self.zi = zi;
        let lim = 2.0 * PI * MAX_OFFSET_HZ / self.rate as f32;
        let fll = if self.mag > 1e-12 && self.lock() < FLL_BELOW {
            self.kf * (0.5 * self.cross / self.mag).clamp(-lim, lim)
        } else {
            0.0
        };
        self.omega = (self.omega + self.ki * e + fll).clamp(-lim, lim);
        self.theta += self.omega + self.kp * e;
        if self.theta > PI {
            self.theta -= 2.0 * PI;
        } else if self.theta < -PI {
            self.theta += 2.0 * PI;
        }
        a
    }

    /// Q15 interleaved I/Q in, `out` gets one Q15 sample per input sample
    /// (DSB, USB, LSB) or two interleaved (ISB: upper then lower). Returns
    /// the number of complex samples used (limited by `out`).
    pub fn process_q15(&mut self, iq: &[i16], out: &mut [i16]) -> usize {
        let per = if self.mode == Mode::Isb { 2 } else { 1 };
        let mut used = 0;
        for (pair, o) in iq.chunks_exact(2).zip(out.chunks_exact_mut(per)) {
            let (Some(&i), Some(&q)) = (pair.first(), pair.get(1)) else {
                break;
            };
            let (a, b) = self.process(q15(i), q15(q));
            if let Some(v) = o.first_mut() {
                *v = to_q15(a);
            }
            if let Some(v) = o.get_mut(1) {
                *v = to_q15(b);
            }
            used += 1;
        }
        used
    }
}

/// Transmit modulator (library only: see the crate notes on keying).
pub struct Tx {
    bp: BandPass,
    ra: Ring,
    rb: Ring,
    rate: u32,
    mode: Mode,
    band: Band,
}

impl Tx {
    pub const fn zero() -> Self {
        Self {
            bp: BandPass::zero(),
            ra: Ring::zero(),
            rb: Ring::zero(),
            rate: 0,
            mode: Mode::Dsb,
            band: Band::DEFAULT,
        }
    }

    pub fn new(rate: u32, mode: Mode) -> Result<Self, Error> {
        let mut t = Self::zero();
        t.configure(rate, mode)?;
        Ok(t)
    }

    pub fn configure(&mut self, rate: u32, mode: Mode) -> Result<(), Error> {
        let n = taps_for(rate).ok_or(Error::Rate)?;
        self.rate = rate;
        self.mode = mode;
        self.band = Band::DEFAULT;
        self.bp.design(rate, n, self.band);
        self.ra.reset(n);
        self.rb.reset(n);
        Ok(())
    }

    pub fn set_band(&mut self, band: Band) -> Result<(), Error> {
        let n = taps_for(self.rate).ok_or(Error::Rate)?;
        band.check(self.rate)?;
        self.band = band;
        self.bp.design(self.rate, n, band);
        Ok(())
    }

    pub fn band(&self) -> Band {
        self.band
    }

    pub fn mode(&self) -> Mode {
        self.mode
    }

    /// Audio in (`upper` for DSB/USB, `lower` for LSB, both for ISB; the
    /// unused one is ignored), one complex sample out `(i, q)`.
    pub fn process(&mut self, upper: f32, lower: f32) -> (f32, f32) {
        match self.mode {
            Mode::Dsb => {
                let w = self.ra.push(upper);
                (2.0 * conv_sym(self.bp.hr(), w), 0.0)
            }
            Mode::Usb => {
                let w = self.ra.push(upper);
                (
                    2.0 * conv_sym(self.bp.hr(), w),
                    2.0 * conv_anti(self.bp.hi(), w),
                )
            }
            Mode::Lsb => {
                let w = self.rb.push(lower);
                (
                    2.0 * conv_sym(self.bp.hr(), w),
                    -2.0 * conv_anti(self.bp.hi(), w),
                )
            }
            Mode::Isb => {
                let wa = self.ra.push(upper);
                let (ua, ub) = (conv_sym(self.bp.hr(), wa), conv_anti(self.bp.hi(), wa));
                let wb = self.rb.push(lower);
                let (la, lb) = (conv_sym(self.bp.hr(), wb), conv_anti(self.bp.hi(), wb));
                // Half level each: 2 x 0.5.
                (ua + la, ub - lb)
            }
        }
    }

    /// Q15 audio in (`lower` ignored except for ISB and LSB; for LSB the
    /// audio is taken from `lower`), Q15 interleaved I/Q out. Returns the
    /// samples made (limited by the shortest buffer).
    pub fn process_q15(&mut self, upper: &[i16], lower: &[i16], iq: &mut [i16]) -> usize {
        let two = matches!(self.mode, Mode::Isb | Mode::Lsb);
        let mut made = 0;
        for (k, o) in iq.chunks_exact_mut(2).enumerate() {
            let u = match upper.get(k) {
                Some(&u) => u,
                None if self.mode == Mode::Lsb => 0,
                None => break,
            };
            let l = match lower.get(k) {
                Some(&l) => l,
                None if two => break,
                None => 0,
            };
            let (i, q) = self.process(q15(u), q15(l));
            if let Some(v) = o.first_mut() {
                *v = to_q15(i);
            }
            if let Some(v) = o.get_mut(1) {
                *v = to_q15(q);
            }
            made += 1;
        }
        made
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn symmetric_convolutions_match_direct() {
        let mut bp = BandPass::zero();
        bp.design(12_000, 255, Band::DEFAULT);
        let w: Vec<f32> = (0..255)
            .map(|k| ((k * 37 % 101) as f32 - 50.0) / 50.0)
            .collect();
        let n = 255;
        let direct_r: f32 = (0..n).map(|j| bp.hr[n - 1 - j] * w[j]).sum();
        let direct_i: f32 = (0..n).map(|j| bp.hi[n - 1 - j] * w[j]).sum();
        assert!((conv_sym(bp.hr(), &w) - direct_r).abs() < 1e-5);
        assert!((conv_anti(bp.hi(), &w) - direct_i).abs() < 1e-5);
        for k in 0..n {
            assert!((bp.hr[k] - bp.hr[n - 1 - k]).abs() < 1e-6);
            assert!((bp.hi[k] + bp.hi[n - 1 - k]).abs() < 1e-6);
        }
    }

    #[test]
    fn rates_and_bands_are_checked() {
        assert_eq!(Rx::new(8_000, Mode::Dsb).err(), Some(Error::Rate));
        assert_eq!(Tx::new(44_100, Mode::Isb).err(), Some(Error::Rate));
        let mut rx = Rx::new(12_000, Mode::Isb).unwrap();
        assert_eq!(rx.set_band(Band { lo: 50, hi: 2700 }), Err(Error::Band));
        assert_eq!(rx.set_band(Band { lo: 300, hi: 5000 }), Err(Error::Band));
        assert_eq!(rx.set_band(Band { lo: 1000, hi: 1200 }), Err(Error::Band));
        assert_eq!(rx.set_band(Band { lo: 200, hi: 3000 }), Ok(()));
        assert_eq!(rx.band(), Band { lo: 200, hi: 3000 });
        let mut rx = Rx::new(48_000, Mode::Isb).unwrap();
        assert_eq!(rx.set_band(Band { lo: 300, hi: 6000 }), Ok(()));
    }

    #[test]
    fn q15_clips() {
        assert_eq!(to_q15(2.0), 32767);
        assert_eq!(to_q15(-2.0), -32768);
        assert_eq!(to_q15(f32::NAN), 0);
        assert_eq!(to_q15(0.5), 16384);
    }
}

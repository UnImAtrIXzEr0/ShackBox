//! FT8 receiver: 12 kHz audio in, decoded messages out.
//!
//! The slot's audio is kept (360 KB) with a spectrogram of it (360 KB), so
//! decoded signals can be subtracted from the audio.
//!
//! 1. Every quarter symbol (40 ms) the last symbol's worth of samples (1920,
//!    0.16 s) is zero-padded to 3840 and Fourier transformed. The bins are
//!    3.125 Hz apart, so the tones, 6.25 Hz apart, sit on every second bin
//!    and a signal falling between tones is still seen at half a tone's
//!    offset. Magnitudes are kept as 8-bit decibels.
//! 2. [`Receiver::finish`] scores every start time and frequency against
//!    the three Costas sync blocks (the expected tone against its
//!    neighbours in frequency and time), keeps the best, reads soft bits
//!    from the tone energies, and runs belief propagation (min-sum) and the
//!    CRC.
//! 3. Each signal that decodes is refined against the audio (start and
//!    frequency, using its Costas tones) and subtracted, one fitted
//!    amplitude and phase per symbol. The spectrogram is rebuilt and the
//!    search runs again, up to three rounds, so weaker signals that a strong
//!    neighbour had drowned come out.
//!
//! Written from the protocol description; the method follows what
//! kgoba/ft8_lib (MIT) does and was checked against its test recordings.
//!
//! No allocation. The struct is large; put it in static memory.

use crate::ldpc::{decode_min_sum as decode, message_bits};
use crate::message::{unpack, Msg, Unpacked};
use crate::{check_crc, COSTAS, GRAY, N, SYNC_AT};

pub const SAMPLE_RATE: u32 = 12_000;
/// Samples in one symbol.
const SYM: usize = 1920;
/// A frame every quarter symbol.
const HOP: usize = SYM / 4;
const FFT_N: usize = 2 * SYM;
const N1: usize = 256; // power-of-two factor
const N2: usize = 15; // odd factor
/// Hz per bin.
pub const BIN_HZ: f32 = 12_000.0 / FFT_N as f32;
/// First bin kept (100 Hz) and how many (to 3100 Hz).
const BIN0: usize = 32;
pub const BINS: usize = 960;
/// Frames in a slot: 15 s of audio.
pub const FRAMES: usize = (15 * SAMPLE_RATE as usize - SYM) / HOP + 1;
/// Samples the receiver takes in a slot.
const SLOT_SAMPLES: usize = (FRAMES - 1) * HOP + SYM;
/// Earliest and latest start tried, in frames (40 ms), relative to the slot.
const MIN_START: i32 = -45;
const MAX_START: i32 = 100;
/// Candidates tried per slot, and the weakest sync score worth trying.
const MAX_CANDIDATES: usize = 120;
const MIN_SCORE: i32 = 5;
const BP_ITERS: u32 = 30;
/// Search-decode-erase rounds.
const PASSES: usize = 3;
pub const MAX_SPOTS: usize = 40;

/// One decoded message.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Spot {
    pub text: Msg,
    /// Audio frequency of the lowest tone, Hz.
    pub freq_hz: f32,
    /// Start time against the nominal 0.5 s into the slot, seconds.
    pub dt_s: f32,
    /// Signal to noise in 2500 Hz, dB.
    pub snr_db: f32,
}

#[derive(Clone, Copy)]
struct Candidate {
    start: i32, // frames
    bin: usize, // of tone 0, in 3.125 Hz bins from BIN0
    score: i32,
}

pub struct Receiver {
    /// The slot's audio, kept so decoded signals can be subtracted.
    audio: [i16; SLOT_SAMPLES],
    n_in: usize,
    frames: usize,
    wf: [[u8; BINS]; FRAMES],
    tw: [(f32, f32); FFT_N],
    ready: bool,
}

impl Receiver {
    pub const fn new() -> Self {
        Receiver {
            audio: [0; SLOT_SAMPLES],
            n_in: 0,
            frames: 0,
            wf: [[0; BINS]; FRAMES],
            tw: [(0.0, 0.0); FFT_N],
            ready: false,
        }
    }

    /// Begin a slot (at a multiple of 15 s of UTC).
    pub fn start(&mut self) {
        if !self.ready {
            for (k, t) in self.tw.iter_mut().enumerate() {
                let a = -2.0 * core::f32::consts::PI * k as f32 / FFT_N as f32;
                *t = (libm::cosf(a), libm::sinf(a));
            }
            self.ready = true;
        }
        self.n_in = 0;
        self.frames = 0;
    }

    pub fn seconds(&self) -> u32 {
        (self.n_in / SAMPLE_RATE as usize) as u32
    }

    pub fn frames(&self) -> usize {
        self.frames
    }

    /// Feed audio. Samples past the end of the slot are ignored.
    pub fn push(&mut self, x: &[i16]) {
        for &v in x {
            if self.frames >= FRAMES {
                return;
            }
            self.audio[self.n_in] = v;
            self.n_in += 1;
            if self.n_in >= SYM && (self.n_in - SYM).is_multiple_of(HOP) {
                let f = (self.n_in - SYM) / HOP;
                self.frame(f);
                self.frames = f + 1;
            }
        }
    }

    fn frame(&mut self, f: usize) {
        let mut re = [0.0f32; FFT_N];
        let mut im = [0.0f32; FFT_N];
        for (k, x) in re.iter_mut().enumerate().take(SYM) {
            *x = self.audio[f * HOP + k] as f32;
        }
        fft(&mut re, &mut im, &self.tw);
        for (j, o) in self.wf[f].iter_mut().enumerate() {
            let e = re[BIN0 + j] * re[BIN0 + j] + im[BIN0 + j] * im[BIN0 + j];
            // Decibels of energy per sample, 0.5 dB steps from 20 dB.
            let db = 10.0 * libm::log10f(e / SYM as f32 + 1e-12);
            *o = (2.0 * (db - 20.0)).clamp(0.0, 255.0) as u8;
        }
    }

    /// Sync score of a start and frequency: how much the Costas tones
    /// stand above their neighbours, averaged.
    fn sync_score(&self, start: i32, bin: usize) -> i32 {
        let mut score = 0i32;
        let mut count = 0i32;
        for &blk in &SYNC_AT {
            for (k, &tone) in COSTAS.iter().enumerate() {
                let sym = (blk + k) as i32;
                let f = start + 4 * sym;
                if f < 0 {
                    continue;
                }
                let f = f as usize;
                if f >= self.frames {
                    break;
                }
                let row = &self.wf[f];
                let at = |t: usize| row[bin + 2 * t] as i32;
                let sm = tone as usize;
                let me = at(sm);
                if sm > 0 {
                    score += me - at(sm - 1);
                    count += 1;
                }
                if sm < 7 {
                    score += me - at(sm + 1);
                    count += 1;
                }
                if k > 0 && f >= 4 {
                    score += me - self.wf[f - 4][bin + 2 * sm] as i32;
                    count += 1;
                }
                if k + 1 < 7 && f + 4 < self.frames {
                    score += me - self.wf[f + 4][bin + 2 * sm] as i32;
                    count += 1;
                }
            }
        }
        if count > 0 {
            score / count
        } else {
            0
        }
    }

    /// Soft bits (positive = 1) for a candidate, scaled for the decoder.
    fn soft_bits(&self, c: &Candidate) -> [f32; N] {
        let mut llr = [0.0f32; N];
        for k in 0..58 {
            let sym = k + if k < 29 { 7 } else { 14 };
            let f = c.start + 4 * sym as i32;
            if f < 0 || f as usize >= self.frames {
                continue; // no data heard: no opinion
            }
            let row = &self.wf[f as usize];
            let mut s = [0.0f32; 8];
            for (j, v) in s.iter_mut().enumerate() {
                *v = row[c.bin + 2 * GRAY[j] as usize] as f32;
            }
            let m4 = |a: usize, b: usize, c: usize, d: usize| s[a].max(s[b]).max(s[c]).max(s[d]);
            llr[3 * k] = m4(4, 5, 6, 7) - m4(0, 1, 2, 3);
            llr[3 * k + 1] = m4(2, 3, 6, 7) - m4(0, 1, 4, 5);
            llr[3 * k + 2] = m4(1, 3, 5, 7) - m4(0, 2, 4, 6);
        }
        // Scale to unit-ish variance times a constant the decoder likes.
        let n = N as f32;
        let sum: f32 = llr.iter().sum();
        let sum2: f32 = llr.iter().map(|x| x * x).sum();
        let var = (sum2 - sum * sum / n) / n;
        if var > 0.0 {
            let g = libm::sqrtf(24.0 / var);
            for x in llr.iter_mut() {
                *x *= g;
            }
        }
        llr
    }

    /// Mean noise energy (per sample, in the units of `wf`'s decibels, as a
    /// linear value): the median of a sample of the spectrogram over the
    /// mean-to-median ratio of exponentially distributed noise.
    fn noise_db(&self) -> f32 {
        let mut v = [0u8; 2048];
        let total = self.frames * BINS;
        let n = v.len();
        for (k, o) in v.iter_mut().enumerate() {
            let i = k * total / n;
            *o = self.wf[i / BINS][i % BINS];
        }
        v.sort_unstable();
        // Median in dB, then the mean is 10*log10(1/ln 2) = 1.6 dB above it.
        v[n / 2] as f32 / 2.0 + 20.0 + 1.6
    }

    /// Search and decode. Spots are written to `out`; the count returned.
    pub fn finish(&mut self, out: &mut [Option<Spot>; MAX_SPOTS]) -> usize {
        self.finish_passes(out, PASSES)
    }

    /// Like [`finish`](Self::finish) with the number of search-and-subtract
    /// rounds chosen: 1 is the quick look (about a third of the work, and
    /// about 70% of the decodes on real recordings); 2 gets nearly all of
    /// what 3 does. Call one of the two, once per slot: decoding takes the
    /// signals it finds out of the stored audio.
    pub fn finish_passes(&mut self, out: &mut [Option<Spot>; MAX_SPOTS], passes: usize) -> usize {
        *out = [None; MAX_SPOTS];
        if self.frames < 4 * 40 {
            return 0;
        }
        let noise = self.noise_db();
        let mut n_out = 0;
        let mut seen = [[0u8; 10]; MAX_SPOTS];
        // A strong signal's tones leak into the soft bits of weaker ones
        // near it. After each pass, what was decoded is blanked out of the
        // spectrogram and the search runs again on what is left.
        let passes = passes.clamp(1, PASSES);
        for pass in 0..passes {
            let before = n_out;
            let mut top = [Candidate { start: 0, bin: 0, score: i32::MIN }; MAX_CANDIDATES];
            let n_top = self.candidates(&mut top);
            let mut found = [(Candidate { start: 0, bin: 0, score: 0 }, [0u8; 10]); MAX_SPOTS];
            let mut n_found = 0;
            for c in &top[..n_top] {
                let llr = self.soft_bits(c);
                let Some(bits) = decode(&llr, BP_ITERS) else {
                    continue;
                };
                let Some(payload) = check_crc(&message_bits(&bits)) else {
                    continue;
                };
                if seen[..n_out].contains(&payload) || n_out == MAX_SPOTS {
                    continue;
                }
                let Unpacked::Text(text) = unpack(&payload) else {
                    continue;
                };
                seen[n_out] = payload;
                out[n_out] = Some(Spot {
                    text,
                    freq_hz: (BIN0 + c.bin) as f32 * BIN_HZ,
                    dt_s: c.start as f32 * HOP as f32 / SAMPLE_RATE as f32 - 0.5,
                    snr_db: self.snr(c, &payload, noise),
                });
                found[n_found] = (*c, payload);
                n_found += 1;
                n_out += 1;
            }
            if n_out == before || pass + 1 == passes {
                break; // nothing new, or no pass left to gain from subtracting
            }
            for (c, payload) in &found[..n_found] {
                self.subtract(c, payload);
            }
            self.rebuild();
        }
        n_out
    }

    /// The best sync candidates, strongest first; how many.
    fn candidates(&self, top: &mut [Candidate; MAX_CANDIDATES]) -> usize {
        let mut n_top = 0;
        for start in MIN_START..=MAX_START {
            for bin in 0..BINS - 14 {
                let score = self.sync_score(start, bin);
                if score < MIN_SCORE {
                    continue;
                }
                // One entry per peak: a strong signal scores high in the
                // cells around it too, and they would fill the list.
                let near = top[..n_top]
                    .iter()
                    .position(|t| (t.start - start).abs() <= 2 && t.bin.abs_diff(bin) <= 3);
                if let Some(k) = near {
                    if top[k].score >= score {
                        continue;
                    }
                    // Replace the weaker neighbour: take it out, then insert.
                    top.copy_within(k + 1..n_top, k);
                    n_top -= 1;
                } else if n_top == top.len() && score <= top[n_top - 1].score {
                    continue;
                }
                // Insert in order, dropping the weakest if full.
                let mut i = if n_top < top.len() { n_top } else { n_top - 1 };
                while i > 0 && top[i - 1].score < score {
                    top[i] = top[i - 1];
                    i -= 1;
                }
                top[i] = Candidate { start, bin, score };
                if n_top < top.len() {
                    n_top += 1;
                }
            }
        }
        n_top
    }

    /// Coherent energy of the signal's sync tones at a start (samples) and
    /// frequency: the tones it would have, correlated one symbol at a time.
    fn sync_energy(&self, t0: i32, f0: f32) -> f32 {
        let mut e = 0.0f32;
        for &blk in &SYNC_AT {
            for (k, &tone) in COSTAS.iter().enumerate() {
                let n = t0 + ((blk + k) * SYM) as i32;
                if n < 0 || n as usize + SYM > self.n_in {
                    continue;
                }
                let (re, im) = self.correlate(n as usize, SYM, f0 + 6.25 * tone as f32);
                e += re * re + im * im;
            }
        }
        e
    }

    /// `sum x[n+k] e^{-j 2 pi f k / rate}` over `len` samples.
    fn correlate(&self, n: usize, len: usize, f: f32) -> (f32, f32) {
        let w = -2.0 * core::f32::consts::PI * f / SAMPLE_RATE as f32;
        let (wr, wi) = (libm::cosf(w), libm::sinf(w));
        let (mut pr, mut pi) = (1.0f32, 0.0f32);
        let (mut sr, mut si) = (0.0f32, 0.0f32);
        for &x in &self.audio[n..n + len] {
            let x = x as f32;
            sr += x * pr;
            si += x * pi;
            let t = pr * wr - pi * wi;
            pi = pr * wi + pi * wr;
            pr = t;
        }
        (sr, si)
    }

    /// Take a decoded signal out of the audio. Its start and frequency are
    /// refined first against the audio (the spectrogram gives them only to
    /// within a quarter symbol and half a bin), then every symbol's tone is
    /// fitted with its own amplitude and phase and subtracted.
    fn subtract(&mut self, c: &Candidate, payload: &[u8; 10]) {
        let tones = crate::symbols(payload);
        let mut t0 = c.start * HOP as i32;
        let mut f0 = (BIN0 + c.bin) as f32 * BIN_HZ;
        // Coarse to fine: start, then frequency, then start again.
        for (dt, df) in [(120, 0.5f32), (30, 0.1)] {
            let mut best = (self.sync_energy(t0, f0), t0, f0);
            for i in -4i32..=4 {
                let e = self.sync_energy(t0 + i * dt, f0);
                if e > best.0 {
                    best = (e, t0 + i * dt, f0);
                }
            }
            t0 = best.1;
            for i in -4i32..=4 {
                let f = f0 + i as f32 * df;
                let e = self.sync_energy(t0, f);
                if e > best.0 {
                    best = (e, t0, f);
                }
            }
            t0 = best.1;
            f0 = best.2;
        }
        for (i, &t) in tones.iter().enumerate() {
            let n0 = t0 + (i * SYM) as i32;
            let (lo, hi) = (n0.max(0), (n0 + SYM as i32).min(self.n_in as i32));
            if hi - lo < (SYM / 2) as i32 {
                continue;
            }
            let f = f0 + 6.25 * t as f32;
            let w = 2.0 * core::f32::consts::PI * f / SAMPLE_RATE as f32;
            // Phase at the first sample we have, so the fit is exact.
            let ph0 = w * (lo - n0) as f32;
            let (n, len) = (lo as usize, (hi - lo) as usize);
            let (zr, zi) = self.correlate_from(n, len, f, ph0);
            let (ar, ai) = (2.0 * zr / len as f32, 2.0 * zi / len as f32);
            let (wr, wi) = (libm::cosf(w), libm::sinf(w));
            let (mut pr, mut pi) = (libm::cosf(ph0), libm::sinf(ph0));
            for x in &mut self.audio[n..n + len] {
                let y = ar * pr - ai * pi;
                *x = (*x as f32 - y).clamp(-32768.0, 32767.0) as i16;
                let t = pr * wr - pi * wi;
                pi = pr * wi + pi * wr;
                pr = t;
            }
        }
    }

    /// Like `correlate`, against a tone whose phase is `ph0` at the first
    /// sample: `sum x e^{-j (ph0 + w k)}`.
    fn correlate_from(&self, n: usize, len: usize, f: f32, ph0: f32) -> (f32, f32) {
        let w = -2.0 * core::f32::consts::PI * f / SAMPLE_RATE as f32;
        let (wr, wi) = (libm::cosf(w), libm::sinf(w));
        let (mut pr, mut pi) = (libm::cosf(-ph0), libm::sinf(-ph0));
        let (mut sr, mut si) = (0.0f32, 0.0f32);
        for &x in &self.audio[n..n + len] {
            let x = x as f32;
            sr += x * pr;
            si += x * pi;
            let t = pr * wr - pi * wi;
            pi = pr * wi + pi * wr;
            pr = t;
        }
        (sr, si)
    }

    /// Recompute the spectrogram from the audio (after subtraction).
    fn rebuild(&mut self) {
        for f in 0..self.frames {
            self.frame(f);
        }
    }

    /// Signal to noise in 2500 Hz: energy at the tones actually sent against
    /// the noise, per 6.25 Hz tone, referred to 2500 Hz.
    fn snr(&self, c: &Candidate, payload: &[u8; 10], noise_db: f32) -> f32 {
        let sent = crate::symbols(payload);
        let (mut sum, mut n) = (0.0f32, 0);
        for (i, &t) in sent.iter().enumerate() {
            let f = c.start + 4 * i as i32;
            if f < 0 || f as usize >= self.frames {
                continue;
            }
            let db = self.wf[f as usize][c.bin + 2 * t as usize] as f32 / 2.0 + 20.0;
            sum += libm::powf(10.0, db / 10.0);
            n += 1;
        }
        if n == 0 {
            return -30.0;
        }
        let sig = sum / n as f32;
        let noise = libm::powf(10.0, noise_db / 10.0);
        10.0 * libm::log10f(((sig - noise) / noise).max(1e-3)) - 10.0 * libm::log10f(2500.0 / 6.25)
    }
}

impl Default for Receiver {
    fn default() -> Self {
        Self::new()
    }
}

/// FFT of 3840 points (256 x 15): fifteen FFTs of 256, a twiddle
/// pass, and 256 DFTs of 15.
fn fft(re: &mut [f32; FFT_N], im: &mut [f32; FFT_N], tw: &[(f32, f32); FFT_N]) {
    let mut yr = [[0.0f32; N1]; N2];
    let mut yi = [[0.0f32; N1]; N2];
    for n2 in 0..N2 {
        let mut ar = [0.0f32; N1];
        let mut ai = [0.0f32; N1];
        for n1 in 0..N1 {
            ar[n1] = re[n2 + N2 * n1];
            ai[n1] = im[n2 + N2 * n1];
        }
        fft256(&mut ar, &mut ai, tw);
        for k1 in 0..N1 {
            let (wr, wi) = tw[(n2 * k1) % FFT_N];
            yr[n2][k1] = ar[k1] * wr - ai[k1] * wi;
            yi[n2][k1] = ar[k1] * wi + ai[k1] * wr;
        }
    }
    for k1 in 0..N1 {
        for k2 in 0..N2 {
            let (mut sr, mut si) = (0.0f32, 0.0f32);
            for n2 in 0..N2 {
                let (wr, wi) = tw[(N1 * ((n2 * k2) % N2)) % FFT_N];
                sr += yr[n2][k1] * wr - yi[n2][k1] * wi;
                si += yr[n2][k1] * wi + yi[n2][k1] * wr;
            }
            re[k1 + N1 * k2] = sr;
            im[k1 + N1 * k2] = si;
        }
    }
}

/// Radix-2 FFT of 256 points; twiddles are every 15th entry of the table.
fn fft256(re: &mut [f32; N1], im: &mut [f32; N1], tw: &[(f32, f32); FFT_N]) {
    for i in 0..N1 {
        let j = ((i as u32).reverse_bits() >> 24) as usize;
        if j > i {
            re.swap(i, j);
            im.swap(i, j);
        }
    }
    let mut len = 2;
    while len <= N1 {
        let step = (N1 / len) * N2;
        for start in (0..N1).step_by(len) {
            for k in 0..len / 2 {
                let (wr, wi) = tw[k * step];
                let (a, b) = (start + k, start + k + len / 2);
                let tr = re[b] * wr - im[b] * wi;
                let ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr;
                im[b] = im[a] - ti;
                re[a] += tr;
                im[a] += ti;
            }
        }
        len *= 2;
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_mixed_radix_fft_matches_a_direct_transform() {
        let mut tw = [(0.0f32, 0.0f32); FFT_N];
        for (k, t) in tw.iter_mut().enumerate() {
            let a = -2.0 * core::f64::consts::PI * k as f64 / FFT_N as f64;
            *t = (a.cos() as f32, a.sin() as f32);
        }
        // A few tones and a bit of everything else.
        let x: Vec<(f32, f32)> = (0..FFT_N)
            .map(|n| {
                let t = n as f64;
                let v = (2.0 * std::f64::consts::PI * 37.0 * t / FFT_N as f64).sin()
                    + 0.5 * (2.0 * std::f64::consts::PI * 411.0 * t / FFT_N as f64).cos()
                    + ((n * 7919) % 101) as f64 / 101.0 - 0.5;
                let w = if n < 1920 { 1.0 } else { 0.0 };
                ((v * w) as f32, ((n % 13) as f64 * 0.1 * w) as f32)
            })
            .collect();
        let mut re = [0.0f32; FFT_N];
        let mut im = [0.0f32; FFT_N];
        for (i, (a, b)) in x.iter().enumerate() {
            re[i] = *a;
            im[i] = *b;
        }
        fft(&mut re, &mut im, &tw);
        // Compare a spread of bins with the definition, in double precision.
        let mut worst = 0.0f64;
        for k in (0..FFT_N).step_by(97).chain([0, 1, 37, 411, 1919, 1920, 3839]) {
            let (mut sr, mut si) = (0.0f64, 0.0f64);
            for (n, (a, b)) in x.iter().enumerate() {
                let ang = -2.0 * std::f64::consts::PI * ((n * k) % FFT_N) as f64 / FFT_N as f64;
                let (c, s) = (ang.cos(), ang.sin());
                sr += *a as f64 * c - *b as f64 * s;
                si += *a as f64 * s + *b as f64 * c;
            }
            let err = ((re[k] as f64 - sr).powi(2) + (im[k] as f64 - si).powi(2)).sqrt();
            worst = worst.max(err);
        }
        assert!(worst < 0.05, "worst error {worst}");
    }
}

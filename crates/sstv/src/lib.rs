//! Slow-scan TV, Martin M1 and M2: a picture in, audio out; audio in, the
//! picture a line at a time out. No allocation, and the decoder never holds
//! the picture: each finished line is handed over and the caller paints it.
//!
//! The format (from the published Martin mode descriptions, typed from memory
//! of them and **not checked against a real SSTV station or program**): a
//! leader of 1900 Hz (300 ms), a 10 ms break at 1200 Hz, another 300 ms
//! leader, then the VIS code as bits of 30 ms (start 1200 Hz, seven data bits
//! least significant first with 1100 Hz for 1 and 1300 Hz for 0, an even
//! parity bit, a stop bit at 1200 Hz). Then 256 lines. A line is a 4.862 ms
//! sync pulse at 1200 Hz, a 0.572 ms porch at 1500 Hz, and the green, blue and
//! red scans, each of 320 pixels followed by a 0.572 ms separator at 1500 Hz.
//! A pixel is a tone from 1500 Hz (0) to 2300 Hz (255). A scan is 146.432 ms
//! in M1 and 73.216 ms in M2.
//!
//! Pictures cross this interface as 320 pixels of R, G, B bytes (960 a line).
#![cfg_attr(not(test), no_std)]

pub const WIDTH: usize = 320;
pub const HEIGHT: usize = 256;
/// Bytes in a line of the picture.
pub const LINE_BYTES: usize = WIDTH * 3;
/// Audio rate of the decoder.
pub const RX_RATE: u32 = 12_000;

const SYNC_NS: u64 = 4_862_000;
const PORCH_NS: u64 = 572_000;
const SEP_NS: u64 = 572_000;
const BIT_NS: u64 = 30_000_000;
const LEADER_NS: u64 = 300_000_000;
const BREAK_NS: u64 = 10_000_000;
const F_SYNC: f32 = 1200.0;
const F_BLACK: f32 = 1500.0;
const F_WHITE: f32 = 2300.0;
const F_LEADER: f32 = 1900.0;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Mode {
    M1,
    M2,
}

impl Mode {
    pub fn vis(self) -> u8 {
        match self {
            Mode::M1 => 44,
            Mode::M2 => 40,
        }
    }
    pub fn from_vis(v: u8) -> Option<Mode> {
        match v {
            44 => Some(Mode::M1),
            40 => Some(Mode::M2),
            _ => None,
        }
    }
    /// Nanoseconds of one colour scan.
    fn scan_ns(self) -> u64 {
        match self {
            Mode::M1 => 146_432_000,
            Mode::M2 => 73_216_000,
        }
    }
    /// Nanoseconds of one line, sync to sync.
    pub fn line_ns(self) -> u64 {
        SYNC_NS + PORCH_NS + 3 * (self.scan_ns() + SEP_NS)
    }
    /// Seconds a whole picture takes (for a progress bar).
    pub fn picture_seconds(self) -> u32 {
        (self.line_ns() * HEIGHT as u64 / 1_000_000_000) as u32 + 1
    }
    pub fn code(self) -> u8 {
        match self {
            Mode::M1 => 1,
            Mode::M2 => 2,
        }
    }
}

/// Where the encoder gets its picture.
pub trait Image {
    /// Fill `rgb` with line `y` (0..256): 320 pixels of R, G, B.
    fn line(&mut self, y: usize, rgb: &mut [u8; LINE_BYTES]);
}

// ---------------------------------------------------------------------------
// Encoder
// ---------------------------------------------------------------------------

/// The tones to send: audio samples at `rate`, a whole picture.
pub struct Encoder {
    mode: Mode,
    rate: u32,
    n: u64,
    phase: f64,
    cache: [u8; LINE_BYTES],
    cached: usize,
    vis_bits: [bool; 10],
}

impl Encoder {
    pub const fn new() -> Self {
        Encoder { mode: Mode::M1, rate: 24_000, n: 0, phase: 0.0, cache: [0; LINE_BYTES], cached: usize::MAX, vis_bits: [false; 10] }
    }

    /// Start a picture. `rate` is the sample rate of the audio (8000 to 48000).
    pub fn start(&mut self, mode: Mode, rate: u32) -> bool {
        if !(8_000..=48_000).contains(&rate) {
            return false;
        }
        self.mode = mode;
        self.rate = rate;
        self.n = 0;
        self.phase = 0.0;
        self.cached = usize::MAX;
        let v = mode.vis();
        let mut ones = 0;
        for k in 0..7 {
            let bit = (v >> k) & 1 == 1;
            self.vis_bits[k] = bit;
            ones += bit as u32;
        }
        self.vis_bits[7] = ones % 2 == 1; // even parity
        true
    }

    /// The tone at a time since the start, or `None` past the end.
    fn tone(&mut self, t: u64, img: &mut impl Image) -> Option<f32> {
        // Preamble.
        let mut at = 0u64;
        if t < at + LEADER_NS {
            return Some(F_LEADER);
        }
        at += LEADER_NS;
        if t < at + BREAK_NS {
            return Some(F_SYNC);
        }
        at += BREAK_NS;
        if t < at + LEADER_NS {
            return Some(F_LEADER);
        }
        at += LEADER_NS;
        // Start bit, 8 bits (7 data and parity), stop bit: 10 slots.
        if t < at + 10 * BIT_NS {
            let slot = ((t - at) / BIT_NS) as usize;
            return Some(match slot {
                0 | 9 => F_SYNC,
                k => {
                    if self.vis_bits[k - 1] {
                        1100.0
                    } else {
                        1300.0
                    }
                }
            });
        }
        at += 10 * BIT_NS;
        let line_ns = self.mode.line_ns();
        let y = ((t - at) / line_ns) as usize;
        if y >= HEIGHT {
            return None;
        }
        if self.cached != y {
            img.line(y, &mut self.cache);
            self.cached = y;
        }
        let mut off = (t - at) % line_ns;
        if off < SYNC_NS {
            return Some(F_SYNC);
        }
        off -= SYNC_NS;
        if off < PORCH_NS {
            return Some(F_BLACK);
        }
        off -= PORCH_NS;
        let scan = self.mode.scan_ns();
        let ch = (off / (scan + SEP_NS)) as usize;
        let within = off % (scan + SEP_NS);
        if within >= scan {
            return Some(F_BLACK);
        }
        let p = (within * WIDTH as u64 / scan) as usize;
        // Order on the air: green, blue, red.
        let idx = [1usize, 2, 0][ch.min(2)];
        let v = f32::from(self.cache[p * 3 + idx]);
        Some(F_BLACK + (F_WHITE - F_BLACK) * v / 255.0)
    }

    /// The next audio sample, or `None` when the picture is done.
    pub fn next_sample(&mut self, img: &mut impl Image) -> Option<i16> {
        let t = self.n * 1_000_000_000 / u64::from(self.rate);
        let f = self.tone(t, img)?;
        self.n += 1;
        self.phase += core::f64::consts::TAU * f64::from(f) / f64::from(self.rate);
        if self.phase > core::f64::consts::TAU {
            self.phase -= core::f64::consts::TAU;
        }
        Some((8000.0 * libm::sin(self.phase)) as i16)
    }

    /// Seconds sent so far.
    pub fn seconds(&self) -> u32 {
        (self.n / u64::from(self.rate)) as u32
    }

    pub fn mode(&self) -> Mode {
        self.mode
    }
}

impl Default for Encoder {
    fn default() -> Self {
        Self::new()
    }
}

// ---------------------------------------------------------------------------
// Decoder
// ---------------------------------------------------------------------------

/// What the decoder reports.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Event<'a> {
    /// A picture of this mode begins (the VIS code was read).
    Start(Mode),
    /// Line `y` of the picture, 320 pixels of R, G, B.
    Line { y: u16, rgb: &'a [u8; LINE_BYTES] },
    /// All 256 lines are in.
    End,
    /// Sync was lost for several lines in a row; the picture is dropped.
    Lost,
}

/// Samples of frequency kept: a line of M1 plus room to find the next sync.
const BUF: usize = 5_600;
const GUARD: usize = 70;
const LOST_AFTER: u8 = 4;
/// Signal power under which the frequency is not trusted (and held).
const MIN_POWER: f32 = 1e-4;

#[derive(Clone, Copy, PartialEq, Eq)]
enum State {
    /// Looking for a leader.
    Search,
    /// Leader heard; waiting for the start bit.
    Leader,
    /// Collecting the VIS bits.
    Vis,
    /// The stop bit and first sync are going by: waiting for the sync's end.
    FirstSync,
    /// Collecting the lines.
    Image,
}

pub struct Decoder {
    // Demodulator.
    c: f32,
    s: f32,
    i1: f32,
    q1: f32,
    hist: [f32; HILBERT],
    pi: f32,
    pq: f32,
    last_f: f32,
    // Sequencer.
    state: State,
    /// Frequency samples (Hz minus 1700) since the start of a VIS, or of the
    /// current line in the image state.
    buf: [i16; BUF],
    have: usize,
    leader_run: u32,
    sync_run: u32,
    mode: Mode,
    y: u16,
    missed: u8,
    /// Tuning error in Hz measured on the sync tone.
    offset: f32,
    /// Smoothed and previous raw frequency, for the states that look for tones.
    fa: f32,
    prev: [f32; 2],
    /// Line samples for the mode, and the offsets of each part, in samples.
    rgb: [u8; LINE_BYTES],
}

const FC: f32 = 1700.0;
/// Taps of the Hilbert filter (odd), and the magnitudes of its odd taps,
/// 2/(pi n) under a Hamming window, for n = 1, 3, 5, ...
const HILBERT: usize = 31;
const HILBERT_TAPS: [f32; 8] = hilbert_taps();

const fn hilbert_taps() -> [f32; 8] {
    // Computed once here with a series for cos, so that it is a constant.
    let mut t = [0.0f32; 8];
    let mut j = 0;
    while j < 8 {
        let n = (2 * j + 1) as f64;
        let x = core::f64::consts::PI * n / 16.0; // Hamming: 0.54 + 0.46 cos(pi n / 16)
        // cos by Taylor series after reducing the argument to -pi..pi.
        let mut a = x;
        while a > core::f64::consts::PI {
            a -= 2.0 * core::f64::consts::PI;
        }
        let a2 = a * a;
        let mut term = 1.0;
        let mut sum = 1.0;
        let mut k = 1;
        while k < 14 {
            term *= -a2 / ((2 * k - 1) as f64 * (2 * k) as f64);
            sum += term;
            k += 1;
        }
        let w = 0.54 + 0.46 * sum;
        t[j] = (2.0 / (core::f64::consts::PI * n) * w) as f32;
        j += 1;
    }
    t
}

impl Default for Decoder {
    fn default() -> Self {
        Self::new()
    }
}

impl Decoder {
    pub const fn new() -> Self {
        Decoder {
            c: 1.0,
            s: 0.0,
            i1: 0.0,
            q1: 0.0,
            hist: [0.0; HILBERT],
            pi: 0.0,
            pq: 0.0,
            last_f: 0.0,
            state: State::Search,
            buf: [0; BUF],
            have: 0,
            leader_run: 0,
            sync_run: 0,
            mode: Mode::M1,
            y: 0,
            missed: 0,
            offset: 0.0,
            fa: 0.0,
            prev: [0.0; 2],
            rgb: [0; LINE_BYTES],
        }
    }

    /// Forget any picture in progress and look for a new leader.
    pub fn reset(&mut self) {
        self.state = State::Search;
        self.have = 0;
        self.leader_run = 0;
        self.sync_run = 0;
    }

    /// True while a picture is being received.
    pub fn busy(&self) -> bool {
        matches!(self.state, State::Vis | State::FirstSync | State::Image)
    }

    pub fn mode(&self) -> Mode {
        self.mode
    }

    /// The line the next event will be about.
    pub fn line(&self) -> u16 {
        self.y
    }

    /// Instantaneous frequency of the audio, Hz. The analytic signal is made
    /// with a 31-tap Hilbert filter (a real mixer leaves an image that makes
    /// the estimate ripple by hundreds of Hz), mixed down by `FC`, lightly
    /// low-passed, and the angle between successive samples is the frequency.
    fn demod(&mut self, x: i16) -> f32 {
        const A: f32 = 0.6;
        const W: f32 = core::f32::consts::TAU * FC / RX_RATE as f32;
        let v = f32::from(x) / 32768.0;
        self.hist.copy_within(0..HILBERT - 1, 1);
        self.hist[0] = v;
        // hist[k] is the sample k ago. The imaginary part is the Hilbert
        // transform at the centre tap; the real part is that same sample.
        let mut h = 0.0;
        for k in (0..HILBERT).step_by(2) {
            let n = k as i32 - (HILBERT as i32 - 1) / 2;
            h += HILBERT_TAPS[(n.unsigned_abs() as usize - 1) / 2] * if n > 0 { 1.0 } else { -1.0 } * self.hist[k];
        }
        let re = self.hist[(HILBERT - 1) / 2];
        // Mix down: (re + j h) * e^{-jwt}.
        let (c, sn) = (self.c, self.s);
        let (mi, mq) = (re * c + h * sn, h * c - re * sn);
        let nc = c * libm::cosf(W) - sn * libm::sinf(W);
        self.s = sn * libm::cosf(W) + c * libm::sinf(W);
        self.c = nc;
        let r = 1.5 - 0.5 * (self.c * self.c + self.s * self.s);
        self.c *= r;
        self.s *= r;
        self.i1 += (mi - self.i1) * A;
        self.q1 += (mq - self.q1) * A;
        let (i, q) = (self.i1, self.q1);
        let p = i * i + q * q;
        let f = if p < MIN_POWER * MIN_POWER {
            self.last_f
        } else {
            let re = i * self.pi + q * self.pq;
            let im = q * self.pi - i * self.pq;
            FC + libm::atan2f(im, re) * RX_RATE as f32 / core::f32::consts::TAU
        };
        self.pi = i;
        self.pq = q;
        self.last_f = f;
        f
    }

    /// Feed audio at 12 kHz.
    pub fn push<F: FnMut(Event)>(&mut self, x: &[i16], mut out: F) {
        for &s in x {
            let f = self.demod(s);
            self.step(f, &mut out);
        }
    }

    fn put(&mut self, f: f32) -> bool {
        if self.have < BUF {
            self.buf[self.have] = (f - FC).clamp(-1500.0, 1500.0) as i16;
            self.have += 1;
            true
        } else {
            false
        }
    }

    fn at(&self, i: usize) -> f32 {
        f32::from(self.buf[i]) + FC
    }

    fn step<F: FnMut(Event)>(&mut self, f: f32, out: &mut F) {
        // Noise makes the raw frequency jump by hundreds of Hz: the states that
        // look for tones use a smoothed value (a delay of about two samples).
        self.fa += 0.25 * (f - self.fa);
        let fraw = f;
        let (f_prev0, f_prev1) = (self.prev[0], self.prev[1]);
        self.prev = [f, f_prev0];
        let f = if matches!(self.state, State::Vis | State::Image) { f } else { self.fa };
        let in_leader = (1800.0..2010.0).contains(&f);
        let in_sync = (1120.0..1290.0).contains(&f);
        match self.state {
            State::Search => {
                self.leader_run = if in_leader { self.leader_run + 1 } else { self.leader_run.saturating_sub(3) };
                if self.leader_run >= ns_to_samples(150_000_000) as u32 {
                    self.state = State::Leader;
                    self.sync_run = 0;
                }
            }
            State::Leader => {
                if in_leader {
                    self.leader_run = (self.leader_run + 1).min(100_000);
                    self.sync_run = 0;
                } else if in_sync {
                    self.sync_run += 1;
                    // The break is 10 ms; the start bit is 30 ms: past 18 ms
                    // it can only be the start bit.
                    if self.sync_run >= ns_to_samples(18_000_000) as u32 {
                        self.state = State::Vis;
                        // Keep the start bit's own samples: it began sync_run ago.
                        self.have = 0;
                        for _ in 0..self.sync_run {
                            self.put(1200.0);
                        }
                    }
                } else {
                    // Neither leader nor sync: a short glitch is forgiven.
                    self.sync_run = self.sync_run.saturating_sub(2);
                    self.leader_run = self.leader_run.saturating_sub(6);
                    if self.leader_run == 0 {
                        self.state = State::Search;
                    }
                }
            }
            State::Vis => {
                self.put(f);
                // Start bit and the 9 slots that follow: 10 bits of 30 ms.
                if self.have >= ns_to_samples(10 * BIT_NS) {
                    self.finish_vis(out);
                }
            }
            State::FirstSync => {
                // The stop bit and the sync pulse run together at 1200 Hz;
                // the picture's timing starts where the tone leaves it.
                if in_sync {
                    self.sync_run += 1;
                    self.leader_run = 0;
                } else if f > 1350.0 {
                    if self.sync_run >= ns_to_samples(10_000_000) as u32 {
                        self.state = State::Image;
                        self.have = 0;
                        // The smoothed value crossed about two samples late.
                        self.put(f_prev1);
                        self.put(f_prev0);
                        self.put(fraw);
                    } else {
                        self.reset();
                    }
                } else {
                    // Between: a glitch. Give up if it goes on.
                    self.leader_run += 1;
                    if self.leader_run > ns_to_samples(20_000_000) as u32 {
                        self.reset();
                    }
                }
            }
            State::Image => {
                if !self.put(f) {
                    self.reset();
                    out(Event::Lost);
                    return;
                }
                let line = ns_to_samples(self.mode.line_ns());
                // The last line has no sync after it to wait for.
                let last = self.y as usize + 1 >= HEIGHT;
                let scans_end = ns_to_samples(PORCH_NS + 3 * (self.mode.scan_ns() + SEP_NS));
                if self.have >= if last { scans_end } else { line + GUARD } {
                    self.finish_line(out);
                }
            }
        }
    }

    /// The ten bit slots are in `buf`; read them.
    fn finish_vis<F: FnMut(Event)>(&mut self, out: &mut F) {
        let slot = ns_to_samples(BIT_NS);
        // Mean over the middle half of each slot.
        let mean = |d: &Decoder, k: usize| -> f32 {
            let (a, b) = (k * slot + slot / 4, k * slot + 3 * slot / 4);
            let mut s = 0.0;
            for i in a..b {
                s += d.at(i);
            }
            s / (b - a) as f32
        };
        let start = mean(self, 0);
        let stop = mean(self, 9);
        let tune = ((start - F_SYNC) + (stop - F_SYNC)) / 2.0;
        let mut v = 0u8;
        let mut ones = 0;
        let mut ok = (start - F_SYNC).abs() < 100.0 && (stop - F_SYNC).abs() < 100.0;
        for k in 0..8 {
            let m = mean(self, k + 1) - tune;
            let bit = m < 1200.0;
            if (m - if bit { 1100.0 } else { 1300.0 }).abs() > 70.0 {
                ok = false;
            }
            ones += bit as u32;
            if k < 7 && bit {
                v |= 1 << k;
            }
        }
        match Mode::from_vis(v) {
            Some(mode) if ok && ones % 2 == 0 => {
                self.mode = mode;
                self.y = 0;
                self.missed = 0;
                self.offset = tune;
                self.state = State::FirstSync;
                self.sync_run = ns_to_samples(BIT_NS) as u32; // the stop bit
                self.leader_run = 0;
                self.have = 0;
                out(Event::Start(mode));
            }
            _ => self.reset(),
        }
    }

    /// A whole line (and the start of the next sync) is in `buf`: turn it into pixels.
    fn finish_line<F: FnMut(Event)>(&mut self, out: &mut F) {
        let mode = self.mode;
        let scan = mode.scan_ns();
        let off = self.offset;
        // The three scans: green, blue, red.
        for ch in 0..3 {
            let start_ns = PORCH_NS + ch as u64 * (scan + SEP_NS);
            let idx = [1usize, 2, 0][ch];
            for p in 0..WIDTH {
                let a = ns_to_samples(start_ns + p as u64 * scan / WIDTH as u64);
                let b = ns_to_samples(start_ns + (p as u64 + 1) * scan / WIDTH as u64);
                // The middle of the pixel, at least one sample.
                let (a2, b2) = if b - a >= 4 { (a + (b - a) / 4, b - (b - a) / 4) } else { (a, b.max(a + 1)) };
                let mut s = 0.0;
                for i in a2..b2.min(self.have) {
                    s += self.at(i);
                }
                let f = s / (b2.min(self.have) - a2).max(1) as f32 - off;
                let v = (f - F_BLACK) * 255.0 / (F_WHITE - F_BLACK);
                self.rgb[p * 3 + idx] = v.clamp(0.0, 255.0) as u8;
            }
        }
        let y = self.y;
        out(Event::Line { y, rgb: &self.rgb });
        self.y += 1;
        // Where the next line's sync pulse ends: the place where the mean of
        // the 16 samples after it stands highest over the mean of 28 samples
        // from before the edge's blur, which must be sync tone. Means, not single samples, so
        // that noise on the frequency does not hide the pulse.
        let line = ns_to_samples(mode.line_ns());
        let mut new_ref = None;
        let lo = line.saturating_sub(80).max(42);
        let hi = (line + GUARD).min(self.have.saturating_sub(20));
        let mut best: Option<(usize, f32, f32)> = None;
        for e in lo..hi.max(lo) {
            let mut before = 0.0;
            for i in e - 40..e - 12 {
                before += self.at(i);
            }
            before /= 28.0;
            let mut after = 0.0;
            for i in e + 3..e + 19 {
                after += self.at(i);
            }
            after /= 16.0;
            let step = after - before;
            if (before - F_SYNC - off).abs() < 120.0 && step > 150.0 && best.is_none_or(|(_, s, _)| step > s) {
                best = Some((e, step, before));
            }
        }
        if let Some((b, _, before)) = best {
            new_ref = Some(b);
            self.missed = 0;
            self.offset += 0.3 * ((before - F_SYNC) - self.offset);
        } else {
            self.missed += 1;
        }
        if self.y as usize >= HEIGHT {
            self.reset();
            out(Event::End);
            return;
        }
        if self.missed >= LOST_AFTER {
            self.reset();
            out(Event::Lost);
            return;
        }
        let r = new_ref.unwrap_or(line);
        // Keep what follows the sync's end.
        let keep = self.have.saturating_sub(r);
        self.buf.copy_within(r..r + keep, 0);
        self.have = keep;
    }
}

/// Samples at the receive rate for a time in nanoseconds.
pub fn ns_to_samples(ns: u64) -> usize {
    ((ns * u64::from(RX_RATE) + 500_000_000) / 1_000_000_000) as usize
}

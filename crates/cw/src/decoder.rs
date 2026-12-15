//! CW decoder: audio in, text out.
//!
//! 1. A Goertzel filter at the CW pitch over short blocks (about 4 ms)
//!    gives the tone's level.
//! 2. An adaptive threshold between the noise floor and the signal peak,
//!    with hysteresis and a one-block debounce, gives key down or up.
//! 3. Mark and gap lengths, measured in blocks, are sorted by running
//!    averages that follow the sender: dot and dah lengths (the split is
//!    their geometric mean). A gap under two dots joins elements; longer
//!    ends a character; longer than 1.7 character gaps (and at least five
//!    dots) ends a word. The character gap is the median of the last eight
//!    gaps of two dots or more (most of them are character gaps), which
//!    keeps Farnsworth spacing from reading as word gaps once it has been
//!    heard for a few characters.

use crate::morse::{text_of, Code};

pub struct Decoder {
    // Filter
    block: usize,
    coeff: f32,
    s1: f32,
    s2: f32,
    n: usize,
    block_s: f32,
    // Levels
    peak: f32,
    noise: f32,
    // Key state and timing (blocks)
    down: bool,
    pending: u32,   // blocks the candidate new state has lasted
    run: u32,       // blocks in the current state
    dit: f32,       // dot length
    dah: f32,       // dah length
    gaps: [f32; 8], // recent gaps of two dots or more, for the character gap
    n_gaps: usize,
    smooth: [f32; 3], // last levels, averaged against noise
    i_smooth: usize,
    blocks: u32,
    // Character being received
    code: Code,
    have_char: bool,
    sent_space: bool,
    printed_any: bool,
}

impl Decoder {
    /// A decoder for audio at `sample_rate` with the CW tone at `pitch_hz`.
    pub fn new(sample_rate: u32, pitch_hz: f32) -> Self {
        let block = ((sample_rate as f32) * 0.004) as usize;
        let block = block.max(8);
        let k = (block as f32 * pitch_hz / sample_rate as f32 + 0.5) as u32 as f32;
        let w = 2.0 * core::f32::consts::PI * k / block as f32;
        let block_s = block as f32 / sample_rate as f32;
        Decoder {
            block,
            coeff: 2.0 * libm::cosf(w),
            s1: 0.0,
            s2: 0.0,
            n: 0,
            block_s,
            peak: 0.0,
            noise: 0.0,
            down: false,
            pending: 0,
            run: 0,
            dit: 1.2 / 20.0 / block_s,
            dah: 3.0 * 1.2 / 20.0 / block_s,
            gaps: [0.0; 8],
            n_gaps: 0,
            smooth: [0.0; 3],
            i_smooth: 0,
            blocks: 0,
            code: Code { len: 0, bits: 0 },
            have_char: false,
            sent_space: true,
            printed_any: false,
        }
    }

    /// The sender's speed as the decoder judges it, WPM.
    pub fn wpm(&self) -> f32 {
        // From both clusters: (dot + dah) is four dits.
        1.2 / ((self.dit + self.dah) / 4.0 * self.block_s)
    }

    /// Feed audio; decoded text goes to `out`, a character at a time
    /// ('*' for a pattern not in the table, ' ' between words).
    pub fn push(&mut self, x: &[i16], out: &mut dyn FnMut(&str)) {
        for &s in x {
            let v = s as f32 + self.coeff * self.s1 - self.s2;
            self.s2 = self.s1;
            self.s1 = v;
            self.n += 1;
            if self.n == self.block {
                let p = self.s1 * self.s1 + self.s2 * self.s2 - self.coeff * self.s1 * self.s2;
                let mag = libm::sqrtf(p.max(0.0)) / self.block as f32;
                self.s1 = 0.0;
                self.s2 = 0.0;
                self.n = 0;
                self.level(mag, out);
            }
        }
    }

    fn level(&mut self, raw: f32, out: &mut dyn FnMut(&str)) {
        self.smooth[self.i_smooth] = raw;
        self.i_smooth = (self.i_smooth + 1) % self.smooth.len();
        let m = self.smooth.iter().sum::<f32>() / self.smooth.len() as f32;
        // Noise: the level while the key is up (fast for the first 100 ms).
        // Signal: the level while the key is down, with a fast attack when
        // a tone clearly above the noise starts, and a slow fade when idle.
        self.blocks = self.blocks.saturating_add(1);
        if self.blocks < 25 {
            self.noise += (m - self.noise) / self.blocks as f32;
        } else if !self.down && m < self.noise + 0.35 * (self.peak - self.noise).max(0.0) {
            // Only blocks that look like noise: missed tone mustn't raise
            // the floor (it would deafen the decoder).
            let rate = if m < self.noise { 0.05 } else { 0.01 };
            self.noise += (m - self.noise) * rate;
        }
        // Learn the tone level only from blocks that look like tone, so a
        // key stuck down in noise can't drag the signal level down to it.
        if self.down && m > self.noise + 0.5 * (self.peak - self.noise) {
            self.peak += (m - self.peak) * 0.05;
        } else {
            self.peak *= 0.9995;
        }
        if m > self.peak && m > 3.0 * self.noise {
            self.peak += (m - self.peak) * 0.5;
        }
        let span = self.peak - self.noise;
        let signal = self.peak > 2.5 * self.noise.max(1e-3);
        let on = signal && m > self.noise + 0.5 * span;
        let off = !signal || m < self.noise + 0.35 * span;
        let want = if self.down { !off } else { on };

        if want != self.down {
            self.pending += 1;
            if self.pending >= 2 {
                // The change happened `pending` blocks ago.
                let ended = self.run.saturating_sub(self.pending - 1).max(1);
                let was_down = self.down;
                self.down = want;
                self.run = self.pending;
                self.pending = 0;
                if was_down {
                    self.mark(ended);
                } else {
                    self.gap_ended(ended, out);
                }
            } else {
                self.run += 1;
            }
        } else {
            self.pending = 0;
            self.run += 1;
            if !self.down {
                self.gap_running(out);
            }
        }
    }

    fn mark(&mut self, len: u32) {
        let len = len as f32;
        if len < 0.3 * self.dit {
            return; // a click
        }
        let dah = len * len > self.dit * self.dah; // above the geometric mean
                                                   // Follow slowly when close, quickly when the speed has jumped. A
                                                   // speed change moves dots and dahs alike, so the other estimate is
                                                   // scaled by part of the same factor; the dot:dah ratio still adapts.
        let rate = |avg: f32| {
            if (len - avg).abs() > 0.4 * avg {
                0.6
            } else {
                0.25
            }
        };
        if dah {
            let old = self.dah;
            self.dah += (len - self.dah) * rate(self.dah);
            self.dit *= libm::sqrtf(self.dah / old);
        } else {
            let old = self.dit;
            self.dit += (len - self.dit) * rate(self.dit);
            self.dah *= libm::sqrtf(self.dit / old);
        }
        // Keep the two apart (a sender who only sent dots so far) and in range.
        let min = 1.2 / 60.0 / self.block_s;
        let max = 1.2 / 5.0 / self.block_s;
        self.dit = self.dit.clamp(min, max);
        self.dah = self.dah.clamp(2.0 * self.dit, 4.0 * self.dit);
        if self.code.len < 8 {
            if dah {
                self.code.bits |= 1 << self.code.len;
            }
            self.code.len += 1;
            self.have_char = true;
        }
        self.sent_space = false;
    }

    /// The character gap: the median of recent long gaps, or three dots
    /// until a few have been heard.
    fn char_gap(&self) -> f32 {
        if self.n_gaps < 3 {
            return 3.0 * self.dit;
        }
        let n = self.n_gaps.min(self.gaps.len());
        let mut v = [0.0f32; 8];
        v[..n].copy_from_slice(&self.gaps[..n]);
        v[..n].sort_unstable_by(|a, b| a.partial_cmp(b).unwrap_or(core::cmp::Ordering::Equal));
        v[(n - 1) / 2]
    }

    /// Gap ends a word: clearly longer than a character gap.
    fn is_word_gap(&self, g: f32) -> bool {
        g >= 5.0 * self.dit && g >= 1.7 * self.char_gap()
    }

    fn flush(&mut self, out: &mut dyn FnMut(&str)) {
        if self.have_char {
            out(text_of(self.code).unwrap_or("*"));
            self.printed_any = true;
        }
        self.code = Code { len: 0, bits: 0 };
        self.have_char = false;
    }

    /// Key up and still up: end the character, then the word, on time.
    fn gap_running(&mut self, out: &mut dyn FnMut(&str)) {
        let g = self.run as f32;
        if self.have_char && g >= 2.0 * self.dit {
            self.flush(out);
        }
        if !self.sent_space && self.printed_any && self.is_word_gap(g) {
            out(" ");
            self.sent_space = true;
        }
    }

    /// A gap ended (key down again): settle what it meant, and remember it
    /// for the character gap.
    fn gap_ended(&mut self, len: u32, out: &mut dyn FnMut(&str)) {
        let g = len as f32;
        if g >= 2.0 * self.dit {
            self.flush(out);
            if self.is_word_gap(g) && !self.sent_space && self.printed_any {
                out(" ");
                self.sent_space = true;
            }
            // Very long pauses (over 30 dots) say nothing about spacing.
            if g < 30.0 * self.dit {
                self.gaps[self.n_gaps % self.gaps.len()] = g;
                self.n_gaps += 1;
            }
        }
    }
}

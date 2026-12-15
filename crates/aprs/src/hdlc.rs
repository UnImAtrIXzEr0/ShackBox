//! HDLC receive: flag detection, bit unstuffing, byte assembly, FCS check.

use crate::crc::crc16_x25;

/// Longest frame accepted, FCS included.
pub const RX_MAX: usize = 340;
/// Shortest AX.25 frame: two addresses, control, FCS.
const RX_MIN: usize = 17;

pub struct Receiver {
    shreg: u8,
    ones: u8,
    in_frame: bool,
    acc: u8,
    nbits: u8,
    buf: [u8; RX_MAX],
    len: usize,
}

impl Receiver {
    pub const fn new() -> Self {
        Receiver {
            shreg: 0,
            ones: 0,
            in_frame: false,
            acc: 0,
            nbits: 0,
            buf: [0; RX_MAX],
            len: 0,
        }
    }

    pub fn reset(&mut self) {
        *self = Receiver::new();
    }

    /// The bytes of the last frame `push` reported (read before the next push).
    pub fn frame(&self) -> &[u8] {
        &self.buf
    }

    fn start(&mut self) {
        self.in_frame = true;
        self.acc = 0;
        self.nbits = 0;
        self.len = 0;
        self.ones = 0;
    }

    /// One data bit in (LSB first, after NRZI). Returns the length of a
    /// frame with a good FCS (FCS removed), found at its closing flag.
    pub fn push(&mut self, bit: u8) -> Option<usize> {
        self.shreg = (self.shreg >> 1) | (bit << 7);
        if self.shreg == 0x7E {
            // A frame ends byte-aligned; the flag's 0 and five 1s were taken
            // as data, so 6 bits are pending.
            let mut found = None;
            if self.in_frame && self.nbits == 6 && self.len >= RX_MIN {
                let n = self.len - 2;
                let fcs = u16::from_le_bytes([self.buf[n], self.buf[n + 1]]);
                if crc16_x25(&self.buf[..n]) == fcs {
                    found = Some(n);
                }
            }
            self.start();
            return found;
        }
        if !self.in_frame {
            return None;
        }
        if bit == 1 {
            self.ones += 1;
            if self.ones >= 7 {
                // Abort or idle line.
                self.in_frame = false;
                return None;
            }
            if self.ones == 6 {
                return None; // part of a flag, decided on the next bit
            }
        } else {
            if self.ones == 5 {
                self.ones = 0;
                return None; // stuffed zero
            }
            self.ones = 0;
        }
        self.acc = (self.acc >> 1) | (bit << 7);
        self.nbits += 1;
        if self.nbits == 8 {
            if self.len < RX_MAX {
                self.buf[self.len] = self.acc;
                self.len += 1;
            } else {
                self.in_frame = false;
            }
            self.nbits = 0;
        }
        None
    }
}

impl Default for Receiver {
    fn default() -> Self {
        Self::new()
    }
}

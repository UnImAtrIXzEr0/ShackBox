//! A personal packet BBS (mailbox) for Shackbox.
//!
//! One caller at a time, over an AX.25 connection (see the `ax25link`
//! crate). Commands: L list, R n read, S call [subject] send (end with
//! /EX), K n kill, B bye, H help. Callers see only mail to or from them;
//! the owner sees everything.
//!
//! - [`session`]: the command interpreter. Bytes in, bytes out; nothing
//!   about radios. Text from callers is cleaned to printable ASCII, so
//!   nothing a caller types can inject control codes into the screen or
//!   into what other callers are shown.
//! - [`store`]: where messages live. [`store::Store`] is the interface;
//!   [`store::MemStore`] is in RAM (tests); the SD card goes behind the
//!   same trait.
//! - [`policy`]: the band lock and the station ID timer. A BBS answers
//!   connections unattended, which is automatic control: the lock refuses
//!   to run it anywhere the operator has not allowed. The default allows
//!   only 6 m and up; HF is off until the operator adds ranges after
//!   reading the rules for their licence. Nothing here is legal advice and
//!   the rule text has not been checked by this code's author.
//!
//! `no_std`, no allocation.
#![cfg_attr(not(test), no_std)]

pub mod policy;
pub mod session;
pub mod store;

/// A fixed-capacity text field (printable ASCII only).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Text<const N: usize> {
    buf: [u8; N],
    len: usize,
}

impl<const N: usize> Text<N> {
    pub const fn new() -> Self {
        Text {
            buf: [0; N],
            len: 0,
        }
    }

    /// Replace the contents with the printable ASCII of `s`, cut to fit.
    pub fn set(&mut self, s: &[u8]) {
        self.len = 0;
        for &b in s {
            if self.len == N {
                break;
            }
            if (0x20..=0x7E).contains(&b) {
                self.buf[self.len] = b;
                self.len += 1;
            }
        }
    }

    pub fn push(&mut self, b: u8) -> bool {
        if self.len == N || !(0x20..=0x7E).contains(&b) {
            return false;
        }
        self.buf[self.len] = b;
        self.len += 1;
        true
    }

    /// Add a carriage return (the line end in message bodies; callers
    /// cannot send one through [`push`](Self::push) or [`set`](Self::set)).
    pub fn push_cr(&mut self) -> bool {
        if self.len == N {
            return false;
        }
        self.buf[self.len] = b'\r';
        self.len += 1;
        true
    }

    pub fn as_bytes(&self) -> &[u8] {
        &self.buf[..self.len]
    }

    pub fn len(&self) -> usize {
        self.len
    }

    pub fn is_empty(&self) -> bool {
        self.len == 0
    }
}

impl<const N: usize> Default for Text<N> {
    fn default() -> Self {
        Self::new()
    }
}

/// A callsign with optional SSID ("W1BAW-1"), upper case.
pub type Call = Text<9>;

/// `s` as a callsign: 3 to 6 letters and digits with at least one digit,
/// optional "-N" with N 0..=15. Upper-cased.
pub fn parse_call(s: &[u8]) -> Option<Call> {
    let (base, ssid) = match s.iter().position(|&b| b == b'-') {
        Some(i) => (&s[..i], Some(&s[i + 1..])),
        None => (s, None),
    };
    if !(3..=6).contains(&base.len()) || !base.iter().all(|b| b.is_ascii_alphanumeric()) {
        return None;
    }
    if !base.iter().any(|b| b.is_ascii_digit()) {
        return None;
    }
    let mut c = Call::new();
    for &b in base {
        c.push(b.to_ascii_uppercase());
    }
    if let Some(n) = ssid {
        if n.is_empty() || n.len() > 2 || !n.iter().all(|b| b.is_ascii_digit()) {
            return None;
        }
        let v = n.iter().fold(0u32, |a, &b| a * 10 + (b - b'0') as u32);
        if v > 15 {
            return None;
        }
        c.push(b'-');
        for &b in n {
            c.push(b);
        }
    }
    Some(c)
}

/// The call without its SSID: mail is for a person, not an SSID.
pub fn base_call(c: &Call) -> &[u8] {
    let b = c.as_bytes();
    match b.iter().position(|&x| x == b'-') {
        Some(i) => &b[..i],
        None => b,
    }
}

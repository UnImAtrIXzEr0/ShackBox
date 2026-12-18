//! B2F protocol lines: SID, proposals and their checksum, proposal
//! answers. From the FBB forwarding protocol description (F6FBB) and the
//! B2 extension as Winlink publishes it (winlink.org/B2F) and wl2k-go
//! implements it (docs/PROVENANCE.md).

use crate::message::{parse_u32, MID_LEN};
use crate::store::Answer;

/// Proposals in one block (FBB's limit).
pub const MAX_PROPS: usize = 5;

/// Our SID feature letters: B2 forwarding, FBB basic, hierarchical
/// addresses, message IDs, BIDs (`$` last).
pub const SID_FLAGS: &[u8] = b"B2FHM$";

/// Does a `[name-version-flags]` line offer B2F? Needs `B2` and `F` in
/// the last field.
pub fn sid_has_b2f(line: &[u8]) -> bool {
    let Some(inner) = line.strip_prefix(b"[").and_then(|l| l.strip_suffix(b"]")) else {
        return false;
    };
    let Some(dash) = inner.iter().rposition(|&c| c == b'-') else {
        return false;
    };
    let flags = inner.get(dash + 1..).unwrap_or(&[]);
    let up = |c: &u8| c.to_ascii_uppercase();
    let has_f = flags.iter().map(up).any(|c| c == b'F');
    let has_b2 = flags
        .windows(2)
        .any(|w| w.iter().map(up).eq(b"B2".iter().copied()));
    has_f && has_b2
}

pub fn is_sid(line: &[u8]) -> bool {
    line.first() == Some(&b'[') && line.last() == Some(&b']')
}

/// Checksum running over proposal lines: the sum of every byte of each
/// line and its CR; sent as the two's complement in two hex digits.
#[derive(Clone, Copy, Debug, Default)]
pub struct PropSum(u32);

impl PropSum {
    pub const fn new() -> PropSum {
        PropSum(0)
    }

    pub fn add_line(&mut self, line: &[u8]) {
        for &c in line {
            self.0 = self.0.wrapping_add(c as u32);
        }
        self.0 = self.0.wrapping_add(b'\r' as u32);
    }

    pub fn value(&self) -> u8 {
        (self.0 as u8).wrapping_neg()
    }
}

/// A parsed `F?` proposal line.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Proposal {
    /// `C` (B2 compressed message) is the only kind we take; others are
    /// deferred.
    pub code: u8,
    pub mid: [u8; MID_LEN],
    pub mid_len: u8,
    pub size: u32,
    pub csize: u32,
}

impl Proposal {
    pub fn mid(&self) -> &[u8] {
        self.mid.get(..self.mid_len as usize).unwrap_or(&[])
    }
}

/// Parse `FC EM <mid> <size> <csize> <extra>`; `FA`/`FB`/`FD` lines give
/// a proposal with their code and no sizes (to be deferred).
pub fn parse_proposal(line: &[u8]) -> Option<Proposal> {
    let code = *line.get(1)?;
    if line.first() != Some(&b'F') || !matches!(code, b'A' | b'B' | b'C' | b'D') {
        return None;
    }
    let mut p = Proposal {
        code,
        mid: [0; MID_LEN],
        mid_len: 0,
        size: 0,
        csize: 0,
    };
    let mut parts = line
        .get(3..)?
        .split(|&c| c == b' ')
        .filter(|s| !s.is_empty());
    let kind = parts.next()?;
    let mid = parts.next()?;
    if mid.len() > MID_LEN || mid.is_empty() {
        return None;
    }
    p.mid[..mid.len()].copy_from_slice(mid);
    p.mid_len = mid.len() as u8;
    if code != b'C' && code != b'D' {
        return Some(p);
    }
    if kind != b"EM" && kind != b"CM" {
        return None;
    }
    p.size = parse_u32(parts.next()?)?;
    p.csize = parse_u32(parts.next()?)?;
    Some(p)
}

/// Write `FC EM <mid> <size> <csize> 0` into `out`; returns its length.
pub fn write_proposal(out: &mut [u8], mid: &[u8], size: u32, csize: u32) -> usize {
    let mut w = Cursor { out, pos: 0 };
    w.put(b"FC EM ");
    w.put(mid);
    w.put(b" ");
    w.num(size);
    w.put(b" ");
    w.num(csize);
    w.put(b" 0");
    w.pos
}

pub(crate) struct Cursor<'a> {
    pub out: &'a mut [u8],
    pub pos: usize,
}

impl Cursor<'_> {
    pub fn put(&mut self, s: &[u8]) {
        for &c in s {
            if let Some(o) = self.out.get_mut(self.pos) {
                *o = c;
            }
            self.pos += 1;
        }
    }

    pub fn num(&mut self, v: u32) {
        let mut tmp = [0u8; 10];
        let mut n = 0;
        let mut v = v;
        loop {
            if let Some(t) = tmp.get_mut(n) {
                *t = b'0' + (v % 10) as u8;
            }
            n += 1;
            v /= 10;
            if v == 0 {
                break;
            }
        }
        for k in (0..n).rev() {
            let c = tmp.get(k).copied().unwrap_or(b'0');
            self.put(&[c]);
        }
    }

    pub fn hex2(&mut self, v: u8) {
        const H: &[u8; 16] = b"0123456789ABCDEF";
        let hi = H.get((v >> 4) as usize).copied().unwrap_or(b'0');
        let lo = H.get((v & 15) as usize).copied().unwrap_or(b'0');
        self.put(&[hi, lo]);
    }
}

/// Parse the answers of an `FS` line (after `FS `) into `out`; returns
/// how many. `+ Y`, `- N R`, `= L H`, `! A` with a decimal offset.
pub fn parse_answers(s: &[u8], out: &mut [Answer; MAX_PROPS]) -> Option<usize> {
    let mut n = 0;
    let mut i = 0;
    while let Some(&c) = s.get(i) {
        i += 1;
        let a = match c.to_ascii_uppercase() {
            b'+' | b'Y' => Answer::Accept,
            b'-' | b'N' | b'R' => Answer::Reject,
            b'=' | b'L' | b'H' => Answer::Defer,
            b'!' | b'A' => {
                let start = i;
                while s.get(i).is_some_and(u8::is_ascii_digit) {
                    i += 1;
                }
                let off = parse_u32(s.get(start..i)?)?;
                if off > 999_999 {
                    return None;
                }
                Answer::Resume(off)
            }
            b' ' | b'\r' => continue,
            _ => return None,
        };
        *out.get_mut(n)? = a;
        n += 1;
    }
    Some(n)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn sids() {
        assert!(sid_has_b2f(b"[WL2K-5.0-B2FWIHJM$]"));
        assert!(sid_has_b2f(b"[Pat-0.15.1-B2FHM$]"));
        assert!(!sid_has_b2f(b"[FBB-7.00-AB1FHMX$]"));
        assert!(!sid_has_b2f(b"[FBB-5.11-FHM$]"));
        assert!(!sid_has_b2f(b"WL2K-5.0-B2FWIHJM$"));
    }

    #[test]
    fn proposal_round_trip() {
        let mut buf = [0u8; 64];
        let n = write_proposal(&mut buf, b"TJKYEIMMHSRB", 527, 123);
        assert_eq!(&buf[..n], b"FC EM TJKYEIMMHSRB 527 123 0");
        let p = parse_proposal(&buf[..n]).unwrap();
        assert_eq!(
            (p.mid(), p.size, p.csize, p.code),
            (&b"TJKYEIMMHSRB"[..], 527, 123, b'C')
        );
        assert!(parse_proposal(b"FC EM TOOLONGMIDXYZ 1 2 0").is_none());
        assert!(parse_proposal(b"FC XX ABC 1 2 0").is_none());
        assert!(parse_proposal(b"FC EM ABC 1").is_none());
        assert_eq!(
            parse_proposal(b"FA P N0CALL X Y 123_N0CALL 345").map(|p| p.code),
            Some(b'A')
        );
    }

    #[test]
    fn checksum_matches_hand_sum() {
        // sum of the bytes plus CR, negated, low byte
        let line = b"FC EM ABC 10 20 0";
        let mut s = PropSum::default();
        s.add_line(line);
        let sum: u32 = line.iter().map(|&c| c as u32).sum::<u32>() + 13;
        assert_eq!(s.value() as u32, (256 - sum % 256) % 256);
        assert_eq!(s.value().wrapping_add(sum as u8), 0);
    }

    #[test]
    fn answers() {
        let mut a = [Answer::Defer; MAX_PROPS];
        assert_eq!(parse_answers(b"+-=", &mut a), Some(3));
        assert_eq!(&a[..3], &[Answer::Accept, Answer::Reject, Answer::Defer]);
        // the FBB description's example: YLA3350RH
        assert_eq!(parse_answers(b"YLA3350RH", &mut a), Some(5));
        assert_eq!(
            a,
            [
                Answer::Accept,
                Answer::Defer,
                Answer::Resume(3350),
                Answer::Reject,
                Answer::Defer
            ]
        );
        assert_eq!(parse_answers(b"+L!3350RH", &mut a), Some(5));
        assert_eq!(a[2], Answer::Resume(3350));
        assert_eq!(parse_answers(b"++++++", &mut a), None);
        assert_eq!(parse_answers(b"+?", &mut a), None);
        assert_eq!(parse_answers(b"!", &mut a), None);
        assert_eq!(parse_answers(b"!1000000", &mut a), None);
    }
}

//! Callsigns: checking one, and working out which part of it says where
//! the station is.
//!
//! - `W1XYZ`: the call itself.
//! - `W1XYZ/P`, `/M`, `/QRP`, `/A`, `/B`, `/LH`, `/R`: the suffix says how,
//!   not where; it is dropped.
//! - `W1XYZ/MM`, `/AM`: maritime or aeronautical mobile; no DXCC entity.
//! - `VE3/W1XYZ`, `W1XYZ/KH6`: the shorter part is the prefix of the place
//!   (on equal length, the first part).
//! - `W1XYZ/6`: the call area digit changes (`W6`).

/// Longest call accepted (ADIF allows longer, but no real portable call is).
pub const MAX: usize = 20;

/// Why a call was refused.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum CallError {
    /// Empty, too short or too long.
    Length,
    /// Something other than letters, digits and `/`, or a misplaced `/`.
    Chars,
    /// The home call has no digit or no letter, or there are too many parts.
    Shape,
}

/// A call taken apart. All text is upper case.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Call {
    full: [u8; MAX],
    full_len: usize,
    base: [u8; MAX],
    base_len: usize,
    place: [u8; MAX],
    place_len: usize,
    /// Maritime (`/MM`) or aeronautical (`/AM`) mobile: no entity.
    pub maritime: bool,
}

const MODIFIERS: [&[u8]; 8] = [b"P", b"M", b"A", b"B", b"QRP", b"QRPP", b"LH", b"R"];

fn has_digit(s: &[u8]) -> bool {
    s.iter().any(u8::is_ascii_digit)
}

fn has_letter(s: &[u8]) -> bool {
    s.iter().any(u8::is_ascii_alphabetic)
}

/// The prefix part of a home call: up to and including its last digit
/// before the letters that end it ("W1" of "W1XYZ", "3DA0" of "3DA0XY").
pub fn prefix_of(call: &[u8]) -> &[u8] {
    let end = call
        .iter()
        .rposition(u8::is_ascii_digit)
        .map_or(call.len(), |i| i + 1);
    call.get(..end).unwrap_or(call)
}

impl Call {
    /// Check and take apart a call (any case).
    pub fn parse(s: &[u8]) -> Result<Call, CallError> {
        if s.len() < 3 || s.len() > MAX {
            return Err(CallError::Length);
        }
        let mut c = Call {
            full: [0; MAX],
            full_len: s.len(),
            base: [0; MAX],
            base_len: 0,
            place: [0; MAX],
            place_len: 0,
            maritime: false,
        };
        for (d, &b) in c.full.iter_mut().zip(s) {
            if !(b.is_ascii_alphanumeric() || b == b'/') {
                return Err(CallError::Chars);
            }
            *d = b.to_ascii_uppercase();
        }
        let full = c.full;
        let full = full.get(..c.full_len).unwrap_or(&[]);
        if full.first() == Some(&b'/')
            || full.last() == Some(&b'/')
            || full.windows(2).any(|w| w == b"//")
        {
            return Err(CallError::Chars);
        }
        // The parts that say where: drop the "how" suffixes.
        let mut parts: [&[u8]; 3] = [&[]; 3];
        let mut n = 0;
        for p in full.split(|&b| b == b'/') {
            if p == b"MM" || p == b"AM" {
                c.maritime = true;
                continue;
            }
            if MODIFIERS.contains(&p) {
                continue;
            }
            let Some(slot) = parts.get_mut(n) else {
                return Err(CallError::Shape);
            };
            *slot = p;
            n += 1;
        }
        let (base, place): (&[u8], PlaceKind) = match n {
            1 => (parts[0], PlaceKind::Own),
            2 => {
                let (a, b) = (parts[0], parts[1]);
                if b.len() == 1 && has_digit(b) {
                    (a, PlaceKind::Digit(b[0]))
                } else if a.len() == 1 && has_digit(a) {
                    (b, PlaceKind::Digit(a[0]))
                } else if b.len() < a.len() {
                    (a, PlaceKind::Other(b))
                } else {
                    (b, PlaceKind::Other(a))
                }
            }
            _ => return Err(CallError::Shape),
        };
        if !(has_digit(base) && has_letter(base)) {
            return Err(CallError::Shape);
        }
        c.base_len = base.len();
        for (d, &b) in c.base.iter_mut().zip(base) {
            *d = b;
        }
        let mut place_buf = [0u8; MAX];
        let place_len;
        match place {
            PlaceKind::Own => {
                place_len = base.len();
                for (d, &b) in place_buf.iter_mut().zip(base) {
                    *d = b;
                }
            }
            PlaceKind::Digit(dg) => {
                let p = prefix_of(base);
                place_len = p.len();
                for (d, &b) in place_buf.iter_mut().zip(p) {
                    *d = b;
                }
                if let Some(last) = place_len.checked_sub(1).and_then(|i| place_buf.get_mut(i)) {
                    *last = dg;
                }
            }
            PlaceKind::Other(p) => {
                if !has_letter(p) && p.len() > 1 {
                    return Err(CallError::Shape);
                }
                place_len = p.len();
                for (d, &b) in place_buf.iter_mut().zip(p) {
                    *d = b;
                }
            }
        }
        c.place = place_buf;
        c.place_len = place_len;
        Ok(c)
    }

    /// The whole call as given, upper case.
    pub fn full(&self) -> &[u8] {
        self.full.get(..self.full_len).unwrap_or(&[])
    }

    /// The home call ("W1XYZ" of "VE3/W1XYZ/P").
    pub fn base(&self) -> &[u8] {
        self.base.get(..self.base_len).unwrap_or(&[])
    }

    /// The text a prefix table is searched with: the home call, or the
    /// prefix of the place it is operated from ("VE3", "KH6", "W6").
    pub fn place(&self) -> &[u8] {
        self.place.get(..self.place_len).unwrap_or(&[])
    }
}

enum PlaceKind<'a> {
    Own,
    Digit(u8),
    Other(&'a [u8]),
}

//! ITA2 Baudot (the five-bit teleprinter code, US variant for the figures).
//!
//! Two tables, letters and figures, selected by the shift codes LTRS and
//! FIGS. A few codes (space, carriage return, line feed) are the same in
//! both. The code values are the standard ones; `RYRYRY`, the classic test
//! pattern, is `01010 10101` alternating.

/// Shift to letters.
pub const LTRS: u8 = 0x1F;
/// Shift to figures.
pub const FIGS: u8 = 0x1B;

const BEL: u8 = 0x07;

/// Letters shift, indexed by code. 0 is "nothing printable".
const LETTERS: [u8; 32] = [
    0, b'E', b'\n', b'A', b' ', b'S', b'I', b'U', b'\r', b'D', b'R', b'J', b'N', b'F', b'C', b'K',
    b'T', b'Z', b'L', b'W', b'H', b'Y', b'P', b'Q', b'O', b'B', b'G', 0, b'M', b'X', b'V', 0,
];

/// Figures shift (US teleprinter): `$` for the old WRU, `BEL` on J.
const FIGURES: [u8; 32] = [
    0, b'3', b'\n', b'-', b' ', b'\'', b'8', b'7', b'\r', b'$', b'4', BEL, b',', b'!', b':', b'(',
    b'5', b'"', b')', b'2', b'#', b'6', b'0', b'1', b'9', b'?', b'&', 0, b'.', b'/', b';', 0,
];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Shift {
    Letters,
    Figures,
}

/// The character a code stands for in `shift`, or 0 if it prints nothing
/// (NUL and the two shift codes).
pub fn decode(code: u8, shift: Shift) -> u8 {
    let t = match shift {
        Shift::Letters => &LETTERS,
        Shift::Figures => &FIGURES,
    };
    t[(code & 0x1F) as usize]
}

/// The code for `c` and the shift it needs (`None` when it is the same in
/// both: space, CR, LF). Lower case is sent as upper case. `None` outright
/// if Baudot has no such character.
pub fn encode(c: u8) -> Option<(u8, Option<Shift>)> {
    let c = c.to_ascii_uppercase();
    if c == 0 {
        return None;
    }
    let l = LETTERS.iter().position(|&x| x == c);
    let f = FIGURES.iter().position(|&x| x == c);
    match (l, f) {
        (Some(a), Some(b)) if a == b => Some((a as u8, None)),
        (Some(a), _) => Some((a as u8, Some(Shift::Letters))),
        (None, Some(b)) => Some((b as u8, Some(Shift::Figures))),
        (None, None) => None,
    }
}

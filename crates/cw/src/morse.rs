//! The Morse code (ITU-R M.1677-1 plus common punctuation and prosigns).
//!
//! A code is stored as its length and a bit pattern, first element in bit 0,
//! 1 = dah.

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub struct Code {
    pub len: u8,
    pub bits: u8,
}

impl Code {
    /// From ".-" text.
    pub const fn from_str(s: &str) -> Code {
        let b = s.as_bytes();
        let mut bits = 0u8;
        let mut i = 0;
        while i < b.len() {
            if b[i] == b'-' {
                bits |= 1 << i;
            }
            i += 1;
        }
        Code {
            len: b.len() as u8,
            bits,
        }
    }

    /// Element `i`: true = dah.
    pub fn dah(&self, i: u8) -> bool {
        self.bits >> i & 1 == 1
    }
}

/// Characters and their codes. Prosigns are written in angle brackets.
pub const TABLE: &[(&str, &str)] = &[
    ("A", ".-"),
    ("B", "-..."),
    ("C", "-.-."),
    ("D", "-.."),
    ("E", "."),
    ("F", "..-."),
    ("G", "--."),
    ("H", "...."),
    ("I", ".."),
    ("J", ".---"),
    ("K", "-.-"),
    ("L", ".-.."),
    ("M", "--"),
    ("N", "-."),
    ("O", "---"),
    ("P", ".--."),
    ("Q", "--.-"),
    ("R", ".-."),
    ("S", "..."),
    ("T", "-"),
    ("U", "..-"),
    ("V", "...-"),
    ("W", ".--"),
    ("X", "-..-"),
    ("Y", "-.--"),
    ("Z", "--.."),
    ("0", "-----"),
    ("1", ".----"),
    ("2", "..---"),
    ("3", "...--"),
    ("4", "....-"),
    ("5", "....."),
    ("6", "-...."),
    ("7", "--..."),
    ("8", "---.."),
    ("9", "----."),
    (".", ".-.-.-"),
    (",", "--..--"),
    ("?", "..--.."),
    ("/", "-..-."),
    ("=", "-...-"),
    ("+", ".-.-."),
    ("-", "-....-"),
    ("'", ".----."),
    ("\"", ".-..-."),
    (":", "---..."),
    ("@", ".--.-."),
    ("(", "-.--."),
    (")", "-.--.-"),
    ("!", "-.-.--"),
    ("&", ".-..."),
    // Prosigns. Some share a pattern with a character above (AR = +,
    // BT = =, KN = (); the decoder prints the character, the keyer sends
    // either spelling.
    ("<AR>", ".-.-."),
    ("<SK>", "...-.-"),
    ("<BT>", "-...-"),
    ("<KN>", "-.--."),
    ("<BK>", "-...-.-"),
    ("<AS>", ".-..."),
    ("<SOS>", "...---..."),
];

/// The code for one character (case-insensitive), or None.
pub fn code_of(c: char) -> Option<Code> {
    let up = c.to_ascii_uppercase();
    TABLE.iter().find_map(|&(t, p)| {
        let mut chars = t.chars();
        (chars.next() == Some(up) && chars.next().is_none()).then(|| Code::from_str(p))
    })
}

/// The code for a prosign name like "AR" (without brackets), or None.
pub fn prosign(name: &str) -> Option<Code> {
    TABLE.iter().find_map(|&(t, p)| {
        let inner = t.strip_prefix('<')?.strip_suffix('>')?;
        inner.eq_ignore_ascii_case(name).then(|| Code::from_str(p))
    })
}

/// The text for a received code: the first table entry with that pattern
/// (a character before a prosign), or None.
pub fn text_of(code: Code) -> Option<&'static str> {
    TABLE
        .iter()
        .find_map(|&(t, p)| (Code::from_str(p) == code).then_some(t))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn table_round_trip() {
        for c in "ABCXYZ0189.,?/".chars() {
            let code = code_of(c).unwrap();
            assert_eq!(text_of(code).unwrap().chars().next(), Some(c));
        }
        assert_eq!(code_of('a'), code_of('A'));
        assert_eq!(prosign("sk"), Some(Code::from_str("...-.-")));
        assert_eq!(text_of(Code::from_str("...-.-")), Some("<SK>"));
        assert!(code_of('#').is_none());
    }

    #[test]
    fn no_duplicate_characters() {
        for (i, (a, _)) in TABLE.iter().enumerate() {
            for (b, _) in &TABLE[i + 1..] {
                assert_ne!(a, b);
            }
        }
    }
}

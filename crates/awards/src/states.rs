//! The 50 US states for WAS, by their two-letter postal codes (the codes
//! ADIF's `STATE` field uses for the United States, Alaska and Hawaii).

/// ADIF DXCC entity codes whose `STATE` is a US state: Alaska, Hawaii,
/// the United States.
pub const US_ENTITIES: [u16; 3] = [6, 110, 291];

/// The 50 states, alphabetical by code.
pub const CODES: [&str; 50] = [
    "AK", "AL", "AR", "AZ", "CA", "CO", "CT", "DE", "FL", "GA", "HI", "IA", "ID", "IL", "IN", "KS",
    "KY", "LA", "MA", "MD", "ME", "MI", "MN", "MO", "MS", "MT", "NC", "ND", "NE", "NH", "NJ", "NM",
    "NV", "NY", "OH", "OK", "OR", "PA", "RI", "SC", "SD", "TN", "TX", "UT", "VA", "VT", "WA", "WI",
    "WV", "WY",
];

/// The index of a state code (any case), or `None` (DC, territories,
/// anything else).
pub fn index(code: &[u8]) -> Option<usize> {
    CODES
        .iter()
        .position(|c| code.eq_ignore_ascii_case(c.as_bytes()))
}

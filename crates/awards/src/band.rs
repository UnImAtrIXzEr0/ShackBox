//! Band slots for the awards: the ADIF band names, plus satellite.
//!
//! A contact's band comes from its `BAND` (or its frequency through
//! [`logbook::band`]); a contact through a satellite counts on the
//! satellite slot instead, as the ARRL's satellite endorsements do.

use crate::AwardQso;

/// ADIF band names, longest wavelength first, then the satellite slot.
pub const NAMES: [&str; 22] = [
    "2190M", "630M", "160M", "80M", "60M", "40M", "30M", "20M", "17M", "15M", "12M", "10M", "6M",
    "4M", "2M", "1.25M", "70CM", "33CM", "23CM", "13CM", "9CM", "SAT",
];

/// Number of band slots.
pub const COUNT: usize = NAMES.len();
/// The satellite slot.
pub const SAT: usize = COUNT - 1;
/// First slot that counts for VUCC (6 m).
pub const VUCC_FIRST: usize = 12;

/// The slot of an ADIF band name (any case).
pub fn index(name: &[u8]) -> Option<usize> {
    NAMES
        .iter()
        .position(|n| name.eq_ignore_ascii_case(n.as_bytes()))
}

/// The slot a contact counts on: satellite, or its band.
pub fn of(q: &AwardQso) -> Option<usize> {
    if q.satellite() {
        return Some(SAT);
    }
    index(q.base.band.as_bytes()).or_else(|| index(logbook::band::name(q.base.freq_hz).as_bytes()))
}

/// Does this slot count for VUCC (6 m and up, or satellite)?
pub fn vucc(slot: usize) -> bool {
    (VUCC_FIRST..COUNT).contains(&slot)
}

/// Grids needed for the first VUCC certificate on a slot (ARRL VUCC rules,
/// March 2023): 100 on 6 m, 2 m and satellite, 50 on 1.25 m and 70 cm, 25
/// on 33 and 23 cm, 10 on 13 cm, 5 above. 0 where VUCC has no award (4 m
/// is not a US band).
pub fn vucc_goal(slot: usize) -> u32 {
    match NAMES.get(slot).copied() {
        Some("6M" | "2M" | "SAT") => 100,
        Some("1.25M" | "70CM") => 50,
        Some("33CM" | "23CM") => 25,
        Some("13CM") => 10,
        Some("9CM") => 5,
        _ => 0,
    }
}

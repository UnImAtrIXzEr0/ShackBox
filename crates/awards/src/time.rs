//! Whole-minute times from ADIF dates and times, for matching contacts.

/// Days since 1970-01-01 of a proleptic Gregorian date (the usual
/// era-based civil-to-days calculation).
pub fn days(y: i32, m: u32, d: u32) -> i32 {
    let y = if m <= 2 { y - 1 } else { y };
    let era = y.div_euclid(400);
    let yoe = y - era * 400;
    let mp = (m as i32 + 9) % 12;
    let doy = (153 * mp + 2) / 5 + d as i32 - 1;
    let doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    era * 146_097 + doe - 719_468
}

/// Minutes since 1970 from YYYYMMDD and HHMMSS (seconds dropped).
pub fn minutes(date: u32, time: u32) -> i64 {
    let (y, m, d) = ((date / 10_000) as i32, date / 100 % 100, date % 100);
    let day = days(y, m.clamp(1, 12), d.max(1)) as i64;
    day * 1440 + (time / 10_000) as i64 * 60 + (time / 100 % 100) as i64
}

//! What a finished (or partial) sweep says about the antenna.

use crate::sweep::Plan;

/// The lowest SWR and how wide the antenna stays under 2:1 and 1.5:1.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Summary {
    /// Index of the lowest reading (the first if several).
    pub min_index: usize,
    pub min_hz: u32,
    pub min_swr_x10: u16,
    /// Width in Hz of the stretch around the minimum at or under 2.0:1;
    /// 0 if the minimum itself is over 2.0.
    pub bw_2_hz: u32,
    /// Same at 1.5:1.
    pub bw_15_hz: u32,
    /// The 2:1 stretch runs off an end of the sweep: the real width is
    /// larger.
    pub bw_2_clipped: bool,
    pub bw_15_clipped: bool,
}

fn crossing(plan: &Plan, swr: &[u16], inside: usize, outside: usize, limit: u16) -> u32 {
    // Linear interpolation of the limit between an inside and an outside point.
    let (fa, fb) = (plan.freq_hz(inside) as i64, plan.freq_hz(outside) as i64);
    let (sa, sb) = (swr[inside] as i64, swr[outside] as i64);
    if sb == sa {
        return fa as u32;
    }
    (fa + (fb - fa) * (limit as i64 - sa) / (sb - sa)) as u32
}

/// Width of the stretch around `at` where the readings are at or under
/// `limit` (tenths), and whether it reached an end of the data.
fn width(plan: &Plan, swr: &[u16], at: usize, limit: u16) -> (u32, bool) {
    if swr[at] > limit {
        return (0, false);
    }
    let mut lo = at;
    while lo > 0 && swr[lo - 1] <= limit {
        lo -= 1;
    }
    let mut hi = at;
    while hi + 1 < swr.len() && swr[hi + 1] <= limit {
        hi += 1;
    }
    let clipped = lo == 0 || hi + 1 == swr.len();
    let low_hz = if lo == 0 {
        plan.freq_hz(0)
    } else {
        crossing(plan, swr, lo, lo - 1, limit)
    };
    let high_hz = if hi + 1 == swr.len() {
        plan.freq_hz(hi)
    } else {
        crossing(plan, swr, hi, hi + 1, limit)
    };
    (high_hz - low_hz, clipped)
}

/// Summarise readings taken at the points of `plan` (the first
/// `swr.len()` of them). `None` for no readings.
pub fn summarize(plan: &Plan, swr: &[u16]) -> Option<Summary> {
    let (min_index, &min_swr_x10) = swr.iter().enumerate().min_by_key(|&(i, &s)| (s, i))?;
    let (bw_2_hz, bw_2_clipped) = width(plan, swr, min_index, 20);
    let (bw_15_hz, bw_15_clipped) = width(plan, swr, min_index, 15);
    Some(Summary {
        min_index,
        min_hz: plan.freq_hz(min_index),
        min_swr_x10,
        bw_2_hz,
        bw_15_hz,
        bw_2_clipped,
        bw_15_clipped,
    })
}

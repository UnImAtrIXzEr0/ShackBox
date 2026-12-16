//! C interface for SmartBeaconing (see `include/open705_smartbeacon.h`):
//! when a moving station should send its next position. Integers only.

use aprs::smartbeacon::{Params, SmartBeacon};
use core::cell::UnsafeCell;
use core::ffi::c_int;

struct Global(UnsafeCell<SmartBeacon>);
// One task only.
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(SmartBeacon::new(Params::CAR)));

fn st() -> &'static mut SmartBeacon {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *G.0.get() }
}

/// Set the tuning: speeds in km/h, times in seconds, angles in degrees.
/// Needs fast_speed > slow_speed > 0, 0 < fast_rate <= slow_rate. 0, or -1
/// (nothing changes).
#[no_mangle]
pub extern "C" fn o705_sb_set_params(
    fast_speed: c_int,
    fast_rate_s: c_int,
    slow_speed: c_int,
    slow_rate_s: c_int,
    min_turn_time_s: c_int,
    min_turn_angle: c_int,
    turn_slope: c_int,
) -> c_int {
    if slow_speed <= 0
        || fast_speed <= slow_speed
        || fast_rate_s <= 0
        || fast_rate_s > slow_rate_s
        || min_turn_time_s < 0
        || !(1..=180).contains(&min_turn_angle)
        || turn_slope < 0
    {
        return -1;
    }
    st().params = Params {
        fast_speed: fast_speed as f32,
        fast_rate: fast_rate_s as f32,
        slow_speed: slow_speed as f32,
        slow_rate: slow_rate_s as f32,
        min_turn_time: min_turn_time_s as f32,
        min_turn_angle: min_turn_angle as f32,
        turn_slope: turn_slope as f32,
    };
    0
}

/// A GPS fix: `now_s` any steady clock in seconds, `speed_kmh_x10` the
/// speed in tenths of km/h, `heading_deg` 0..359. Returns 1 to send a
/// position now (it is recorded as sent), else 0.
#[no_mangle]
pub extern "C" fn o705_sb_update(now_s: u32, speed_kmh_x10: c_int, heading_deg: c_int) -> c_int {
    st().update(
        now_s,
        speed_kmh_x10.max(0) as f32 / 10.0,
        heading_deg.rem_euclid(360) as f32,
    ) as c_int
}

/// Forget the last beacon: the next fix beacons at once.
#[no_mangle]
pub extern "C" fn o705_sb_reset() {
    st().reset();
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parameters_are_checked_and_updates_follow_them() {
        o705_sb_reset();
        assert_eq!(o705_sb_set_params(60, 60, 5, 600, 15, 28, 255), 0);
        assert_eq!(o705_sb_set_params(5, 60, 60, 600, 15, 28, 255), -1);
        assert_eq!(o705_sb_set_params(60, 700, 5, 600, 15, 28, 255), -1);
        assert_eq!(o705_sb_update(0, 0, 0), 1);
        assert_eq!(o705_sb_update(100, 0, 0), 0);
        assert_eq!(o705_sb_update(600, 0, 0), 1, "parked: the slow rate, 600 s");
        // Fast: every 60 s, and a heading of -90 counts as 270.
        assert_eq!(o705_sb_update(660, 900, 90), 1);
        assert_eq!(o705_sb_update(690, 900, -270), 0);
        assert_eq!(o705_sb_update(720, 900, 90), 1);
    }
}

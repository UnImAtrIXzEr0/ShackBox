//! SmartBeaconing: when a moving station should send its next position.
//!
//! Beacon often when going fast, rarely when slow or parked, and at once
//! on a corner. The rule is the one HamHUD published: between a slow and a
//! fast speed the interval scales with speed, and a turn sharper than
//! `min_turn_angle + turn_slope / speed` (degrees, speed in km/h) triggers
//! a beacon if `min_turn_time` has passed.

/// The tuning knobs. Speeds in km/h, times in seconds, angles in degrees.
#[derive(Clone, Copy, Debug, PartialEq)]
pub struct Params {
    pub fast_speed: f32,
    pub fast_rate: f32,
    pub slow_speed: f32,
    pub slow_rate: f32,
    pub min_turn_time: f32,
    pub min_turn_angle: f32,
    pub turn_slope: f32,
}

impl Params {
    /// Common starting values for a car.
    pub const CAR: Params = Params {
        fast_speed: 90.0,
        fast_rate: 60.0,
        slow_speed: 5.0,
        slow_rate: 1800.0,
        min_turn_time: 15.0,
        min_turn_angle: 28.0,
        turn_slope: 255.0,
    };

    /// Seconds between beacons at `speed` km/h on a straight road.
    pub fn interval(&self, speed: f32) -> f32 {
        if speed <= self.slow_speed {
            self.slow_rate
        } else if speed >= self.fast_speed {
            self.fast_rate
        } else {
            self.fast_rate * self.fast_speed / speed
        }
        .min(self.slow_rate)
    }
}

impl Default for Params {
    fn default() -> Self {
        Params::CAR
    }
}

/// Decides when to beacon. Feed it each GPS fix.
#[derive(Clone, Copy, Debug)]
pub struct SmartBeacon {
    pub params: Params,
    last_time: u32,
    last_heading: f32,
    have_last: bool,
}

impl SmartBeacon {
    pub const fn new(params: Params) -> Self {
        SmartBeacon {
            params,
            last_time: 0,
            last_heading: 0.0,
            have_last: false,
        }
    }

    /// Forget the last beacon: the next fix beacons at once.
    pub fn reset(&mut self) {
        self.have_last = false;
    }

    /// A GPS fix at `now` seconds (any steady clock) going `speed` km/h on
    /// `heading` degrees. True means send a position now (and the beacon is
    /// recorded as sent).
    pub fn update(&mut self, now: u32, speed: f32, heading: f32) -> bool {
        let p = &self.params;
        let since = now.wrapping_sub(self.last_time) as f32;
        let send = if !self.have_last || since >= p.interval(speed) {
            true
        } else if speed >= p.slow_speed && since >= p.min_turn_time {
            let mut d = (heading - self.last_heading).abs() % 360.0;
            if d > 180.0 {
                d = 360.0 - d;
            }
            d > p.min_turn_angle + p.turn_slope / speed.max(1.0)
        } else {
            false
        };
        if send {
            self.last_time = now;
            self.last_heading = heading;
            self.have_last = true;
        }
        send
    }
}

//! A sweep, one carrier step at a time.

/// Most points in a sweep.
pub const MAX_POINTS: usize = 101;
/// Most allowed ranges a caller can hold (for callers that keep a list).
pub const MAX_RANGES: usize = 12;
/// Most carrier time in one sweep, milliseconds (points times settle time).
pub const MAX_ON_AIR_MS: u32 = 10_000;
/// SWR (tenths) at or above which a reading counts as "no antenna".
pub const DEFAULT_TRIP_X10: u16 = 100;
/// Readings in a row at the trip level that stop the sweep.
pub const TRIP_COUNT: u8 = 3;

/// A band the operator allows sweeping in, Hz, both ends included.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Range {
    pub low_hz: u32,
    pub high_hz: u32,
}

/// Why a plan was refused.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// Start above stop, or fewer than 2 or more than [`MAX_POINTS`] points.
    BadShape,
    /// Not wholly inside one allowed range.
    OutsideAllowed,
    /// Total carrier time over [`MAX_ON_AIR_MS`].
    TooLong,
}

/// What to sweep.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Plan {
    pub start_hz: u32,
    pub stop_hz: u32,
    pub points: u16,
    /// Carrier time at each point before its reading, milliseconds.
    pub settle_ms: u16,
    /// Reading (tenths) at or above which three in a row stop the sweep.
    pub trip_x10: u16,
}

impl Plan {
    /// A plan inside one of `allowed`, or why not.
    pub fn new(
        start_hz: u32,
        stop_hz: u32,
        points: u16,
        settle_ms: u16,
        allowed: &[Range],
    ) -> Result<Plan, Error> {
        if start_hz >= stop_hz || points < 2 || points as usize > MAX_POINTS {
            return Err(Error::BadShape);
        }
        if !allowed
            .iter()
            .any(|r| r.low_hz <= start_hz && stop_hz <= r.high_hz)
        {
            return Err(Error::OutsideAllowed);
        }
        if points as u32 * settle_ms as u32 > MAX_ON_AIR_MS {
            return Err(Error::TooLong);
        }
        Ok(Plan {
            start_hz,
            stop_hz,
            points,
            settle_ms,
            trip_x10: DEFAULT_TRIP_X10,
        })
    }

    /// Frequency of point `i` (0..points).
    pub fn freq_hz(&self, i: usize) -> u32 {
        let span = (self.stop_hz - self.start_hz) as u64;
        self.start_hz + (span * i as u64 / (self.points as u64 - 1)) as u32
    }
}

/// What the radio code should do now.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Cmd {
    /// Nothing new.
    Idle,
    /// Set the frequency and transmit (stay keyed if already).
    Key(u32),
    /// Stop transmitting.
    Unkey,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum State {
    Idle,
    Running,
    Done,
    /// Stopped by [`Sweep::abort`].
    Aborted,
    /// Stopped by readings at the trip level: no antenna, or a short.
    Tripped,
}

pub struct Sweep {
    plan: Plan,
    state: State,
    i: usize,
    left_ms: u32,
    high_run: u8,
    swr: [u16; MAX_POINTS],
    n: usize,
}

impl Sweep {
    pub const fn new() -> Self {
        Sweep {
            plan: Plan {
                start_hz: 0,
                stop_hz: 0,
                points: 0,
                settle_ms: 0,
                trip_x10: DEFAULT_TRIP_X10,
            },
            state: State::Idle,
            i: 0,
            left_ms: 0,
            high_run: 0,
            swr: [0; MAX_POINTS],
            n: 0,
        }
    }

    /// Begin a sweep; the first [`tick`](Self::tick) keys the first point.
    pub fn start(&mut self, plan: Plan) {
        self.plan = plan;
        self.state = State::Running;
        self.i = 0;
        self.n = 0;
        self.high_run = 0;
        self.left_ms = 0;
    }

    pub fn state(&self) -> State {
        self.state
    }

    pub fn plan(&self) -> &Plan {
        &self.plan
    }

    /// Readings so far (tenths), one per finished point.
    pub fn readings(&self) -> &[u16] {
        &self.swr[..self.n]
    }

    /// Stop now. The next tick returns [`Cmd::Unkey`] once.
    pub fn abort(&mut self) {
        if self.state == State::Running {
            self.state = State::Aborted;
            self.i = usize::MAX; // marks "unkey owed"
        }
    }

    /// Advance `dt_ms`; `swr_x10` is the latest meter reading. Call every
    /// few milliseconds while the state is Running (and once more after it
    /// stops, to get the final [`Cmd::Unkey`]).
    pub fn tick(&mut self, dt_ms: u32, swr_x10: u16) -> Cmd {
        match self.state {
            State::Idle => Cmd::Idle,
            State::Aborted | State::Tripped | State::Done => {
                if self.i == usize::MAX {
                    self.i = 0;
                    Cmd::Unkey
                } else {
                    Cmd::Idle
                }
            }
            State::Running => {
                if self.left_ms == 0 && self.n == self.i {
                    // Time to move to the point `i`.
                    self.left_ms = self.plan.settle_ms.max(1) as u32;
                    return Cmd::Key(self.plan.freq_hz(self.i));
                }
                self.left_ms = self.left_ms.saturating_sub(dt_ms);
                if self.left_ms > 0 {
                    return Cmd::Idle;
                }
                // Settled: take the reading.
                self.swr[self.n] = swr_x10;
                self.n += 1;
                self.high_run = if swr_x10 >= self.plan.trip_x10 {
                    self.high_run + 1
                } else {
                    0
                };
                if self.high_run >= TRIP_COUNT {
                    self.state = State::Tripped;
                    return Cmd::Unkey;
                }
                self.i += 1;
                if self.i >= self.plan.points as usize {
                    self.state = State::Done;
                    return Cmd::Unkey;
                }
                self.left_ms = self.plan.settle_ms.max(1) as u32;
                Cmd::Key(self.plan.freq_hz(self.i))
            }
        }
    }
}

impl Default for Sweep {
    fn default() -> Self {
        Self::new()
    }
}

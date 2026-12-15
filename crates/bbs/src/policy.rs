//! Where the BBS may run, and when it must identify.

/// A frequency range the operator allows, Hz, both ends included.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Range {
    pub low_hz: u32,
    pub high_hz: u32,
}

/// 6 m and up, the amateur allocations the default allows for automatic
/// control (US bands; other countries differ, so the operator can replace
/// the list). HF is not in it.
pub const DEFAULT_ALLOWED: [Range; 5] = [
    Range { low_hz: 50_000_000, high_hz: 54_000_000 },
    Range { low_hz: 144_000_000, high_hz: 148_000_000 },
    Range { low_hz: 222_000_000, high_hz: 225_000_000 },
    Range { low_hz: 420_000_000, high_hz: 450_000_000 },
    Range { low_hz: 902_000_000, high_hz: 928_000_000 },
];

/// Most ranges the operator can set.
pub const MAX_RANGES: usize = 12;

/// May the BBS answer on `freq_hz`? Starts with the default list.
#[derive(Clone, Copy, Debug)]
pub struct BandLock {
    ranges: [Range; MAX_RANGES],
    n: usize,
}

impl BandLock {
    pub const fn new() -> Self {
        let mut ranges = [Range { low_hz: 0, high_hz: 0 }; MAX_RANGES];
        let mut i = 0;
        while i < DEFAULT_ALLOWED.len() {
            ranges[i] = DEFAULT_ALLOWED[i];
            i += 1;
        }
        BandLock {
            ranges,
            n: DEFAULT_ALLOWED.len(),
        }
    }

    /// Replace the list (the operator's choice, after reading their
    /// rules). False if too many or any range is backwards.
    pub fn set(&mut self, list: &[Range]) -> bool {
        if list.len() > MAX_RANGES || list.iter().any(|r| r.low_hz > r.high_hz) {
            return false;
        }
        self.ranges[..list.len()].copy_from_slice(list);
        self.n = list.len();
        true
    }

    pub fn allows(&self, freq_hz: u32) -> bool {
        self.ranges[..self.n]
            .iter()
            .any(|r| (r.low_hz..=r.high_hz).contains(&freq_hz))
    }
}

impl Default for BandLock {
    fn default() -> Self {
        Self::new()
    }
}

/// Minutes allowed between identifications while transmitting.
pub const ID_INTERVAL_MS: u32 = 9 * 60 * 1000; // a minute inside ten

// The interval must stay inside the ten minutes a station may go between IDs.
const _: () = assert!(ID_INTERVAL_MS < 10 * 60 * 1000);

/// Tracks when a station ID is due: at the end of a contact and at least
/// every ten minutes while transmitting. The caller sends the ID (the
/// BBS's callsign, in text or a UI frame) and says so.
#[derive(Clone, Copy, Debug)]
pub struct IdTimer {
    since_id_ms: u32,
    transmitted: bool,
}

impl IdTimer {
    pub const fn new() -> Self {
        IdTimer {
            since_id_ms: 0,
            transmitted: false,
        }
    }

    /// Time passing, `dt_ms`, whether or not we transmitted.
    pub fn tick(&mut self, dt_ms: u32) {
        if self.transmitted {
            self.since_id_ms = self.since_id_ms.saturating_add(dt_ms);
        }
    }

    /// We transmitted something (anything).
    pub fn note_transmission(&mut self) {
        self.transmitted = true;
    }

    /// An ID is due now: ten minutes nearly up since the last one while
    /// transmitting.
    pub fn due(&self) -> bool {
        self.transmitted && self.since_id_ms >= ID_INTERVAL_MS
    }

    /// The contact ended: an ID is due if we transmitted since the last.
    pub fn due_at_end(&self) -> bool {
        self.transmitted
    }

    /// The ID went out.
    pub fn id_sent(&mut self) {
        self.since_id_ms = 0;
        self.transmitted = false;
    }
}

impl Default for IdTimer {
    fn default() -> Self {
        Self::new()
    }
}

//! C interface for WSPR transmit (see `include/open705_wspr.h`).
//!
//! `o705_wspr_tx_start` / `tx_sample` / `tx_stop` have the shapes of
//! `struct dv_mode`'s transmit side. WSPR receive is not implemented: the
//! two receive entry points exist so the struct can be filled, and ignore
//! their input. Integers and pointers only (soft-float caller); one task
//! only, never an interrupt.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, CStr};
use wspr::modulator::{self, Modulator};
use wspr::SYMBOLS;

/// Frequency samples per mic sample (Open705 `LINK_TX_PER`).
pub const LINK_TX_PER: usize = 3;

struct State {
    modulator: Modulator,
    symbols: [u8; SYMBOLS],
    have_message: bool,
}

struct Global(UnsafeCell<State>);
// One task only (module comment).
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(State {
    modulator: Modulator::new(),
    symbols: [0; SYMBOLS],
    have_message: false,
}));

fn st() -> &'static mut State {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *G.0.get() }
}

/// Set the message to send: callsign ("W1BAW", "K1JT"), 4-character grid
/// ("FN43") and power in dBm (0, 3, 7, 10 ... 60). 0, or -1 if any is bad
/// (the previous message is kept).
///
/// # Safety
/// `call` and `grid` are NUL-terminated strings.
#[no_mangle]
pub unsafe extern "C" fn o705_wspr_set_message(
    call: *const c_char,
    grid: *const c_char,
    dbm: c_int,
) -> c_int {
    if call.is_null() || grid.is_null() || !(0..=60).contains(&dbm) {
        return -1;
    }
    let (Ok(c), Ok(g)) = (
        unsafe { CStr::from_ptr(call) }.to_str(),
        unsafe { CStr::from_ptr(grid) }.to_str(),
    ) else {
        return -1;
    };
    match wspr::symbols(c, g, dbm as i8) {
        Ok(s) => {
            let st = st();
            st.symbols = s;
            st.have_message = true;
            0
        }
        Err(_) => -1,
    }
}

/// Channel symbol `i` (0..162) of the message set, 0..=3; -1 if none.
#[no_mangle]
pub extern "C" fn o705_wspr_symbol(i: c_int) -> c_int {
    let s = st();
    if !s.have_message || !(0..SYMBOLS as c_int).contains(&i) {
        return -1;
    }
    s.symbols[i as usize] as c_int
}

/// Audio offset of the tones above the dial frequency, Hz (+-3000).
#[no_mangle]
pub extern "C" fn o705_wspr_set_offset_hz(hz: c_int) {
    st().modulator.set_offset_hz(hz);
}

/// Seconds from `unix_seconds` (UTC) to the next WSPR start: one second
/// into an even minute. 0 if it is that second now.
#[no_mangle]
pub extern "C" fn o705_wspr_seconds_to_start(unix_seconds: u32) -> u32 {
    modulator::seconds_to_start(unix_seconds)
}

/// Symbols sent so far in this transmission (0..=162).
#[no_mangle]
pub extern "C" fn o705_wspr_symbols_sent() -> c_int {
    st().modulator.symbols_sent() as c_int
}

/// 1 while a transmission is going out.
#[no_mangle]
pub extern "C" fn o705_wspr_tx_pending() -> c_int {
    st().modulator.busy() as c_int
}

// ---- struct dv_mode ---------------------------------------------------------

/// Not implemented: WSPR receive. Does nothing.
#[no_mangle]
pub extern "C" fn o705_wspr_rx_start() {}

/// Not implemented: WSPR receive. Ignores the samples.
///
/// # Safety
/// Never reads `x`.
#[no_mangle]
pub unsafe extern "C" fn o705_wspr_rx_samples(_x: *const i16, _n: c_int) {}

/// Begin the transmission from symbol 0. Without a message set, nothing
/// is sent (`tx_sample` returns 0 at once).
#[no_mangle]
pub extern "C" fn o705_wspr_tx_start() {
    let s = st();
    if s.have_message {
        let syms = s.symbols;
        s.modulator.start(&syms);
    } else {
        s.modulator.abort();
    }
}

/// One mic sample in (not used); `LINK_TX_PER` frequency samples out,
/// Q15 of 4000 Hz. Returns 1 while sending and 0 once the 162 symbols
/// are out (the transmission is 3 * 884736 samples, so it ends on a whole
/// call).
///
/// # Safety
/// `out` points to `LINK_TX_PER` samples.
#[no_mangle]
pub unsafe extern "C" fn o705_wspr_tx_sample(_mic: i16, out: *mut i16) -> c_int {
    if out.is_null() {
        return 0;
    }
    let o = unsafe { core::slice::from_raw_parts_mut(out, LINK_TX_PER) };
    let m = &mut st().modulator;
    if !m.busy() {
        o.fill(0);
        return 0;
    }
    for v in o.iter_mut() {
        *v = m.next_sample().unwrap_or(0);
    }
    1
}

/// End the transmission now.
#[no_mangle]
pub extern "C" fn o705_wspr_tx_stop() {
    st().modulator.abort();
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;
    static LOCK: Mutex<()> = Mutex::new(());

    #[test]
    fn sends_the_message_and_ends() {
        let _g = LOCK.lock().unwrap();
        o705_wspr_tx_stop();
        // Without a message nothing goes out.
        assert_eq!(unsafe { o705_wspr_set_message(c"W1BAW".as_ptr(), c"SN43".as_ptr(), 23) }, -1);
        assert_eq!(unsafe { o705_wspr_set_message(c"W1BAW".as_ptr(), c"FN43".as_ptr(), 23) }, 0);
        assert!((0..4).contains(&o705_wspr_symbol(0)));
        assert_eq!(o705_wspr_symbol(162), -1);
        o705_wspr_tx_start();
        let mut out = [0i16; 3];
        let mut calls = 0u32;
        while unsafe { o705_wspr_tx_sample(0, out.as_mut_ptr()) } == 1 {
            calls += 1;
        }
        assert_eq!(calls * 3, modulator::TOTAL_SAMPLES);
        assert_eq!(o705_wspr_symbols_sent(), SYMBOLS as c_int);
        assert_eq!(o705_wspr_tx_pending(), 0);
    }

    #[test]
    fn stop_ends_it_early() {
        let _g = LOCK.lock().unwrap();
        assert_eq!(unsafe { o705_wspr_set_message(c"K1JT".as_ptr(), c"FN20".as_ptr(), 30) }, 0);
        o705_wspr_tx_start();
        let mut out = [0i16; 3];
        assert_eq!(unsafe { o705_wspr_tx_sample(0, out.as_mut_ptr()) }, 1);
        o705_wspr_tx_stop();
        assert_eq!(unsafe { o705_wspr_tx_sample(0, out.as_mut_ptr()) }, 0);
    }
}

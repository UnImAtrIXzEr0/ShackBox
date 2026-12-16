//! C interface for the mode detector (see `include/open705_detect.h`).
//!
//! 12 kHz audio goes in; every six seconds a guess comes out. About 262 kB
//! of static memory. Integers and pointers only; one task.

use core::cell::UnsafeCell;
use core::ffi::c_int;
use detect::{Detection, Detector, Mode};

struct Global(UnsafeCell<State>);
// One task only.
unsafe impl Sync for Global {}

/// All zeros at start (no `Option`: its `None` is a non-zero niche value, and a
/// static with any non-zero byte moves into .data and into the firmware image).
struct State {
    d: Detector,
    last: Detection,
    have: bool,
}

static G: Global = Global(UnsafeCell::new(State { d: Detector::new(), last: Detection { mode: Mode::Noise, confidence: 0, freq_hz: 0, shift_hz: 0 }, have: false }));

fn st() -> &'static mut State {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *G.0.get() }
}

fn code(m: Mode) -> c_int {
    match m {
        Mode::Noise => 0,
        Mode::Carrier => 1,
        Mode::Cw => 2,
        Mode::Rtty => 3,
        Mode::Afsk1200 => 4,
        Mode::Hell => 5,
        Mode::Ft8 => 6,
        Mode::Unknown => 7,
        Mode::Psk31 => 8,
        Mode::Wspr => 9,
        Mode::Psk63 => 10,
        Mode::Sstv => 11,
    }
}

/// Audio in (12 kHz). Returns 1 when this call finished a six second window
/// and a new answer is ready for `o705_detect_result`, else 0.
///
/// # Safety
/// `x` points to `n` samples.
#[no_mangle]
pub unsafe extern "C" fn o705_detect_push(x: *const i16, n: c_int) -> c_int {
    if x.is_null() || n <= 0 {
        return 0;
    }
    let s = st();
    let x = unsafe { core::slice::from_raw_parts(x, n as usize) };
    match s.d.push(x) {
        Some(r) => {
            s.last = r;
            s.have = true;
            1
        }
        None => 0,
    }
}

/// Start the six seconds over (after a frequency or mode change).
#[no_mangle]
pub extern "C" fn o705_detect_reset() {
    let s = st();
    s.d.reset();
    s.have = false;
}

/// The latest answer: returns the mode code (0 noise, 1 carrier, 2 CW, 3 RTTY,
/// 4 AFSK 1200, 5 Hell, 6 FT8, 7 unknown, 8 PSK31, 9 WSPR), or -1 when there is none yet. Each
/// pointer may be null.
///
/// # Safety
/// The pointers, when not null, point to an `int`.
#[no_mangle]
pub unsafe extern "C" fn o705_detect_result(confidence: *mut c_int, freq_hz: *mut c_int, shift_hz: *mut c_int) -> c_int {
    let s = st();
    if !s.have {
        return -1;
    }
    let r = s.last;
    unsafe {
        if !confidence.is_null() {
            *confidence = r.confidence as c_int;
        }
        if !freq_hz.is_null() {
            *freq_hz = r.freq_hz as c_int;
        }
        if !shift_hz.is_null() {
            *shift_hz = r.shift_hz as c_int;
        }
    }
    code(r.mode)
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;
    static LOCK: Mutex<()> = Mutex::new(());

    #[test]
    fn a_tone_keyed_like_morse_is_named_through_the_c_calls() {
        let _g = LOCK.lock().unwrap();
        o705_detect_reset();
        assert_eq!(unsafe { o705_detect_result(core::ptr::null_mut(), core::ptr::null_mut(), core::ptr::null_mut()) }, -1);
        assert_eq!(unsafe { o705_detect_push(core::ptr::null(), 10) }, 0);
        // 700 Hz keyed at 60 ms dots and 180 ms dahs: "K" and gaps repeated.
        let unit = 12 * 60; // 60 ms
        let pat = [1, 0, 3, 0, 1, 0, 0, 0, 3, 0, 1, 0, 3, 0, 0, 0, 1, 0, 1, 0, 3, 0, 0, 0];
        let mut audio = Vec::new();
        let mut ph = 0.0f64;
        'o: loop {
            for &p in &pat {
                for _ in 0..unit * p.max(1) {
                    ph += 2.0 * std::f64::consts::PI * 700.0 / 12_000.0;
                    audio.push(if p > 0 { (6000.0 * ph.sin()) as i16 } else { 0 });
                }
                if audio.len() > 12_000 * 7 {
                    break 'o;
                }
            }
        }
        let mut ready = 0;
        for c in audio.chunks(1000) {
            ready += unsafe { o705_detect_push(c.as_ptr(), c.len() as c_int) };
        }
        assert_eq!(ready, 1);
        let (mut conf, mut f, mut sh) = (0, 0, 0);
        assert_eq!(unsafe { o705_detect_result(&mut conf, &mut f, &mut sh) }, 2, "CW");
        assert!((f - 700).abs() < 15 && sh == 0 && conf >= 50, "freq {f} shift {sh} conf {conf}");
    }
}

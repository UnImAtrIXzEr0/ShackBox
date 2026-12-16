//! C interface for WSPR receive (see `include/open705_wsprrx.h`).
//!
//! 12 kHz audio is pushed in from the start of every even UTC minute; at
//! the end of the slot `o705_wsprrx_finish()` decodes. The receiver (911 kB)
//! is in the receivers' shared work area (`rxmode_if`): claim it for WSPR
//! first. Integers and pointers only; one task.

use core::cell::UnsafeCell;
use core::ffi::c_int;
use crate::rxmode_if;
use wspr::rx::{Spot, MAX_SPOTS};

/// The last slot's spots (the receiver is in the shared work area).
struct Inner {
    spots: [Option<Spot>; MAX_SPOTS],
    n: usize,
}

struct Global(UnsafeCell<Inner>);
// One task only.
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(Inner {
    spots: [None; MAX_SPOTS],
    n: 0,
}));

fn st() -> &'static mut Inner {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *G.0.get() }
}

/// One decoded signal.
#[repr(C)]
pub struct RxSpot {
    /// Callsign, NUL-terminated.
    pub call: [u8; 7],
    /// Four-character grid, NUL-terminated.
    pub grid: [u8; 5],
    pub dbm: i8,
    pub _pad: u8,
    /// Audio frequency of the lowest tone, tenths of a hertz (add the dial
    /// frequency; the signal's centre is 22 tenths higher).
    pub freq_dhz: i32,
    /// Start time against the nominal 1 s into the slot, tenths of a second.
    pub dt_ds: i16,
    /// Signal to noise in 2500 Hz, dB.
    pub snr_db: i16,
}

/// Begin a slot. Call at the start of an even UTC minute, then push audio
/// from that instant. Forgets the last slot's spots. 0, or -1 if WSPR does
/// not hold the work area (`o705_rxmode_claim`).
#[no_mangle]
pub extern "C" fn o705_wsprrx_start() -> c_int {
    let s = st();
    s.spots = [None; MAX_SPOTS];
    s.n = 0;
    match rxmode_if::wspr() {
        Some(rx) => {
            rx.start();
            0
        }
        None => -1,
    }
}

/// Feed 12 kHz signed 16-bit mono audio (any chunk size). Audio past the
/// end of the slot is ignored, and all of it while WSPR does not hold the
/// area.
///
/// # Safety
/// `samples` points to `n` readable values.
#[no_mangle]
pub unsafe extern "C" fn o705_wsprrx_push(samples: *const i16, n: u32) {
    if samples.is_null() {
        return;
    }
    let x = unsafe { core::slice::from_raw_parts(samples, n as usize) };
    if let Some(rx) = rxmode_if::wspr() {
        rx.push(x);
    }
}

/// Seconds of audio taken since `o705_wsprrx_start` (0 while WSPR does not
/// hold the area).
#[no_mangle]
pub extern "C" fn o705_wsprrx_seconds() -> u32 {
    rxmode_if::wspr().map_or(0, |rx| rx.seconds())
}

/// Decode what has been heard (takes a second or two of CPU on the ARM:
/// call from a low-priority task). Returns the number of spots, 0 if the
/// slot was too short, -1 if WSPR does not hold the work area.
#[no_mangle]
pub extern "C" fn o705_wsprrx_finish() -> c_int {
    let s = st();
    let mut out = [None; MAX_SPOTS];
    let Some(rx) = rxmode_if::wspr() else {
        s.spots = out;
        s.n = 0;
        return -1;
    };
    let n = rx.finish(&mut out);
    s.spots = out;
    s.n = n;
    n as c_int
}

/// Spot `i` of the last `finish`. 0, or -1 if there is none.
///
/// # Safety
/// `out` is valid for one write.
#[no_mangle]
pub unsafe extern "C" fn o705_wsprrx_spot(i: c_int, out: *mut RxSpot) -> c_int {
    let s = st();
    let (Some(o), true) = (unsafe { out.as_mut() }, i >= 0 && (i as usize) < s.n) else {
        return -1;
    };
    let Some(sp) = s.spots[i as usize] else {
        return -1;
    };
    o.call = [0; 7];
    let c = sp.message.call().as_bytes();
    o.call[..c.len().min(6)].copy_from_slice(&c[..c.len().min(6)]);
    o.grid = [0; 5];
    o.grid[..4].copy_from_slice(sp.message.grid().as_bytes());
    o.dbm = sp.message.dbm;
    o._pad = 0;
    o.freq_dhz = (sp.freq_hz * 10.0) as i32;
    o.dt_ds = (sp.dt_s * 10.0) as i16;
    o.snr_db = (sp.snr_db + if sp.snr_db < 0.0 { -0.5 } else { 0.5 }) as i16;
    0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_slot_of_audio_comes_out_as_integer_spots() {
        // A clean WSPR signal built here from the encoder.
        let sym = wspr::symbols("W1BAW", "FN42", 37).unwrap();
        let mut audio = vec![0i16; 120 * 12_000];
        let mut phase = 0.0f64;
        for (i, &t) in sym.iter().enumerate() {
            let f = 1500.0 + t as f64 * 12_000.0 / 8192.0;
            for n in 0..8192 {
                audio[12_000 + i * 8192 + n] = (3000.0 * phase.sin()) as i16;
                phase += 2.0 * std::f64::consts::PI * f / 12_000.0;
            }
        }
        let _g = rxmode_if::TEST_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        std::thread::Builder::new()
            .stack_size(16 << 20)
            .spawn(move || {
                for m in 1..=3 {
                    rxmode_if::o705_rxmode_release(m);
                }
                // Without the work area: nothing taken, nothing decoded.
                assert_eq!(o705_wsprrx_start(), -1);
                unsafe { o705_wsprrx_push(audio.as_ptr(), audio.len() as u32) };
                assert_eq!(o705_wsprrx_seconds(), 0);
                assert_eq!(o705_wsprrx_finish(), -1);

                assert_eq!(rxmode_if::o705_rxmode_claim(rxmode_if::O705_RXMODE_WSPR), 0);
                assert_eq!(o705_wsprrx_start(), 0);
                for c in audio.chunks(777) {
                    unsafe { o705_wsprrx_push(c.as_ptr(), c.len() as u32) };
                }
                // The last frame completes at 119.98 s; the rest is ignored.
                assert_eq!(o705_wsprrx_seconds(), 119);
                assert_eq!(o705_wsprrx_finish(), 1);
                let mut sp = core::mem::MaybeUninit::<RxSpot>::uninit();
                assert_eq!(unsafe { o705_wsprrx_spot(0, sp.as_mut_ptr()) }, 0);
                let sp = unsafe { sp.assume_init() };
                assert_eq!(&sp.call[..6], b"W1BAW\0");
                assert_eq!(&sp.grid, b"FN42\0");
                assert_eq!(sp.dbm, 37);
                assert!((sp.freq_dhz - 15_000).abs() <= 10, "{}", sp.freq_dhz);
                assert!(sp.dt_ds.abs() <= 3, "{}", sp.dt_ds);
                assert_eq!(unsafe { o705_wsprrx_spot(1, sp_ptr()) }, -1);
                assert_eq!(unsafe { o705_wsprrx_spot(-1, sp_ptr()) }, -1);
                assert_eq!(rxmode_if::o705_rxmode_release(rxmode_if::O705_RXMODE_WSPR), 0);
            })
            .unwrap()
            .join()
            .unwrap();
    }

    fn sp_ptr() -> *mut RxSpot {
        core::ptr::NonNull::dangling().as_ptr()
    }
}

//! C interface for FT4 receive (see `include/open705_ft4.h`). Receive only.
//!
//! As FT8's (`ft8_if`), with 7.5 s cycles: 12 kHz audio is pushed in from
//! the start of every cycle (UTC seconds 0, 7.5, 15, ...); at the end
//! `o705_ft4_finish()` decodes. The receiver (370 kB) is in the receivers'
//! shared work area (`rxmode_if`): claim it for FT4 first. The decodes have
//! FT8's shape (`struct o705_ft8_spot`). Integers and pointers only; one
//! task.

use crate::ft8_if::{finish_into, spot_of, Ft8Spot, Rx};
use crate::rxmode_if;
use core::cell::UnsafeCell;
use core::ffi::c_int;
use ft8::rx::MAX_SPOTS;

struct Global(UnsafeCell<Rx>);
// One task only.
unsafe impl Sync for Global {}

static RX: Global = Global(UnsafeCell::new(Rx { spots: [None; MAX_SPOTS], n: 0 }));

fn st() -> &'static mut Rx {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *RX.0.get() }
}

/// Begin a cycle. Call at the start of a 7.5 s UTC cycle, then push audio
/// from that instant. Forgets the last cycle's decodes. 0, or -1 if FT4 does
/// not hold the work area (`o705_rxmode_claim`).
#[no_mangle]
pub extern "C" fn o705_ft4_start() -> c_int {
    let s = st();
    s.spots = [None; MAX_SPOTS];
    s.n = 0;
    match rxmode_if::ft4() {
        Some(rx) => {
            rx.start();
            0
        }
        None => -1,
    }
}

/// Feed 12 kHz signed 16-bit mono audio (any chunk size). Audio past the end
/// of the cycle is ignored, and all of it while FT4 does not hold the area.
///
/// # Safety
/// `samples` points to `n` readable values.
#[no_mangle]
pub unsafe extern "C" fn o705_ft4_push(samples: *const i16, n: u32) {
    if samples.is_null() {
        return;
    }
    let x = unsafe { core::slice::from_raw_parts(samples, n as usize) };
    if let Some(rx) = rxmode_if::ft4() {
        rx.push(x);
    }
}

/// Milliseconds of audio taken since `o705_ft4_start`, in 12 ms frames (0
/// while FT4 does not hold the area).
#[no_mangle]
pub extern "C" fn o705_ft4_ms() -> u32 {
    rxmode_if::ft4().map_or(0, |rx| rx.frames() as u32 * 12)
}

/// Decode what has been heard, all rounds. Call a moment after the cycle
/// ends, from a low-priority task. The number of messages, or -1 if FT4
/// does not hold the work area.
#[no_mangle]
pub extern "C" fn o705_ft4_finish() -> c_int {
    finish_into(st(), rxmode_if::ft4(), 3)
}

/// One round only. Call this or `o705_ft4_finish`, once per cycle.
#[no_mangle]
pub extern "C" fn o705_ft4_finish_fast() -> c_int {
    finish_into(st(), rxmode_if::ft4(), 1)
}

/// Message `i` of the last `finish`. 0, or -1 if there is none.
///
/// # Safety
/// `out` is valid for one write.
#[no_mangle]
pub unsafe extern "C" fn o705_ft4_spot(i: c_int, out: *mut Ft8Spot) -> c_int {
    unsafe { spot_of(st(), i, out) }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// One FT4 transmission, plain 4-FSK (no smoothing), 1000 Hz, 0.5 s in.
    fn cycle(text: &str) -> Vec<i16> {
        let sym = ft8::ft4::symbols(&ft8::message::pack(text).unwrap());
        let mut a = vec![0i16; 90_000];
        let mut phase = 0.0f64;
        for (k, &t) in sym.iter().enumerate() {
            let w = 2.0 * std::f64::consts::PI * (1000.0 + ft8::ft4::TONE_HZ as f64 * t as f64) / 12_000.0;
            for i in 0..576 {
                a[6000 + k * 576 + i] = (3000.0 * phase.sin()) as i16;
                phase += w;
            }
        }
        a
    }

    #[test]
    fn receive_through_the_c_functions_only_while_ft4_holds_the_area() {
        let _g = rxmode_if::TEST_LOCK.lock().unwrap_or_else(|e| e.into_inner());
        let audio = cycle("CQ K1ABC FN42");
        std::thread::Builder::new()
            .stack_size(16 << 20)
            .spawn(move || {
                for m in 1..=3 {
                    rxmode_if::o705_rxmode_release(m);
                }
                assert_eq!(o705_ft4_start(), -1);
                unsafe { o705_ft4_push(audio.as_ptr(), audio.len() as u32) };
                assert_eq!(o705_ft4_ms(), 0);
                assert_eq!(o705_ft4_finish(), -1);
                // FT8 holding it is no better.
                assert_eq!(rxmode_if::o705_rxmode_claim(rxmode_if::O705_RXMODE_FT8), 0);
                assert_eq!(rxmode_if::o705_rxmode_claim(rxmode_if::O705_RXMODE_FT4), rxmode_if::O705_RXMODE_BUSY);
                assert_eq!(o705_ft4_start(), -1);
                assert_eq!(rxmode_if::o705_rxmode_release(rxmode_if::O705_RXMODE_FT8), 0);

                assert_eq!(rxmode_if::o705_rxmode_claim(rxmode_if::O705_RXMODE_FT4), 0);
                assert_eq!(o705_ft4_start(), 0);
                for c in audio.chunks(333) {
                    unsafe { o705_ft4_push(c.as_ptr(), c.len() as u32) };
                }
                assert!(o705_ft4_ms() >= 7_400, "{}", o705_ft4_ms());
                assert_eq!(o705_ft4_finish(), 1);
                let mut sp = core::mem::MaybeUninit::<Ft8Spot>::uninit();
                assert_eq!(unsafe { o705_ft4_spot(0, sp.as_mut_ptr()) }, 0);
                let sp = unsafe { sp.assume_init() };
                assert_eq!(&sp.text[..14], b"CQ K1ABC FN42\0");
                assert!((sp.freq_dhz - 10_000).abs() <= 105, "{}", sp.freq_dhz);
                assert!(sp.dt_ds.abs() <= 1, "{}", sp.dt_ds);
                let none = core::ptr::NonNull::<Ft8Spot>::dangling().as_ptr();
                assert_eq!(unsafe { o705_ft4_spot(1, none) }, -1);
                assert_eq!(unsafe { o705_ft4_spot(-1, none) }, -1);
                assert_eq!(rxmode_if::o705_rxmode_release(rxmode_if::O705_RXMODE_FT4), 0);
            })
            .unwrap()
            .join()
            .unwrap();
    }
}

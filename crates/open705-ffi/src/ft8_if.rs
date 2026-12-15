//! C interface for FT8 receive and symbol encoding (see `include/open705_ft8.h`).
//!
//! 12 kHz audio is pushed in from the start of every 15 s slot
//! (UTC seconds 0, 15, 30, 45); at the end of the slot `o705_ft8_finish()`
//! decodes. The receiver is about 360 KB of static memory. Integers and
//! pointers only; one task.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, CStr};
use ft8::rx::{Receiver, Spot, MAX_SPOTS};

struct Inner {
    rx: Receiver,
    spots: [Option<Spot>; MAX_SPOTS],
    n: usize,
}

struct Global(UnsafeCell<Inner>);
// One task only.
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(Inner {
    rx: Receiver::new(),
    spots: [None; MAX_SPOTS],
    n: 0,
}));

fn st() -> &'static mut Inner {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *G.0.get() }
}

/// One decoded message.
#[repr(C)]
pub struct Ft8Spot {
    /// Message text, NUL-terminated.
    pub text: [u8; 41],
    pub _pad: u8,
    /// Signal to noise in 2500 Hz, dB.
    pub snr_db: i16,
    /// Audio frequency of the lowest tone, tenths of a hertz.
    pub freq_dhz: i32,
    /// Start time against the nominal 0.5 s into the slot, tenths of a second.
    pub dt_ds: i16,
}

/// Begin a slot. Call at the start of a 15 s UTC slot, then push audio from
/// that instant. Forgets the last slot's spots.
#[no_mangle]
pub extern "C" fn o705_ft8_start() {
    let s = st();
    s.rx.start();
    s.spots = [None; MAX_SPOTS];
    s.n = 0;
}

/// Feed 12 kHz signed 16-bit mono audio (any chunk size). Audio past the end
/// of the slot is ignored.
///
/// # Safety
/// `samples` points to `n` readable values.
#[no_mangle]
pub unsafe extern "C" fn o705_ft8_push(samples: *const i16, n: u32) {
    if samples.is_null() {
        return;
    }
    let x = unsafe { core::slice::from_raw_parts(samples, n as usize) };
    st().rx.push(x);
}

/// Milliseconds of audio taken since `o705_ft8_start`.
#[no_mangle]
pub extern "C" fn o705_ft8_ms() -> u32 {
    (st().rx.frames() as u32) * 40
}

/// Decode what has been heard. Call a moment after the slot ends, from a
/// low-priority task. Returns the number of messages.
#[no_mangle]
pub extern "C" fn o705_ft8_finish() -> c_int {
    let s = st();
    let mut out = [None; MAX_SPOTS];
    let n = s.rx.finish(&mut out);
    s.spots = out;
    s.n = n;
    n as c_int
}

/// Message `i` of the last `finish`. 0, or -1 if there is none.
///
/// # Safety
/// `out` is valid for one write.
#[no_mangle]
pub unsafe extern "C" fn o705_ft8_spot(i: c_int, out: *mut Ft8Spot) -> c_int {
    let s = st();
    let (Some(o), true) = (unsafe { out.as_mut() }, i >= 0 && (i as usize) < s.n) else {
        return -1;
    };
    let Some(sp) = s.spots[i as usize] else {
        return -1;
    };
    o.text = [0; 41];
    let t = sp.text.as_str().as_bytes();
    let n = t.len().min(40);
    o.text[..n].copy_from_slice(&t[..n]);
    o._pad = 0;
    o.snr_db = (sp.snr_db.clamp(-99.0, 99.0) + if sp.snr_db < 0.0 { -0.5 } else { 0.5 }) as i16;
    o.freq_dhz = (sp.freq_hz * 10.0) as i32;
    o.dt_ds = (sp.dt_s * 10.0) as i16;
    0
}

/// Turn a message into the 79 channel symbols (tone numbers 0..7). The
/// tone is `f0 + 6.25 Hz * symbol`, 0.16 s each. `text` is NUL-terminated.
/// Returns 0, or -1 if the text cannot be sent as an FT8 message.
///
/// # Safety
/// `text` is a NUL-terminated string; `out` has room for 79 bytes.
#[no_mangle]
pub unsafe extern "C" fn o705_ft8_encode(text: *const c_char, out: *mut u8) -> c_int {
    if text.is_null() || out.is_null() {
        return -1;
    }
    let Ok(t) = unsafe { CStr::from_ptr(text) }.to_str() else {
        return -1;
    };
    let Ok(p) = ft8::message::pack(t) else {
        return -1;
    };
    let sym = ft8::symbols(&p);
    unsafe { core::ptr::copy_nonoverlapping(sym.as_ptr(), out, sym.len()) };
    0
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn encode_then_receive_through_the_c_functions() {
        let mut sym = [0u8; 79];
        assert_eq!(unsafe { o705_ft8_encode(c"CQ W1BAW FN42".as_ptr(), sym.as_mut_ptr()) }, 0);
        assert!(sym.iter().all(|&s| s < 8));
        assert_eq!(unsafe { o705_ft8_encode(c"THIS IS WAY TOO LONG FOR FT8".as_ptr(), sym.as_mut_ptr()) }, -1);
        assert_eq!(unsafe { o705_ft8_encode(core::ptr::null(), sym.as_mut_ptr()) }, -1);

        unsafe { o705_ft8_encode(c"CQ W1BAW FN42".as_ptr(), sym.as_mut_ptr()) };
        let mut audio = vec![0i16; 15 * 12_000];
        let mut phase = 0.0f64;
        for (k, &t) in sym.iter().enumerate() {
            let w = 2.0 * std::f64::consts::PI * (1000.0 + 6.25 * t as f64) / 12_000.0;
            for i in 0..1920 {
                audio[6000 + k * 1920 + i] = (3000.0 * phase.sin()) as i16;
                phase += w;
            }
        }
        std::thread::Builder::new()
            .stack_size(16 << 20)
            .spawn(move || {
                o705_ft8_start();
                for c in audio.chunks(777) {
                    unsafe { o705_ft8_push(c.as_ptr(), c.len() as u32) };
                }
                assert!(o705_ft8_ms() >= 14_000);
                assert_eq!(o705_ft8_finish(), 1);
                let mut sp = core::mem::MaybeUninit::<Ft8Spot>::uninit();
                assert_eq!(unsafe { o705_ft8_spot(0, sp.as_mut_ptr()) }, 0);
                let sp = unsafe { sp.assume_init() };
                assert_eq!(&sp.text[..14], b"CQ W1BAW FN42\0");
                assert!((sp.freq_dhz - 10_000).abs() <= 35, "{}", sp.freq_dhz);
                assert!(sp.dt_ds.abs() <= 1, "{}", sp.dt_ds);
                let none = core::ptr::NonNull::<Ft8Spot>::dangling().as_ptr();
                assert_eq!(unsafe { o705_ft8_spot(1, none) }, -1);
                assert_eq!(unsafe { o705_ft8_spot(-1, none) }, -1);
            })
            .unwrap()
            .join()
            .unwrap();
    }
}

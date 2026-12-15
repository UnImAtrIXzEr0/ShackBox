//! C interface for FT8 receive, symbol encoding and transmit (see `include/open705_ft8.h`).
//!
//! 12 kHz audio is pushed in from the start of every 15 s slot
//! (UTC seconds 0, 15, 30, 45); at the end of the slot `o705_ft8_finish()`
//! decodes. The receiver is about 750 KB of static memory. Integers and
//! pointers only; one task.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, CStr};
use ft8::modulator::{self, Modulator};
use ft8::rx::{Receiver, Spot, MAX_SPOTS};

/// Frequency samples per mic sample (Open705 `LINK_TX_PER`).
pub const LINK_TX_PER: usize = 3;

/// Receive state. All zeros at start, so it lives in .bss and costs no flash.
struct Rx {
    rx: Receiver,
    spots: [Option<Spot>; MAX_SPOTS],
    n: usize,
}

/// Transmit state. Kept apart from the receiver: the modulator starts out
/// "finished" (a non-zero value), which would move everything it shares a
/// static with from .bss into .data, and 400 kB into the firmware image.
struct Tx {
    tx: Modulator,
    have_message: bool,
    symbols: [u8; ft8::SYMBOLS],
}

struct GlobalRx(UnsafeCell<Rx>);
struct GlobalTx(UnsafeCell<Tx>);
// One task only.
unsafe impl Sync for GlobalRx {}
unsafe impl Sync for GlobalTx {}

static RX: GlobalRx = GlobalRx(UnsafeCell::new(Rx {
    rx: Receiver::new(),
    spots: [None; MAX_SPOTS],
    n: 0,
}));

static TX: GlobalTx = GlobalTx(UnsafeCell::new(Tx {
    tx: Modulator::new(),
    have_message: false,
    symbols: [0; ft8::SYMBOLS],
}));

fn st() -> &'static mut Rx {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *RX.0.get() }
}

fn txs() -> &'static mut Tx {
    // SAFETY: single task, no re-entry.
    unsafe { &mut *TX.0.get() }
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

/// The quick look: one round only, a third of the work and about 70% of the
/// decodes. For when a reply must be ready soon after the slot ends. Call
/// this or `o705_ft8_finish`, once per slot, not both.
#[no_mangle]
pub extern "C" fn o705_ft8_finish_fast() -> c_int {
    let s = st();
    let mut out = [None; MAX_SPOTS];
    let n = s.rx.finish_passes(&mut out, 1);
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

// ---- transmit -----------------------------------------------------------------

/// Set the message to send, as `o705_ft8_encode` takes it. 0, or -1 if it
/// cannot be sent (the previous message is kept).
///
/// # Safety
/// `text` is a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn o705_ft8_set_message(text: *const c_char) -> c_int {
    let mut sym = [0u8; ft8::SYMBOLS];
    if unsafe { o705_ft8_encode(text, sym.as_mut_ptr()) } != 0 {
        return -1;
    }
    let s = txs();
    s.symbols = sym;
    s.have_message = true;
    0
}

/// Audio frequency of the lowest tone above the dial frequency, Hz
/// (0..3000). The eight tones span 44 Hz.
#[no_mangle]
pub extern "C" fn o705_ft8_set_offset_hz(hz: c_int) {
    txs().tx.set_offset_hz(hz);
}

/// Seconds from `unix_seconds` (UTC) to the next 15 s slot start. 0 if it
/// is that second now. Start sending 0.5 s after the slot starts.
#[no_mangle]
pub extern "C" fn o705_ft8_seconds_to_slot(unix_seconds: u32) -> u32 {
    modulator::seconds_to_slot(unix_seconds)
}

/// Symbols sent so far in this transmission (0..=79).
#[no_mangle]
pub extern "C" fn o705_ft8_symbols_sent() -> c_int {
    txs().tx.symbols_sent() as c_int
}

/// 1 while a transmission is going out.
#[no_mangle]
pub extern "C" fn o705_ft8_tx_pending() -> c_int {
    txs().tx.busy() as c_int
}

/// Begin the transmission from symbol 0. Without a message set, nothing
/// is sent (`tx_sample` returns 0 at once).
#[no_mangle]
pub extern "C" fn o705_ft8_tx_start() {
    let s = txs();
    if s.have_message {
        let syms = s.symbols;
        s.tx.start(&syms);
    } else {
        s.tx.abort();
    }
}

/// One mic sample in (not used); `LINK_TX_PER` frequency samples out, Q15
/// of 4000 Hz. Returns 1 while sending and 0 once the 79 symbols are out
/// (303360 samples, so it ends on a whole call).
///
/// # Safety
/// `out` points to `LINK_TX_PER` samples.
#[no_mangle]
pub unsafe extern "C" fn o705_ft8_tx_sample(_mic: i16, out: *mut i16) -> c_int {
    if out.is_null() {
        return 0;
    }
    let o = unsafe { core::slice::from_raw_parts_mut(out, LINK_TX_PER) };
    let m = &mut txs().tx;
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
pub extern "C" fn o705_ft8_tx_stop() {
    txs().tx.abort();
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::Mutex;
    static TX_LOCK: Mutex<()> = Mutex::new(());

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

    #[test]
    fn transmit_sends_the_message_and_ends() {
        let _g = TX_LOCK.lock().unwrap();
        o705_ft8_tx_stop();
        assert_eq!(unsafe { o705_ft8_set_message(c"THIS IS WAY TOO LONG FOR FT8".as_ptr()) }, -1);
        assert_eq!(unsafe { o705_ft8_set_message(c"CQ W1BAW FN42".as_ptr()) }, 0);
        o705_ft8_tx_start();
        assert_eq!(o705_ft8_tx_pending(), 1);
        let mut out = [0i16; 3];
        let mut calls = 0u32;
        while unsafe { o705_ft8_tx_sample(0, out.as_mut_ptr()) } == 1 {
            calls += 1;
        }
        assert_eq!(calls * 3, modulator::TOTAL_SAMPLES);
        assert_eq!(o705_ft8_symbols_sent(), 79);
        assert_eq!(o705_ft8_tx_pending(), 0);
        o705_ft8_tx_start();
        o705_ft8_tx_stop();
        assert_eq!(unsafe { o705_ft8_tx_sample(0, out.as_mut_ptr()) }, 0);
    }
}

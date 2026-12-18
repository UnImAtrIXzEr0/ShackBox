//! C interface for DSB and ISB (see `include/shackbox_sideband.h`).
//!
//! No static state: the caller gives the memory (`sbx_sideband_rx_bytes()`
//! or `sbx_sideband_tx_bytes()` bytes, 8-byte aligned; heap while the page
//! is open), the receiver or modulator is built in place in it (zero-filled,
//! never on the stack), and that pointer is the handle for every later call.
//! A handle is checked by a tag word and its mode, so a wrong or unbuilt
//! pointer makes calls return an error instead of using junk. Integers and
//! pointers only.
//!
//! TRANSMIT IS LIBRARY ONLY: the `tx` functions compute I/Q samples and key
//! nothing. Any firmware use must go through the transmit switch (OFF by
//! default), the maximum power cap, the SWR trip and the watchdog.

use core::ffi::{c_int, c_void};
use sideband::{Band, Mode, Rx, Tx};

const RX_TAG: u32 = 0x5342_5258; // "SBRX"
const TX_TAG: u32 = 0x5342_5458; // "SBTX"

#[repr(C)]
struct RxBox {
    tag: u32,
    swap: bool,
    rx: Rx,
}

#[repr(C)]
struct TxBox {
    tag: u32,
    tx: Tx,
}

/// Build a `T` (valid when all zero) in the caller's memory.
///
/// # Safety
/// `mem` must be null or point to `bytes` writable bytes.
unsafe fn place<T>(mem: *mut c_void, bytes: u32) -> Option<&'static mut T> {
    let need = core::mem::size_of::<T>();
    if mem.is_null()
        || (bytes as usize) < need
        || !(mem as usize).is_multiple_of(core::mem::align_of::<T>())
    {
        return None;
    }
    let p = mem.cast::<T>();
    // SAFETY: room and alignment checked; RxBox and TxBox are valid all
    // zero (integers, floats, bools, `repr(u8)` Mode whose zero is Dsb).
    unsafe {
        core::ptr::write_bytes(mem.cast::<u8>(), 0, need);
        Some(&mut *p)
    }
}

fn rx<'a>(h: *mut c_void) -> Option<&'a mut RxBox> {
    if h.is_null() || !(h as usize).is_multiple_of(core::mem::align_of::<RxBox>()) {
        return None;
    }
    // SAFETY: the caller passes a handle from an rx init (checked by tag).
    let b = unsafe { &mut *h.cast::<RxBox>() };
    (b.tag == RX_TAG).then_some(b)
}

fn tx<'a>(h: *mut c_void) -> Option<&'a mut TxBox> {
    if h.is_null() || !(h as usize).is_multiple_of(core::mem::align_of::<TxBox>()) {
        return None;
    }
    // SAFETY: as for `rx`.
    let b = unsafe { &mut *h.cast::<TxBox>() };
    (b.tag == TX_TAG).then_some(b)
}

/// Bytes a receiver needs.
#[no_mangle]
pub extern "C" fn sbx_sideband_rx_bytes() -> u32 {
    u32::try_from(core::mem::size_of::<RxBox>()).unwrap_or(u32::MAX)
}

/// Bytes a modulator needs.
#[no_mangle]
pub extern "C" fn sbx_sideband_tx_bytes() -> u32 {
    u32::try_from(core::mem::size_of::<TxBox>()).unwrap_or(u32::MAX)
}

fn rx_init(mem: *mut c_void, bytes: u32, rate: c_int, mode: Mode) -> c_int {
    // SAFETY: the caller's buffer, per the header.
    let Some(b) = (unsafe { place::<RxBox>(mem, bytes) }) else {
        return 0;
    };
    let ok = u32::try_from(rate).is_ok_and(|r| b.rx.configure(r, mode).is_ok());
    b.tag = if ok { RX_TAG } else { 0 };
    c_int::from(ok)
}

fn tx_init(mem: *mut c_void, bytes: u32, rate: c_int, mode: Mode) -> c_int {
    // SAFETY: the caller's buffer, per the header.
    let Some(b) = (unsafe { place::<TxBox>(mem, bytes) }) else {
        return 0;
    };
    let ok = u32::try_from(rate).is_ok_and(|r| b.tx.configure(r, mode).is_ok());
    b.tag = if ok { TX_TAG } else { 0 };
    c_int::from(ok)
}

/// Build a DSB receiver in `mem` at `rate` (12000, 24000, 48000). 1 if done.
/// # Safety
/// `mem` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_rx_init(mem: *mut c_void, bytes: u32, rate: c_int) -> c_int {
    rx_init(mem, bytes, rate, Mode::Dsb)
}

/// Build an ISB receiver in `mem`. 1 if done.
/// # Safety
/// `mem` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_isb_rx_init(mem: *mut c_void, bytes: u32, rate: c_int) -> c_int {
    rx_init(mem, bytes, rate, Mode::Isb)
}

/// Build a DSB modulator in `mem`. 1 if done.
/// # Safety
/// `mem` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_tx_init(mem: *mut c_void, bytes: u32, rate: c_int) -> c_int {
    tx_init(mem, bytes, rate, Mode::Dsb)
}

/// Build an ISB modulator in `mem`. 1 if done.
/// # Safety
/// `mem` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_isb_tx_init(mem: *mut c_void, bytes: u32, rate: c_int) -> c_int {
    tx_init(mem, bytes, rate, Mode::Isb)
}

fn band(lo: c_int, hi: c_int) -> Option<Band> {
    Some(Band {
        lo: u32::try_from(lo).ok()?,
        hi: u32::try_from(hi).ok()?,
    })
}

/// Audio band of each sideband in Hz (default 300..2700). 1 if taken.
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_sideband_rx_set_band(h: *mut c_void, lo: c_int, hi: c_int) -> c_int {
    let ok = rx(h)
        .zip(band(lo, hi))
        .is_some_and(|(b, band)| b.rx.set_band(band).is_ok());
    c_int::from(ok)
}

/// As above for a modulator.
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_sideband_tx_set_band(h: *mut c_void, lo: c_int, hi: c_int) -> c_int {
    let ok = tx(h)
        .zip(band(lo, hi))
        .is_some_and(|(b, band)| b.tx.set_band(band).is_ok());
    c_int::from(ok)
}

/// DSB: carrier tracking on (1, the default) or off. 1 if taken.
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_rx_set_costas(h: *mut c_void, on: c_int) -> c_int {
    match rx(h) {
        Some(b) if b.rx.mode() == Mode::Dsb => {
            b.rx.set_costas(on != 0);
            1
        }
        _ => 0,
    }
}

/// DSB: carrier frequency error found, in millihertz (0 for a bad handle).
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_rx_offset_mhz(h: *mut c_void) -> c_int {
    rx(h).map_or(0, |b| libm::roundf(b.rx.offset_hz() * 1000.0) as c_int)
}

/// DSB: lock measure in percent, -100..100 (see the header).
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_rx_lock_pct(h: *mut c_void) -> c_int {
    rx(h).map_or(0, |b| libm::roundf(b.rx.lock() * 100.0) as c_int)
}

/// ISB: 1 puts upper on the left, 0 (default) lower left and upper right.
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_isb_rx_set_swap(h: *mut c_void, swap: c_int) -> c_int {
    match rx(h) {
        Some(b) if b.rx.mode() == Mode::Isb => {
            b.swap = swap != 0;
            1
        }
        _ => 0,
    }
}

/// Make a slice from C's pointer and count (None for null or negative).
///
/// # Safety
/// `p` must point to `n` readable values when not null.
unsafe fn sl<'a, T>(p: *const T, n: usize) -> Option<&'a [T]> {
    // SAFETY: per the function's contract.
    (!p.is_null()).then(|| unsafe { core::slice::from_raw_parts(p, n) })
}

/// # Safety
/// As `sl`, writable.
unsafe fn sl_mut<'a, T>(p: *mut T, n: usize) -> Option<&'a mut [T]> {
    // SAFETY: per the function's contract.
    (!p.is_null()).then(|| unsafe { core::slice::from_raw_parts_mut(p, n) })
}

fn count(n: c_int, per: usize) -> Option<usize> {
    usize::try_from(n).ok()?.checked_mul(per)
}

/// DSB: `n` complex samples (interleaved I, Q, Q15) in, `n` audio samples
/// out. Returns `n`, or -1 (bad handle, not DSB, bad pointer or count).
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_rx_process(
    h: *mut c_void,
    iq: *const i16,
    n: c_int,
    out: *mut i16,
) -> c_int {
    let Some(b) = rx(h).filter(|b| b.rx.mode() == Mode::Dsb) else {
        return -1;
    };
    let (Some(ni), Some(no)) = (count(n, 2), count(n, 1)) else {
        return -1;
    };
    // SAFETY: the caller's buffers of the stated sizes.
    let (Some(iq), Some(out)) = (unsafe { sl(iq, ni) }, unsafe { sl_mut(out, no) }) else {
        return -1;
    };
    c_int::try_from(b.rx.process_q15(iq, out)).unwrap_or(-1)
}

/// ISB: `n` complex samples in, `n` stereo pairs out (left, right).
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_isb_rx_process(
    h: *mut c_void,
    iq: *const i16,
    n: c_int,
    stereo: *mut i16,
) -> c_int {
    let Some(b) = rx(h).filter(|b| b.rx.mode() == Mode::Isb) else {
        return -1;
    };
    let Some(ni) = count(n, 2) else { return -1 };
    // SAFETY: the caller's buffers of the stated sizes.
    let (Some(iq), Some(out)) = (unsafe { sl(iq, ni) }, unsafe { sl_mut(stereo, ni) }) else {
        return -1;
    };
    let mut done: c_int = 0;
    for (pair, o) in iq.chunks_exact(2).zip(out.chunks_exact_mut(2)) {
        let (Some(&i), Some(&q)) = (pair.first(), pair.get(1)) else {
            break;
        };
        let (up, lo) = b.rx.process(f32::from(i) / 32768.0, f32::from(q) / 32768.0);
        let (l, r) = if b.swap { (up, lo) } else { (lo, up) };
        if let [a, c] = o {
            *a = sideband::to_q15(l);
            *c = sideband::to_q15(r);
        }
        done += 1;
    }
    done
}

/// DSB: `n` audio samples (Q15) in, `n` complex samples out. LIBRARY ONLY.
/// # Safety
/// `h` must be null or what the header says it is; buffers must hold
/// the stated number of samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_dsb_tx_process(
    h: *mut c_void,
    audio: *const i16,
    n: c_int,
    iq: *mut i16,
) -> c_int {
    let Some(b) = tx(h).filter(|b| b.tx.mode() == Mode::Dsb) else {
        return -1;
    };
    let (Some(na), Some(ni)) = (count(n, 1), count(n, 2)) else {
        return -1;
    };
    // SAFETY: the caller's buffers of the stated sizes.
    let (Some(a), Some(o)) = (unsafe { sl(audio, na) }, unsafe { sl_mut(iq, ni) }) else {
        return -1;
    };
    c_int::try_from(b.tx.process_q15(a, &[], o)).unwrap_or(-1)
}

/// ISB: `n` samples of upper and of lower audio in, `n` complex samples
/// out (each channel at half level). LIBRARY ONLY.
/// # Safety
/// `h` must be null or a modulator handle; buffers must hold `n` samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_isb_tx_process(
    h: *mut c_void,
    upper: *const i16,
    lower: *const i16,
    n: c_int,
    iq: *mut i16,
) -> c_int {
    let Some(b) = tx(h).filter(|b| b.tx.mode() == Mode::Isb) else {
        return -1;
    };
    let (Some(na), Some(ni)) = (count(n, 1), count(n, 2)) else {
        return -1;
    };
    // SAFETY: the caller's buffers of the stated sizes.
    let (Some(u), Some(l), Some(o)) =
        (unsafe { sl(upper, na) }, unsafe { sl(lower, na) }, unsafe {
            sl_mut(iq, ni)
        })
    else {
        return -1;
    };
    c_int::try_from(b.tx.process_q15(u, l, o)).unwrap_or(-1)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn buf(bytes: u32) -> Vec<u64> {
        vec![0u64; (bytes as usize).div_ceil(8)]
    }

    #[test]
    fn handles_are_checked() {
        unsafe {
            let n = sbx_sideband_rx_bytes();
            let mut m = buf(n);
            let p = m.as_mut_ptr().cast::<c_void>();
            assert_eq!(sbx_dsb_rx_init(p, n - 1, 12_000), 0);
            assert_eq!(sbx_dsb_rx_init(core::ptr::null_mut(), n, 12_000), 0);
            assert_eq!(sbx_dsb_rx_init(p, n, 11_025), 0);
            let mut out = [0i16; 4];
            // A failed init leaves no usable handle.
            assert_eq!(
                sbx_dsb_rx_process(p, [0i16; 8].as_ptr(), 4, out.as_mut_ptr()),
                -1
            );
            assert_eq!(sbx_dsb_rx_init(p, n, 12_000), 1);
            assert_eq!(
                sbx_dsb_rx_process(p, [0i16; 8].as_ptr(), 4, out.as_mut_ptr()),
                4
            );
            // Wrong mode, wrong kind, bad counts and pointers.
            assert_eq!(
                sbx_isb_rx_process(p, [0i16; 8].as_ptr(), 4, out.as_mut_ptr()),
                -1
            );
            assert_eq!(
                sbx_dsb_tx_process(p, [0i16; 4].as_ptr(), 4, out.as_mut_ptr()),
                -1
            );
            assert_eq!(
                sbx_dsb_rx_process(p, [0i16; 8].as_ptr(), -1, out.as_mut_ptr()),
                -1
            );
            assert_eq!(
                sbx_dsb_rx_process(p, core::ptr::null(), 4, out.as_mut_ptr()),
                -1
            );
            assert_eq!(sbx_isb_rx_set_swap(p, 1), 0);
            assert_eq!(sbx_sideband_rx_set_band(p, 300, 2400), 1);
            assert_eq!(sbx_sideband_rx_set_band(p, 300, 400), 0);
            assert_eq!(sbx_sideband_rx_set_band(p, -1, 400), 0);
            assert_eq!(sbx_sideband_tx_set_band(p, 300, 2400), 0);
            let mut u = buf(4);
            assert_eq!(sbx_dsb_rx_set_costas(u.as_mut_ptr().cast(), 1), 0);
        }
    }

    #[test]
    fn isb_through_the_c_calls() {
        unsafe {
            let (nr, nt) = (sbx_sideband_rx_bytes(), sbx_sideband_tx_bytes());
            let (mut mr, mut mt) = (buf(nr), buf(nt));
            let (r, t) = (
                mr.as_mut_ptr().cast::<c_void>(),
                mt.as_mut_ptr().cast::<c_void>(),
            );
            assert_eq!(sbx_isb_rx_init(r, nr, 12_000), 1);
            assert_eq!(sbx_isb_tx_init(t, nt, 12_000), 1);
            let len = 12_000usize;
            let up: Vec<i16> = (0..len)
                .map(|k| {
                    (20000.0 * (2.0 * std::f64::consts::PI * 700.0 * k as f64 / 12e3).sin()) as i16
                })
                .collect();
            let lo = vec![0i16; len];
            let mut iq = vec![0i16; 2 * len];
            assert_eq!(
                sbx_isb_tx_process(t, up.as_ptr(), lo.as_ptr(), len as c_int, iq.as_mut_ptr()),
                len as c_int
            );
            let mut st = vec![0i16; 2 * len];
            assert_eq!(
                sbx_isb_rx_process(r, iq.as_ptr(), len as c_int, st.as_mut_ptr()),
                len as c_int
            );
            let tail = &st[len..];
            let left: f64 = tail.chunks(2).map(|p| (p[0] as f64).powi(2)).sum();
            let right: f64 = tail.chunks(2).map(|p| (p[1] as f64).powi(2)).sum();
            // Upper audio comes out on the right, about 60 dB above the left.
            assert!(right > 1e6 * left.max(1.0), "left {left} right {right}");
            assert_eq!(sbx_isb_rx_set_swap(r, 1), 1);
            assert_eq!(
                sbx_isb_rx_process(r, iq.as_ptr(), len as c_int, st.as_mut_ptr()),
                len as c_int
            );
            let left: f64 = st[len..].chunks(2).map(|p| (p[0] as f64).powi(2)).sum();
            let right: f64 = st[len..].chunks(2).map(|p| (p[1] as f64).powi(2)).sum();
            assert!(left > 1e6 * right.max(1.0));
        }
    }
}

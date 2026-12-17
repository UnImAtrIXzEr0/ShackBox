//! C interface for SSTV: Martin M1/M2, Scottie S1/S2/DX, Robot 36/72,
//! PD90/120/180 (see `include/shackbox_sstv.h`). Receive starts with Martin
//! only, as before; `sbx_sstv_rx_modes` lets the others in.
//!
//! Receive: 12 kHz audio in, callbacks out (start, line, end). Transmit:
//! audio samples out, the picture asked for line by line through a callback.
//! Integers and pointers only; one task.

use core::cell::UnsafeCell;
use core::mem::MaybeUninit;
use core::ffi::c_int;
use sstv::{Decoder, Encoder, Event, Image, Mode};

type StartCb = extern "C" fn(mode: c_int);
type LineCb = extern "C" fn(y: c_int, rgb: *const u8);
type EndCb = extern "C" fn(lost: c_int);
type PicCb = extern "C" fn(y: c_int, rgb: *mut u8);

/// The receiver and its callbacks.
struct Rx {
    dec: Decoder,
    on_start: Option<StartCb>,
    on_line: Option<LineCb>,
    on_end: Option<EndCb>,
}

/// The transmitter and its picture source. Apart from the receiver, so a
/// program that only receives does not link (and pay RAM for) it.
struct Tx {
    enc: Encoder,
    pic: Option<PicCb>,
}

// The states hold some non-zero starting values, which would put them in
// flash (.data). They are built on first use instead, so the statics are
// all zero.
struct Global<T>(UnsafeCell<MaybeUninit<T>>, UnsafeCell<bool>);
// One task only.
unsafe impl<T> Sync for Global<T> {}

static RX: Global<Rx> = Global(UnsafeCell::new(MaybeUninit::uninit()), UnsafeCell::new(false));
static TX: Global<Tx> = Global(UnsafeCell::new(MaybeUninit::uninit()), UnsafeCell::new(false));

fn rx() -> &'static mut Rx {
    // SAFETY: single task, and the callbacks must not call back in.
    unsafe {
        if !*RX.1.get() {
            let mut dec = Decoder::new();
            dec.set_modes(MARTIN_ONLY);
            (*RX.0.get()).write(Rx {
                dec,
                on_start: None,
                on_line: None,
                on_end: None,
            });
            *RX.1.get() = true;
        }
        (*RX.0.get()).assume_init_mut()
    }
}

fn tx() -> &'static mut Tx {
    // SAFETY: single task, and the callback must not call back in.
    unsafe {
        if !*TX.1.get() {
            (*TX.0.get()).write(Tx {
                enc: Encoder::new(),
                pic: None,
            });
            *TX.1.get() = true;
        }
        (*TX.0.get()).assume_init_mut()
    }
}

/// Receive modes at start: Martin M1 and M2 (codes 1, 2), so a caller
/// written for 320 x 256 pictures only ever sees those.
const MARTIN_ONLY: u16 = 0b11;

fn mode_of(code: c_int) -> Option<Mode> {
    u8::try_from(code).ok().and_then(Mode::from_code)
}

/// Choose which modes may start a received picture: bit `code - 1` for each
/// (1 = M1, 2 = M2, 3 = S1, 4 = S2, 5 = SDX, 6 = Robot 36, 7 = Robot 72,
/// 8 = PD90, 9 = PD120, 10 = PD180). At start only M1 and M2 are on.
/// Returns the mask now in force (unknown bits dropped).
#[no_mangle]
pub extern "C" fn sbx_sstv_rx_modes(mask: u32) -> u32 {
    let s = rx();
    s.dec.set_modes((mask & 0xffff) as u16);
    u32::from(s.dec.modes())
}

/// Pixels in a line of `mode` (0 for an unknown mode).
#[no_mangle]
pub extern "C" fn sbx_sstv_width(mode: c_int) -> u32 {
    mode_of(mode).map_or(0, |m| m.width() as u32)
}

/// Lines in a picture of `mode` (0 for an unknown mode).
#[no_mangle]
pub extern "C" fn sbx_sstv_height(mode: c_int) -> u32 {
    mode_of(mode).map_or(0, |m| m.height() as u32)
}

/// Set the receive callbacks (any may be NULL). Does not reset a picture.
#[no_mangle]
pub extern "C" fn sbx_sstv_rx_set(start: Option<StartCb>, line: Option<LineCb>, end: Option<EndCb>) {
    let s = rx();
    s.on_start = start;
    s.on_line = line;
    s.on_end = end;
}

/// Give up any picture in progress and look for a new one.
#[no_mangle]
pub extern "C" fn sbx_sstv_rx_reset() {
    rx().dec.reset();
}

/// 1 while a picture is being received.
#[no_mangle]
pub extern "C" fn sbx_sstv_rx_busy() -> c_int {
    c_int::from(rx().dec.busy())
}

/// Feed `n` samples of 12 kHz audio.
///
/// # Safety
/// `x` must point to `n` readable samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_sstv_rx_push(x: *const i16, n: u32) {
    if x.is_null() {
        return;
    }
    // SAFETY: the caller promises n samples.
    let x = unsafe { core::slice::from_raw_parts(x, n as usize) };
    let s = rx();
    let (a, b, c) = (s.on_start, s.on_line, s.on_end);
    s.dec.push(x, |e| match e {
        Event::Start(m) => {
            if let Some(f) = a {
                f(c_int::from(m.code()));
            }
        }
        Event::Line { y, rgb } => {
            if let Some(f) = b {
                f(c_int::from(y), rgb.as_ptr());
            }
        }
        Event::End => {
            if let Some(f) = c {
                f(0);
            }
        }
        Event::Lost => {
            if let Some(f) = c {
                f(1);
            }
        }
    });
}

struct Pic(Option<PicCb>);
impl Image for Pic {
    fn line(&mut self, y: usize, rgb: &mut [u8]) {
        match self.0 {
            Some(f) => f(y as c_int, rgb.as_mut_ptr()),
            None => rgb.fill(0),
        }
    }
}

/// Start sending a picture: `mode` a code as in `sbx_sstv_rx_modes`; `rate`
/// the sample rate wanted (8000..48000); `picture(y, rgb)` fills line y with
/// `sbx_sstv_width(mode)` pixels of R, G, B (3 bytes each) when asked. 1 if
/// started, 0 if not.
#[no_mangle]
pub extern "C" fn sbx_sstv_tx_start(mode: c_int, rate: u32, picture: Option<PicCb>) -> c_int {
    let (Some(m), Some(p)) = (mode_of(mode), picture) else {
        return 0;
    };
    let s = tx();
    s.pic = Some(p);
    c_int::from(s.enc.start(m, rate))
}

/// Fill `out` with up to `n` samples; returns how many (0 when the picture is
/// finished or none was started).
///
/// # Safety
/// `out` must point to `n` writable samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_sstv_tx_read(out: *mut i16, n: u32) -> u32 {
    if out.is_null() {
        return 0;
    }
    // SAFETY: the caller promises n samples.
    let out = unsafe { core::slice::from_raw_parts_mut(out, n as usize) };
    let s = tx();
    let mut img = Pic(s.pic);
    let mut k = 0;
    for o in out.iter_mut() {
        match s.enc.next_sample(&mut img) {
            Some(v) => {
                *o = v;
                k += 1;
            }
            None => break,
        }
    }
    k
}

/// Seconds of a whole picture in `mode` (0 for an unknown mode).
#[no_mangle]
pub extern "C" fn sbx_sstv_seconds(mode: c_int) -> u32 {
    mode_of(mode).map_or(0, Mode::picture_seconds)
}

#[cfg(test)]
mod tests {
    use super::*;
    use core::sync::atomic::{AtomicU32, Ordering::Relaxed};

    static STARTS: AtomicU32 = AtomicU32::new(0);
    static LINES: AtomicU32 = AtomicU32::new(0);
    static ENDS: AtomicU32 = AtomicU32::new(0);
    static BAD: AtomicU32 = AtomicU32::new(0);

    extern "C" fn on_start(mode: c_int) {
        assert_eq!(mode, 2);
        STARTS.fetch_add(1, Relaxed);
    }
    extern "C" fn on_line(y: c_int, rgb: *const u8) {
        // SAFETY: the decoder passes 960 bytes.
        let px = unsafe { core::slice::from_raw_parts(rgb, 960) };
        // The picture is a green ramp down the picture; allow the receiver's
        // small error but not a wrong line number.
        let want = y;
        let g = i32::from(px[3 * 160 + 1]);
        if (g - want).abs() > 12 && y > 2 {
            BAD.fetch_add(1, Relaxed);
        }
        LINES.fetch_add(1, Relaxed);
    }
    extern "C" fn on_end(lost: c_int) {
        assert_eq!(lost, 0);
        ENDS.fetch_add(1, Relaxed);
    }
    extern "C" fn picture(y: c_int, rgb: *mut u8) {
        // SAFETY: the encoder passes 960 bytes.
        let px = unsafe { core::slice::from_raw_parts_mut(rgb, 960) };
        for x in 0..320 {
            px[x * 3] = (x * 255 / 319) as u8;
            px[x * 3 + 1] = y as u8;
            px[x * 3 + 2] = 128;
        }
    }

    #[test]
    fn a_picture_goes_out_and_comes_back_through_the_c_interface() {
        assert_eq!(sbx_sstv_tx_start(11, 12_000, Some(picture)), 0, "unknown mode");
        assert_eq!(sbx_sstv_tx_start(0, 12_000, Some(picture)), 0, "unknown mode");
        assert_eq!(sbx_sstv_tx_start(2, 12_000, None), 0, "no picture callback");
        assert_eq!(sbx_sstv_seconds(2), Mode::M2.picture_seconds());
        assert_eq!(sbx_sstv_tx_start(2, 12_000, Some(picture)), 1);
        sbx_sstv_rx_set(Some(on_start), Some(on_line), Some(on_end));
        sbx_sstv_rx_reset();
        let mut buf = [0i16; 512];
        loop {
            // SAFETY: buf is 512 samples.
            let n = unsafe { sbx_sstv_tx_read(buf.as_mut_ptr(), 512) };
            if n == 0 {
                break;
            }
            // SAFETY: n samples are valid.
            unsafe { sbx_sstv_rx_push(buf.as_ptr(), n) };
        }
        // The tail a real transmission has.
        let tail = [0i16; 600];
        // SAFETY: 600 samples.
        unsafe { sbx_sstv_rx_push(tail.as_ptr(), 600) };
        assert_eq!(STARTS.load(Relaxed), 1);
        assert_eq!(LINES.load(Relaxed), 256);
        assert_eq!(ENDS.load(Relaxed), 1);
        assert_eq!(BAD.load(Relaxed), 0);
        assert_eq!(sbx_sstv_rx_busy(), 0);
        // SAFETY: null is refused.
        assert_eq!(unsafe { sbx_sstv_tx_read(core::ptr::null_mut(), 4) }, 0);

        // Robot 36 (code 6) is not received until it is enabled: a caller
        // written for Martin's 320 x 256 never sees it.
        let send = |mode: c_int| {
            assert_eq!(sbx_sstv_tx_start(mode, 12_000, Some(picture)), 1);
            let mut buf = [0i16; 512];
            loop {
                // SAFETY: buf is 512 samples.
                let n = unsafe { sbx_sstv_tx_read(buf.as_mut_ptr(), 512) };
                if n == 0 {
                    break;
                }
                // SAFETY: n samples are valid.
                unsafe { sbx_sstv_rx_push(buf.as_ptr(), n) };
            }
            // SAFETY: 600 samples.
            unsafe { sbx_sstv_rx_push(tail.as_ptr(), 600) };
        };
        send(6);
        assert_eq!(STARTS.load(Relaxed), 1, "Robot 36 must not start while only Martin is on");
        assert_eq!(sbx_sstv_rx_modes(0xffff_ffff), 0x3ff, "unknown bits dropped");
        sbx_sstv_rx_set(Some(r36_start), Some(r36_line), Some(r36_end));
        send(6);
        assert_eq!(R36.load(Relaxed), 1 + 240 * 2 + 4, "start, 240 good lines, end");
        assert_eq!(sbx_sstv_rx_modes(0b11), 0b11);
    }

    static R36: AtomicU32 = AtomicU32::new(0);
    extern "C" fn r36_start(mode: c_int) {
        if mode == 6 {
            R36.fetch_add(1, Relaxed);
        }
    }
    extern "C" fn r36_line(y: c_int, rgb: *const u8) {
        // SAFETY: the decoder passes 960 bytes for Robot 36.
        let px = unsafe { core::slice::from_raw_parts(rgb, 960) };
        // Green follows the line number (it went through Y, R-Y, B-Y).
        if (0..240).contains(&y) && (i32::from(px[3 * 160 + 1]) - y).abs() <= 12 {
            R36.fetch_add(2, Relaxed);
        }
    }
    extern "C" fn r36_end(lost: c_int) {
        if lost == 0 {
            R36.fetch_add(4, Relaxed);
        }
    }

    #[test]
    fn sizes_and_times_of_every_mode() {
        for code in 1..=10 {
            assert!(sbx_sstv_seconds(code) > 30, "code {code}");
            assert!(matches!(sbx_sstv_width(code), 320 | 640));
            assert!((240..=496).contains(&sbx_sstv_height(code)));
        }
        assert_eq!((sbx_sstv_width(9), sbx_sstv_height(9)), (640, 496));
        assert_eq!((sbx_sstv_width(6), sbx_sstv_height(6)), (320, 240));
        assert_eq!((sbx_sstv_width(11), sbx_sstv_height(0), sbx_sstv_seconds(-1)), (0, 0, 0));
    }
}

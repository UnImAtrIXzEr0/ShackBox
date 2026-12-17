//! C interface for voice memories (see `include/shackbox_voicemem.h`):
//! record PCM to an IMA ADPCM record in pieces, play one back in pieces
//! with its CRC checked, the slot table and a WAV header for export. One
//! recorder and one player; one task; integers and pointers only.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int};
use voicemem::{slot_file, wav_header, Error, Header, Player, Recorder, Slots, HEADER_LEN};

struct St {
    rec: Option<Recorder>,
    play: Option<Player>,
    slots: Slots,
}

struct Global(UnsafeCell<St>);
// One task only.
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(St {
    rec: None,
    play: None,
    slots: Slots::new(),
}));

fn st() -> &'static mut St {
    // SAFETY: one task, no re-entry.
    unsafe { &mut *G.0.get() }
}

fn err_code(e: Error) -> c_int {
    match e {
        Error::Magic => -1,
        Error::Version => -2,
        Error::Codec => -3,
        Error::Field => -4,
        Error::Crc => -5,
        Error::Short => -6,
    }
}

/// Start recording (any recording in progress is dropped). `name` may be
/// NULL (at most 12 characters kept), `mode` is the caller's mode number,
/// `rate` 1..65535 (8000 normally). 1 if started.
///
/// # Safety
/// `name` is NULL or a NUL-terminated string.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_rec_begin(
    name: *const c_char,
    mode: c_int,
    rate: c_int,
    max_samples: u32,
) -> c_int {
    let (Ok(mode), Ok(rate)) = (u8::try_from(mode), u16::try_from(rate)) else {
        return 0;
    };
    if rate == 0 {
        return 0;
    }
    let mut buf = [0u8; 12];
    if !name.is_null() {
        // SAFETY: a C string per the contract; only up to 12 bytes read.
        let s = unsafe { core::ffi::CStr::from_ptr(name) }.to_bytes();
        for (b, &c) in buf.iter_mut().zip(s) {
            *b = c;
        }
    }
    st().rec = Some(Recorder::new(&buf, mode, rate, max_samples));
    1
}

/// Encode `n` samples; data bytes go to `out` (room `cap`). `*taken`
/// (may be NULL) gets the samples used (fewer when `out` or the length
/// limit is reached). Returns the bytes written, -1 if not recording.
///
/// # Safety
/// `pcm` holds `n` samples, `out` room for `cap` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_rec_push(
    pcm: *const i16,
    n: c_int,
    out: *mut u8,
    cap: c_int,
    taken: *mut c_int,
) -> c_int {
    let (Ok(n), Ok(cap)) = (usize::try_from(n), usize::try_from(cap)) else {
        return -1;
    };
    let Some(r) = st().rec.as_mut() else {
        return -1;
    };
    if pcm.is_null() || out.is_null() {
        return -1;
    }
    // SAFETY: per the contract.
    let (pcm, out) = unsafe {
        (
            core::slice::from_raw_parts(pcm, n),
            core::slice::from_raw_parts_mut(out, cap),
        )
    };
    let (t, w) = r.push(pcm, out);
    if !taken.is_null() {
        // SAFETY: the caller's int.
        unsafe { *taken = c_int::try_from(t).unwrap_or(c_int::MAX) };
    }
    c_int::try_from(w).unwrap_or(-1)
}

/// 1 once the length limit is reached.
#[no_mangle]
pub extern "C" fn sbx_vm_rec_full() -> c_int {
    c_int::from(st().rec.as_ref().is_some_and(Recorder::full))
}

/// End the recording: the last data byte (if any) to `tail` (returns 0 or
/// 1, -1 if not recording), and the 40-byte header for the file's start.
///
/// # Safety
/// `tail` room for 1 byte, `header` for 40.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_rec_finish(tail: *mut u8, header: *mut u8) -> c_int {
    if tail.is_null() || header.is_null() {
        return -1;
    }
    let Some(mut r) = st().rec.take() else {
        return -1;
    };
    // SAFETY: per the contract.
    let (t, h) = unsafe {
        (
            core::slice::from_raw_parts_mut(tail, 1),
            core::slice::from_raw_parts_mut(header, HEADER_LEN),
        )
    };
    let (n, hd) = r.finish(t);
    h.copy_from_slice(&hd.to_bytes());
    c_int::try_from(n).unwrap_or(-1)
}

/// Start playing the record whose 40-byte header this is. 0, or -1 magic,
/// -2 version, -3 codec, -4 fields.
///
/// # Safety
/// `header` holds 40 bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_play_begin(header: *const u8) -> c_int {
    if header.is_null() {
        return -6;
    }
    // SAFETY: per the contract.
    let h = unsafe { core::slice::from_raw_parts(header, HEADER_LEN) };
    match Player::new(h) {
        Ok(p) => {
            st().play = Some(p);
            0
        }
        Err(e) => err_code(e),
    }
}

/// Decode the next `n` data bytes into `pcm` (room `cap`, at least 2).
/// `*taken` (may be NULL) gets the bytes used. Returns the samples
/// written, -1 if not playing.
///
/// # Safety
/// `data` holds `n` bytes, `pcm` room for `cap` samples.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_play_push(
    data: *const u8,
    n: c_int,
    taken: *mut c_int,
    pcm: *mut i16,
    cap: c_int,
) -> c_int {
    let (Ok(n), Ok(cap)) = (usize::try_from(n), usize::try_from(cap)) else {
        return -1;
    };
    let Some(p) = st().play.as_mut() else {
        return -1;
    };
    if data.is_null() || pcm.is_null() {
        return -1;
    }
    // SAFETY: per the contract.
    let (d, o) = unsafe {
        (
            core::slice::from_raw_parts(data, n),
            core::slice::from_raw_parts_mut(pcm, cap),
        )
    };
    let (t, w) = p.push(d, o);
    if !taken.is_null() {
        // SAFETY: the caller's int.
        unsafe { *taken = c_int::try_from(t).unwrap_or(c_int::MAX) };
    }
    c_int::try_from(w).unwrap_or(-1)
}

/// Samples and rate of the record playing (0 if none).
#[no_mangle]
pub extern "C" fn sbx_vm_play_samples() -> u32 {
    st().play.as_ref().map_or(0, |p| p.header().samples)
}

#[no_mangle]
pub extern "C" fn sbx_vm_play_rate() -> c_int {
    st().play
        .as_ref()
        .map_or(0, |p| c_int::from(p.header().rate))
}

/// End playing: 0 if all the data came and the CRC is right, -5 CRC,
/// -6 short, -7 not playing.
#[no_mangle]
pub extern "C" fn sbx_vm_play_finish() -> c_int {
    match st().play.take() {
        Some(p) => p.finish().map_or_else(err_code, |()| 0),
        None => -7,
    }
}

/// File name of slot 0..7 (`VMEM1.SBV`..) into `name` (13 bytes with the
/// NUL). 1 if a slot.
///
/// # Safety
/// `name` room for 13 bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_slot_file(slot: c_int, name: *mut c_char) -> c_int {
    let Some(f) = usize::try_from(slot).ok().and_then(slot_file) else {
        return 0;
    };
    if name.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let out = unsafe { core::slice::from_raw_parts_mut(name.cast::<u8>(), 13) };
    if let Some(a) = out.get_mut(..12) {
        a.copy_from_slice(&f);
    }
    if let Some(z) = out.get_mut(12) {
        *z = 0;
    }
    1
}

/// Tell the slot table what slot `slot` holds: the file's 40-byte header,
/// or NULL for none. 1 if the header read (the slot is then used), 0 if it
/// is free now.
///
/// # Safety
/// `header` is NULL or 40 bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_slot_set(slot: c_int, header: *const u8) -> c_int {
    let Ok(i) = usize::try_from(slot) else {
        return 0;
    };
    let h = if header.is_null() {
        None
    } else {
        // SAFETY: per the contract.
        Header::parse(unsafe { core::slice::from_raw_parts(header, HEADER_LEN) }).ok()
    };
    st().slots.set(i, h.as_ref());
    c_int::from(h.is_some() && st().slots.is_used(i))
}

/// The first free slot, -1 if all 8 are used.
#[no_mangle]
pub extern "C" fn sbx_vm_slot_first_free() -> c_int {
    st().slots
        .first_free()
        .and_then(|i| c_int::try_from(i).ok())
        .unwrap_or(-1)
}

/// Length of a slot in milliseconds (0 if free).
#[no_mangle]
pub extern "C" fn sbx_vm_slot_ms(slot: c_int) -> u32 {
    usize::try_from(slot).map_or(0, |i| st().slots.length_ms(i))
}

/// A 44-byte 16-bit mono PCM WAV header for export.
///
/// # Safety
/// `out` room for 44 bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_vm_wav_header(samples: u32, rate: u32, out: *mut u8) {
    if out.is_null() {
        return;
    }
    // SAFETY: per the contract.
    unsafe { core::slice::from_raw_parts_mut(out, 44) }.copy_from_slice(&wav_header(samples, rate));
}

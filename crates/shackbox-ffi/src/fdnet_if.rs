//! C interface for Field Day networked logging (see
//! `include/shackbox_fdnet.h`).
//!
//! One shared log of up to `CAP` entries (about 42 kB) for this station;
//! the firmware carries the messages over Wi-Fi (UDP broadcast) and calls
//! `sbx_fdnet_receive` with each one heard. Integers and pointers only;
//! one task.
//!
//! The log is a static built on first use, or it lives in memory the
//! caller gives instead (see `work`): `sbx_fdnet_work_size`,
//! `sbx_fdnet_work_init`, then the `*_in` functions (each the function of
//! the same name, on that log), then `sbx_fdnet_work_done`. A program that
//! uses only those links none of the static state.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, c_void, CStr};
use core::mem::MaybeUninit;
use fdnet::wire::{entry, handle, status, MSG_MAX};
use fdnet::{Contact, Error, Log, Mode, Text, What};

use crate::work;

/// Entries the shared log holds.
pub const CAP: usize = 1024;

/// The running score (C: `struct sbx_fdnet_tally`).
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct SbxFdTally {
    pub contacts: u32,
    pub dupes: u32,
    pub voided: u32,
    pub points: u32,
    pub cw: u32,
    pub phone: u32,
    pub digital: u32,
    pub entries: u32,
    pub refused: u32,
}

/// One entry for a log screen (C: `struct sbx_fdnet_entry`).
#[repr(C)]
#[derive(Clone, Copy, Debug)]
pub struct SbxFdEntry {
    pub node: i32,
    pub seq: u32,
    /// 0 contact, 1 void.
    pub kind: i32,
    /// For a contact: 1 counts, 0 dupe, -1 struck out.
    pub state: i32,
    pub time: u32,
    pub khz: u32,
    pub mode: i32,
    pub call: [u8; 13],
    pub class: [u8; 5],
    pub section: [u8; 5],
    /// For a void: the entry struck out.
    pub void_node: i32,
    pub void_seq: u32,
}

/// Sends one message (C: `sbx_fdnet_send_fn`).
pub type SendFn = Option<extern "C" fn(ctx: *mut c_void, msg: *const u8, len: c_int)>;

struct Global(UnsafeCell<MaybeUninit<Log<CAP>>>, UnsafeCell<bool>);
// One task only.
unsafe impl Sync for Global {}

// Built on first use, so the static is all zero (no 42 kB in .data).
static ST: Global = Global(UnsafeCell::new(MaybeUninit::uninit()), UnsafeCell::new(false));

/// The static log made afresh in place as node `me` (never on the stack:
/// it is about 42 kB).
fn st_make(me: u8) -> &'static mut Log<CAP> {
    // SAFETY: single task, no re-entry; init_in writes the whole log.
    unsafe {
        let log = Log::init_in(&mut *ST.0.get(), me);
        *ST.1.get() = true;
        log
    }
}

fn st() -> &'static mut Log<CAP> {
    // SAFETY: single task, no re-entry; the flag says init_in made it.
    unsafe {
        if *ST.1.get() {
            (*ST.0.get()).assume_init_mut()
        } else {
            st_make(1)
        }
    }
}

fn err(e: Error) -> c_int {
    match e {
        Error::Full => -1,
        Error::Invalid => -2,
        Error::TooManyNodes => -3,
    }
}

fn text<const N: usize>(p: *const c_char) -> Option<Text<N>> {
    if p.is_null() {
        return None;
    }
    // SAFETY: the caller passes a NUL-terminated string.
    let s = unsafe { CStr::from_ptr(p) };
    Text::new(s.to_bytes())
}

fn contact(time: u32, khz: u32, mode: c_int, call: *const c_char, class: *const c_char, section: *const c_char) -> Option<Contact> {
    Some(Contact {
        time,
        khz,
        mode: Mode::from_code(u8::try_from(mode).ok()?)?,
        call: text(call)?,
        class: text(class)?,
        section: text(section)?,
    })
}

fn put(out: *mut u8, cap: c_int, f: impl FnOnce(&mut [u8]) -> Option<usize>) -> c_int {
    if out.is_null() || cap <= 0 {
        return -4;
    }
    // SAFETY: `out` points to `cap` bytes (checked non-null above).
    let o = unsafe { core::slice::from_raw_parts_mut(out, cap as usize) };
    f(o).map_or(-4, |n| n as c_int)
}

// ----------------------------------- the calls, on whichever log is given

fn node_of(node: c_int) -> Option<u8> {
    u8::try_from(node).ok().filter(|&n| n != 0)
}

fn do_log(log: &mut Log<CAP>, c: Option<Contact>, out: *mut u8, cap: c_int) -> c_int {
    let Some(c) = c else { return -2 };
    match log.log(c) {
        Ok(e) => put(out, cap, |o| entry(log.me(), &e, o)),
        Err(e) => err(e),
    }
}

fn do_void(log: &mut Log<CAP>, node: c_int, seq: u32, out: *mut u8, cap: c_int) -> c_int {
    let Ok(n) = u8::try_from(node) else { return -2 };
    match log.void(n, seq) {
        Ok(e) => put(out, cap, |o| entry(log.me(), &e, o)),
        Err(e) => err(e),
    }
}

fn do_status(log: &Log<CAP>, out: *mut u8, cap: c_int) -> c_int {
    put(out, cap, |o| status(log, o))
}

/// # Safety
/// `msg` is null or points to `len` bytes.
unsafe fn do_receive(log: &mut Log<CAP>, msg: *const u8, len: c_int, send: SendFn, ctx: *mut c_void) {
    if msg.is_null() || len <= 0 || len > 255 {
        return;
    }
    // SAFETY: `msg` points to `len` bytes.
    let m = unsafe { core::slice::from_raw_parts(msg, len as usize) };
    handle(log, m, &mut |b: &[u8]| {
        if let Some(f) = send {
            f(ctx, b.as_ptr(), b.len() as c_int);
        }
    });
}

fn do_is_dupe(log: &Log<CAP>, khz: u32, mode: c_int, call: *const c_char) -> c_int {
    let class = c"X".as_ptr();
    let Some(c) = contact(0, khz, mode, call, class, class) else { return -2 };
    log.is_dupe(&c) as c_int
}

/// # Safety
/// `out` is null or points to one `struct sbx_fdnet_tally`.
unsafe fn do_tally(log: &Log<CAP>, out: *mut SbxFdTally) {
    if out.is_null() {
        return;
    }
    let t = log.tally();
    let v = SbxFdTally {
        contacts: t.contacts,
        dupes: t.dupes,
        voided: t.voided,
        points: t.points,
        cw: t.by_mode[0],
        phone: t.by_mode[1],
        digital: t.by_mode[2],
        entries: log.len() as u32,
        refused: log.refused,
    };
    // SAFETY: `out` is non-null and points to one struct.
    unsafe { *out = v };
}

fn copy(dst: &mut [u8], s: &[u8]) {
    let room = dst.len().saturating_sub(1);
    for (d, c) in dst.iter_mut().zip(s.iter()).take(room) {
        *d = *c;
    }
}

/// # Safety
/// `out` is null or points to one `struct sbx_fdnet_entry`.
unsafe fn do_entry(log: &Log<CAP>, i: c_int, out: *mut SbxFdEntry) -> c_int {
    if out.is_null() || i < 0 {
        return 0;
    }
    let Some(e) = log.entries().nth(i as usize).copied() else { return 0 };
    let mut v = SbxFdEntry {
        node: e.node as i32,
        seq: e.seq,
        kind: 0,
        state: -1,
        time: 0,
        khz: 0,
        mode: 0,
        call: [0; 13],
        class: [0; 5],
        section: [0; 5],
        void_node: 0,
        void_seq: 0,
    };
    match e.what {
        What::Contact(c) => {
            v.state = match log.counts(&e) {
                Some(true) => 1,
                Some(false) => 0,
                None => -1,
            };
            v.time = c.time;
            v.khz = c.khz;
            v.mode = c.mode.code() as i32;
            copy(&mut v.call, c.call.as_bytes());
            copy(&mut v.class, c.class.as_bytes());
            copy(&mut v.section, c.section.as_bytes());
        }
        What::Void { node, seq } => {
            v.kind = 1;
            v.void_node = node as i32;
            v.void_seq = seq;
        }
    }
    // SAFETY: `out` is non-null and points to one struct.
    unsafe { *out = v };
    1
}

// ------------------------------------------------------ the static log

/// Start an empty shared log as node `node` (1..255): 0, or -2.
#[no_mangle]
pub extern "C" fn sbx_fdnet_init(node: c_int) -> c_int {
    let Some(n) = node_of(node) else { return -2 };
    st_make(n);
    0
}

/// Log a contact made here (mode 0 CW, 1 phone, 2 digital; text upper or
/// lower case, letters, digits and '/'); the message to broadcast goes to
/// `out`. Its length, or -1 log full, -2 invalid, -4 `out` too small.
///
/// # Safety
/// The strings are NUL-terminated; `out` points to `cap` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_log(
    time: u32,
    khz: u32,
    mode: c_int,
    call: *const c_char,
    class: *const c_char,
    section: *const c_char,
    out: *mut u8,
    cap: c_int,
) -> c_int {
    do_log(st(), contact(time, khz, mode, call, class, section), out, cap)
}

/// Strike out entry `seq` of `node`; the message to broadcast goes to
/// `out`. Its length, or a negative error as for `sbx_fdnet_log`.
///
/// # Safety
/// `out` points to `cap` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_void(node: c_int, seq: u32, out: *mut u8, cap: c_int) -> c_int {
    do_void(st(), node, seq, out, cap)
}

/// This node's STATUS message (broadcast it every few seconds). Its
/// length, or -4.
///
/// # Safety
/// `out` points to `cap` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_status(out: *mut u8, cap: c_int) -> c_int {
    do_status(st(), out, cap)
}

/// A message heard from the network; `send` is called with each answer to
/// broadcast (it may be NULL to stay silent).
///
/// # Safety
/// `msg` points to `len` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_receive(msg: *const u8, len: c_int, send: SendFn, ctx: *mut c_void) {
    // SAFETY: as the caller promises.
    unsafe { do_receive(st(), msg, len, send, ctx) }
}

/// Would this contact be a dupe in the shared log now? 1, 0, or -2.
///
/// # Safety
/// `call` is NUL-terminated.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_is_dupe(khz: u32, mode: c_int, call: *const c_char) -> c_int {
    do_is_dupe(st(), khz, mode, call)
}

/// The running score.
///
/// # Safety
/// `out` points to one `struct sbx_fdnet_tally`.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_tally(out: *mut SbxFdTally) {
    // SAFETY: as the caller promises.
    unsafe { do_tally(st(), out) }
}

/// Entry `i` (0 .. entries - 1, in arrival order): 1 if it was filled
/// in, 0 if there is no such entry.
///
/// # Safety
/// `out` points to one `struct sbx_fdnet_entry`.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_entry(i: c_int, out: *mut SbxFdEntry) -> c_int {
    // SAFETY: as the caller promises.
    unsafe { do_entry(st(), i, out) }
}

/// After a restart (`sbx_fdnet_init`), number this node's next entry above
/// `last`: the highest number of its own entries used before, kept on the
/// card from `sbx_fdnet_last_own`. Never lowers the number. Without it the
/// number still goes on once a STATUS or ENTRY from the others shows this
/// node's entries they hold.
#[no_mangle]
pub extern "C" fn sbx_fdnet_resume(last: u32) {
    st().resume(last)
}

/// The highest number of this node's own entries in use (held, seen on
/// the network or given to `sbx_fdnet_resume`); 0 if none. Keep it on the
/// card after each contact.
#[no_mangle]
pub extern "C" fn sbx_fdnet_last_own() -> u32 {
    st().last_own()
}

/// Longest message (for buffers): `SBX_FDNET_MSG_MAX`.
pub const MSG: usize = MSG_MAX;

// ------------------------------------------------- in caller memory

/// What the `*_in` functions returning an int give for a `work` not made by
/// `sbx_fdnet_work_init` (or after `sbx_fdnet_work_done`), except
/// `sbx_fdnet_entry_in`, which gives 0 (no entry) so that a loop over the
/// entries ends; `sbx_fdnet_last_own_in` gives 0; those returning nothing
/// do nothing.
pub const SBX_FDNET_BAD_WORK: c_int = -9;

const TAG: u32 = 0x4644_4e31; // "FDN1"

/// Run `f` on `work`'s log, or give `bad`.
///
/// # Safety
/// `work` is null or an area given to `sbx_fdnet_work_init`; one task.
unsafe fn on<R>(work: *mut c_void, bad: R, f: impl FnOnce(&mut Log<CAP>) -> R) -> R {
    // SAFETY: as the caller promises.
    match unsafe { work::get::<Log<CAP>>(work, TAG) } {
        Some(log) => f(log),
        None => bad,
    }
}

/// Bytes of memory `sbx_fdnet_work_init` needs (about 42 kB on the ARM).
#[no_mangle]
pub extern "C" fn sbx_fdnet_work_size() -> u32 {
    work::size::<Log<CAP>>()
}

/// Make a shared log in `mem` (`len` bytes, any alignment; the caller's
/// until `sbx_fdnet_work_done`), as the static one starts: empty, node 1
/// (set the node with `sbx_fdnet_init_in`). 0, -1 `mem` is null, -2 `len`
/// is under `sbx_fdnet_work_size()` (nothing written).
///
/// # Safety
/// `mem` is null or `len` writable bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_work_init(mem: *mut c_void, len: u32) -> c_int {
    // SAFETY: the caller's memory; init_in writes the whole log in place.
    unsafe {
        work::place::<Log<CAP>>(mem, len, TAG, |p| {
            Log::init_in(&mut *p.cast::<MaybeUninit<Log<CAP>>>(), 1);
        })
    }
}

/// Mark `work` unused (later calls with it are refused); the caller may then
/// free it. The log in it is gone.
///
/// # Safety
/// `work` is null or an area given to `sbx_fdnet_work_init`.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_work_done(work: *mut c_void) {
    // SAFETY: as the caller promises.
    unsafe { work::done::<Log<CAP>>(work, TAG) }
}

// Each `*_in` is the function of the same name on the log in `work` (see
// `sbx_fdnet_work_init`); for a bad `work` see `SBX_FDNET_BAD_WORK`.
//
// # Safety (every one)
// `work` is null or an area given to `sbx_fdnet_work_init`; the other
// pointers as for the function of the same name.

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_init_in(work: *mut c_void, node: c_int) -> c_int {
    let Some(n) = node_of(node) else {
        // SAFETY: as the caller promises.
        return unsafe { on(work, SBX_FDNET_BAD_WORK, |_| -2) };
    };
    // SAFETY: as the caller promises; the log is remade in place.
    unsafe {
        on(work, SBX_FDNET_BAD_WORK, |log| {
            Log::init_in(&mut *(log as *mut Log<CAP>).cast::<MaybeUninit<Log<CAP>>>(), n);
            0
        })
    }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_log_in(
    work: *mut c_void,
    time: u32,
    khz: u32,
    mode: c_int,
    call: *const c_char,
    class: *const c_char,
    section: *const c_char,
    out: *mut u8,
    cap: c_int,
) -> c_int {
    let c = contact(time, khz, mode, call, class, section);
    unsafe { on(work, SBX_FDNET_BAD_WORK, |log| do_log(log, c, out, cap)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_void_in(work: *mut c_void, node: c_int, seq: u32, out: *mut u8, cap: c_int) -> c_int {
    unsafe { on(work, SBX_FDNET_BAD_WORK, |log| do_void(log, node, seq, out, cap)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_status_in(work: *mut c_void, out: *mut u8, cap: c_int) -> c_int {
    unsafe { on(work, SBX_FDNET_BAD_WORK, |log| do_status(log, out, cap)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_receive_in(work: *mut c_void, msg: *const u8, len: c_int, send: SendFn, ctx: *mut c_void) {
    unsafe { on(work, (), |log| do_receive(log, msg, len, send, ctx)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_is_dupe_in(work: *mut c_void, khz: u32, mode: c_int, call: *const c_char) -> c_int {
    unsafe { on(work, SBX_FDNET_BAD_WORK, |log| do_is_dupe(log, khz, mode, call)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_tally_in(work: *mut c_void, out: *mut SbxFdTally) {
    unsafe { on(work, (), |log| do_tally(log, out)) }
}

/// # Safety
/// See above.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_resume_in(work: *mut c_void, last: u32) {
    unsafe { on(work, (), |log| log.resume(last)) }
}

/// # Safety
/// See above. 0 for a bad `work`.
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_last_own_in(work: *mut c_void) -> u32 {
    unsafe { on(work, 0, |log| log.last_own()) }
}

/// # Safety
/// See above. 0 for a bad `work`, like "no such entry".
#[no_mangle]
pub unsafe extern "C" fn sbx_fdnet_entry_in(work: *mut c_void, i: c_int, out: *mut SbxFdEntry) -> c_int {
    unsafe { on(work, 0, |log| do_entry(log, i, out)) }
}

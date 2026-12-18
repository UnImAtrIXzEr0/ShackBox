//! C interface for Winlink mail (see `include/shackbox_winlink.h`).
//!
//! One B2F session at a time, driven from the task that runs the link
//! (ARDOP ARQ or AX.25): give it the link's received bytes
//! (`sbx_wl_rx`), send what `sbx_wl_tx` returns, call `sbx_wl_tick`, and
//! disconnect the link once `sbx_wl_state` says done or failed and the
//! link has sent everything. Mail lives behind `sbx_wl_store_ops` (files
//! on the SD card in the radio).
//!
//! Also: writing a message (`sbx_wl_msg_*`), reading one
//! (`sbx_wl_read_*`), message IDs, and the LZHUF compression with a
//! 20 KB work area in `.bss` (shared by `sbx_wl_compress` and
//! `sbx_wl_decompress`, one call at a time).
//!
//! The account password is asked for through the store's `password`
//! callback only when a gateway challenges, used at once, and the copy
//! cleared; nothing here keeps or logs it. Integers and pointers only;
//! one task, never an interrupt.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, c_void, CStr};
use core::mem::MaybeUninit;
use winlink::lzhuf::{self, Lzhuf};
use winlink::message::{self, Date, Head, Writer, MID_LEN};
use winlink::session::{Config, Error, Event, Role, Session, State};
use winlink::store::{Answer, Delivery, OutInfo, Store, TITLE_MAX};
use winlink::telnet::{Login, LoginError, LoginState, CMS_ACCESS_CODE};

/// An outgoing message as the C store describes it (NUL-terminated text).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SbxWlOutInfo {
    pub mid: [c_char; 13],
    pub size: u32,
    pub csize: u32,
    pub title: [c_char; 81],
}

type Ctx = *mut c_void;
type Mid = *const c_char;

/// The mail store's callbacks (all needed; see the header).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SbxWlStoreOps {
    pub ctx: Ctx,
    pub outbox_len: Option<unsafe extern "C" fn(Ctx) -> c_int>,
    pub outbox_info: Option<unsafe extern "C" fn(Ctx, c_int, *mut SbxWlOutInfo) -> c_int>,
    pub outbox_read: Option<unsafe extern "C" fn(Ctx, Mid, u32, *mut u8, c_int) -> c_int>,
    pub outbox_result: Option<unsafe extern "C" fn(Ctx, Mid, c_int)>,
    pub inbox_offer: Option<unsafe extern "C" fn(Ctx, Mid, u32, u32, *mut u32) -> c_int>,
    pub inbox_write: Option<unsafe extern "C" fn(Ctx, Mid, u32, *const u8, c_int) -> c_int>,
    pub inbox_read: Option<unsafe extern "C" fn(Ctx, Mid, u32, *mut u8, c_int) -> c_int>,
    pub inbox_done: Option<unsafe extern "C" fn(Ctx, Mid, c_int)>,
    pub password: Option<unsafe extern "C" fn(Ctx, *const c_char, *mut c_char, c_int) -> c_int>,
}

const NO_OPS: SbxWlStoreOps = SbxWlStoreOps {
    ctx: core::ptr::null_mut(),
    outbox_len: None,
    outbox_info: None,
    outbox_read: None,
    outbox_result: None,
    inbox_offer: None,
    inbox_write: None,
    inbox_read: None,
    inbox_done: None,
    password: None,
};

/// `inbox_offer` answers (as in the header; anything else, including
/// SBX_WL_DEFER, defers).
const ACCEPT: c_int = 0;
const REJECT: c_int = 1;
const RESUME: c_int = 3;

struct CStore(SbxWlStoreOps);

/// A MID as a NUL-terminated string.
fn mid_z(mid: &[u8]) -> [c_char; MID_LEN + 1] {
    let mut z = [0 as c_char; MID_LEN + 1];
    for (d, &s) in z.iter_mut().zip(mid.iter().take(MID_LEN)) {
        *d = s as c_char;
    }
    z
}

fn cap(n: usize) -> c_int {
    c_int::try_from(n).unwrap_or(c_int::MAX)
}

fn count(r: c_int, max: usize) -> usize {
    if r <= 0 {
        0
    } else {
        (r as usize).min(max)
    }
}

impl Store for CStore {
    fn outbox_len(&mut self) -> usize {
        // SAFETY: the C side's callback with its own context.
        self.0
            .outbox_len
            .map(|f| count(unsafe { f(self.0.ctx) }, usize::MAX))
            .unwrap_or(0)
    }

    fn outbox_info(&mut self, index: usize) -> Option<OutInfo> {
        let f = self.0.outbox_info?;
        let mut o = SbxWlOutInfo {
            mid: [0; 13],
            size: 0,
            csize: 0,
            title: [0; 81],
        };
        // SAFETY: `o` outlives the call.
        if unsafe { f(self.0.ctx, cap(index), &mut o) } != 1 {
            return None;
        }
        Some(OutInfo::new(
            zbytes(&o.mid),
            o.size,
            o.csize,
            zbytes(&o.title[..TITLE_MAX + 1]),
        ))
    }

    fn outbox_read(&mut self, mid: &[u8], offset: u32, buf: &mut [u8]) -> usize {
        let Some(f) = self.0.outbox_read else {
            return 0;
        };
        let z = mid_z(mid);
        // SAFETY: `buf` and `z` outlive the call; the length is buf's.
        count(
            unsafe {
                f(
                    self.0.ctx,
                    z.as_ptr(),
                    offset,
                    buf.as_mut_ptr(),
                    cap(buf.len()),
                )
            },
            buf.len(),
        )
    }

    fn outbox_result(&mut self, mid: &[u8], result: Delivery) {
        let Some(f) = self.0.outbox_result else {
            return;
        };
        let z = mid_z(mid);
        // SBX_WL_SENT, SBX_WL_ALREADY_HAD, SBX_WL_DEFERRED
        let r = match result {
            Delivery::Sent => 0,
            Delivery::AlreadyHad => 1,
            Delivery::Deferred => 2,
        };
        // SAFETY: as above.
        unsafe { f(self.0.ctx, z.as_ptr(), r) }
    }

    fn inbox_offer(&mut self, mid: &[u8], size: u32, csize: u32) -> Answer {
        let Some(f) = self.0.inbox_offer else {
            return Answer::Defer;
        };
        let z = mid_z(mid);
        let mut off = 0u32;
        // SAFETY: as above.
        match unsafe { f(self.0.ctx, z.as_ptr(), size, csize, &mut off) } {
            ACCEPT => Answer::Accept,
            REJECT => Answer::Reject,
            RESUME => Answer::Resume(off),
            _ => Answer::Defer,
        }
    }

    fn inbox_write(&mut self, mid: &[u8], offset: u32, data: &[u8]) -> bool {
        let Some(f) = self.0.inbox_write else {
            return false;
        };
        let z = mid_z(mid);
        // SAFETY: as above.
        unsafe {
            f(
                self.0.ctx,
                z.as_ptr(),
                offset,
                data.as_ptr(),
                cap(data.len()),
            ) == 1
        }
    }

    fn inbox_read(&mut self, mid: &[u8], offset: u32, buf: &mut [u8]) -> usize {
        let Some(f) = self.0.inbox_read else { return 0 };
        let z = mid_z(mid);
        // SAFETY: as above.
        count(
            unsafe {
                f(
                    self.0.ctx,
                    z.as_ptr(),
                    offset,
                    buf.as_mut_ptr(),
                    cap(buf.len()),
                )
            },
            buf.len(),
        )
    }

    fn inbox_done(&mut self, mid: &[u8], ok: bool) {
        let Some(f) = self.0.inbox_done else { return };
        let z = mid_z(mid);
        // SAFETY: as above.
        unsafe { f(self.0.ctx, z.as_ptr(), ok as c_int) }
    }

    fn password(&mut self, call: &[u8], out: &mut [u8]) -> usize {
        let Some(f) = self.0.password else { return 0 };
        let mut z = [0 as c_char; 17];
        for (d, &s) in z.iter_mut().zip(call.iter().take(16)) {
            *d = s as c_char;
        }
        // SAFETY: `out` outlives the call; c_char and u8 have one layout.
        let n = unsafe {
            f(
                self.0.ctx,
                z.as_ptr(),
                out.as_mut_ptr() as *mut c_char,
                cap(out.len()),
            )
        };
        count(n, out.len())
    }
}

fn zbytes(a: &[c_char]) -> &[u8] {
    // SAFETY: c_char and u8 have the same size and layout.
    let b = unsafe { core::slice::from_raw_parts(a.as_ptr() as *const u8, a.len()) };
    let n = b.iter().position(|&x| x == 0).unwrap_or(b.len());
    b.get(..n).unwrap_or(&[])
}

/// A C string as bytes (empty for NULL).
fn cbytes<'a>(p: *const c_char) -> &'a [u8] {
    if p.is_null() {
        return &[];
    }
    // SAFETY: the caller passes a NUL-terminated string.
    unsafe { CStr::from_ptr(p) }.to_bytes()
}

fn slice<'a>(p: *const u8, n: c_int) -> Option<&'a [u8]> {
    if n < 0 || (p.is_null() && n > 0) {
        return None;
    }
    if n == 0 {
        return Some(&[]);
    }
    // SAFETY: the caller passes `n` readable bytes.
    Some(unsafe { core::slice::from_raw_parts(p, n as usize) })
}

fn slice_mut<'a>(p: *mut u8, n: c_int) -> Option<&'a mut [u8]> {
    if n < 0 || (p.is_null() && n > 0) {
        return None;
    }
    if n == 0 {
        return Some(&mut []);
    }
    // SAFETY: the caller passes `n` writable bytes.
    Some(unsafe { core::slice::from_raw_parts_mut(p, n as usize) })
}

fn put_z(out: *mut c_char, cap: c_int, s: &[u8]) -> c_int {
    let Some(dst) = slice_mut(out as *mut u8, cap) else {
        return -1;
    };
    if dst.is_empty() {
        return -1;
    }
    let n = s.len().min(dst.len() - 1);
    if let (Some(d), Some(src)) = (dst.get_mut(..n), s.get(..n)) {
        d.copy_from_slice(src);
    }
    if let Some(z) = dst.get_mut(n) {
        *z = 0;
    }
    cap_i(n)
}

fn read_ops(ops: *const SbxWlStoreOps) -> SbxWlStoreOps {
    if ops.is_null() {
        return NO_OPS;
    }
    // SAFETY: a valid struct from the caller.
    unsafe { *ops }
}

/// Write through an optional out-pointer from the caller.
fn put<T>(p: *mut T, v: T) {
    if !p.is_null() {
        // SAFETY: NULL or a valid, aligned pointer from the caller.
        unsafe { p.write(v) };
    }
}

fn cap_i(n: usize) -> c_int {
    c_int::try_from(n).unwrap_or(c_int::MAX)
}

// ---- global state ----------------------------------------------------------------

/// Everything starts as zero bytes so the static stays in `.bss` (a
/// non-zero byte would move all of it into the firmware image's `.data`):
/// the session exists once `sbx_wl_config` has run, the writer once
/// `sbx_wl_msg_begin` has.
struct Wl {
    session: MaybeUninit<Session>,
    have_session: bool,
    ops: SbxWlStoreOps,
    /// 64-bit time from the caller's 32-bit milliseconds.
    last_ms32: u32,
    now: u64,
    // message being written
    w: MaybeUninit<Writer>,
    have_w: bool,
    buf: *mut u8,
    buf_cap: usize,
    // CMS telnet login (sbx_wlcms_*), in front of the same session
    login: MaybeUninit<Login>,
    have_login: bool,
}

struct Global(UnsafeCell<Wl>);
// SAFETY: one task only (module comment).
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(Wl {
    session: MaybeUninit::uninit(),
    have_session: false,
    ops: NO_OPS,
    last_ms32: 0,
    now: 0,
    w: MaybeUninit::uninit(),
    have_w: false,
    buf: core::ptr::null_mut(),
    buf_cap: 0,
    login: MaybeUninit::uninit(),
    have_login: false,
}));

struct Work(UnsafeCell<Lzhuf>);
// SAFETY: one task only.
unsafe impl Sync for Work {}
static WORK: Work = Work(UnsafeCell::new(Lzhuf::new()));

fn st() -> &'static mut Wl {
    // SAFETY: single task, no re-entry (module comment).
    unsafe { &mut *G.0.get() }
}

fn work() -> &'static mut Lzhuf {
    // SAFETY: as above.
    unsafe { &mut *WORK.0.get() }
}

/// The session, once configured.
fn sess(s: &mut Wl) -> Option<&mut Session> {
    if s.have_session {
        // SAFETY: written by sbx_wl_config before the flag was set.
        Some(unsafe { s.session.assume_init_mut() })
    } else {
        None
    }
}

/// The session and the CMS login, once both exist.
fn cms(s: &mut Wl) -> Option<(&mut Login, &mut Session)> {
    if s.have_login && s.have_session {
        // SAFETY: each written before its flag was set.
        Some(unsafe { (s.login.assume_init_mut(), s.session.assume_init_mut()) })
    } else {
        None
    }
}

fn writer(s: &mut Wl) -> Option<&mut Writer> {
    if s.have_w {
        // SAFETY: written by sbx_wl_msg_begin before the flag was set.
        Some(unsafe { s.w.assume_init_mut() })
    } else {
        None
    }
}

fn clock(s: &mut Wl, ms: u32) -> u64 {
    s.now = s.now.wrapping_add(ms.wrapping_sub(s.last_ms32) as u64);
    s.last_ms32 = ms;
    s.now
}

// ---- session ---------------------------------------------------------------------

/// Set the mail store (copied). NULL clears it.
#[no_mangle]
pub extern "C" fn sbx_wl_set_store(ops: *const SbxWlStoreOps) {
    st().ops = read_ops(ops);
}

/// Configure the next session. `role` 0 client, 1 gateway; `block` data
/// bytes per block (1..250, 0 for 125); `timeout_ms` 0 for 300 s. Returns
/// 0, or -1 for a missing or too long call.
#[no_mangle]
pub extern "C" fn sbx_wl_config(
    role: c_int,
    mycall: *const c_char,
    target: *const c_char,
    locator: *const c_char,
    block: c_int,
    timeout_ms: u32,
) -> c_int {
    let me = cbytes(mycall);
    let t = cbytes(target);
    let l = cbytes(locator);
    if me.is_empty() || me.len() > 16 || t.len() > 16 || l.len() > 8 || !(0..=250).contains(&block)
    {
        return -1;
    }
    let mut c = Config::new(
        if role == 1 {
            Role::Gateway
        } else {
            Role::Client
        },
        me,
    );
    c.set_target(t);
    c.set_locator(l);
    if block > 0 {
        c.block = block as u8;
    }
    if timeout_ms > 0 {
        c.timeout_ms = timeout_ms;
    }
    let s = st();
    if let Some(sn) = sess(s) {
        sn.set_config(c);
    } else {
        s.session.write(Session::new(c));
        s.have_session = true;
    }
    0
}

/// Gateway role: the challenge for the next session (up to 8 digits;
/// empty or NULL: no secure login). Returns 0 or -1.
#[no_mangle]
pub extern "C" fn sbx_wl_set_challenge(ch: *const c_char) -> c_int {
    let c = cbytes(ch);
    if c.len() > 8 || !c.iter().all(u8::is_ascii_digit) {
        return -1;
    }
    let Some(sn) = sess(st()) else {
        return -1;
    };
    let mut cfg = *sn.config();
    cfg.set_challenge(c);
    sn.set_config(cfg);
    0
}

/// Start the session (the link is connected).
#[no_mangle]
pub extern "C" fn sbx_wl_start(now_ms: u32) {
    let s = st();
    s.last_ms32 = now_ms;
    s.now = 0;
    let mut store = CStore(s.ops);
    if let Some(sn) = sess(s) {
        sn.start(0, &mut store);
    }
}

/// Bytes the link received.
#[no_mangle]
pub extern "C" fn sbx_wl_rx(data: *const u8, len: c_int) {
    let Some(d) = slice(data, len) else { return };
    let s = st();
    let mut store = CStore(s.ops);
    if let Some(sn) = sess(s) {
        sn.on_rx(d, &mut store);
    }
}

/// Up to `cap` bytes for the link; returns the count (0: nothing now).
#[no_mangle]
pub extern "C" fn sbx_wl_tx(out: *mut u8, cap: c_int) -> c_int {
    let Some(o) = slice_mut(out, cap) else {
        return 0;
    };
    let s = st();
    let mut store = CStore(s.ops);
    sess(s)
        .map(|sn| cap_i(sn.poll_tx(o, &mut store)))
        .unwrap_or(0)
}

/// Call often (every 100 ms is plenty). `link_idle`: nothing of ours is
/// waiting in the link.
#[no_mangle]
pub extern "C" fn sbx_wl_tick(now_ms: u32, link_idle: c_int) {
    let s = st();
    let now = clock(s, now_ms);
    if let Some(sn) = sess(s) {
        sn.tick(now, link_idle != 0);
    }
}

/// The link went down.
#[no_mangle]
pub extern "C" fn sbx_wl_link_lost() {
    if let Some(sn) = sess(st()) {
        sn.link_lost();
    }
}

/// 0 idle, 1 handshake, 2 waiting for an answer, 3 sending, 4 waiting
/// for proposals, 5 receiving, 6 done, 7 failed.
#[no_mangle]
pub extern "C" fn sbx_wl_state() -> c_int {
    match sess(st()).map(|sn| sn.state()).unwrap_or(State::Idle) {
        State::Idle => 0,
        State::Handshake => 1,
        State::WaitAnswer => 2,
        State::Sending => 3,
        State::WaitProposals => 4,
        State::Receiving => 5,
        State::Done => 6,
        State::Failed(_) => 7,
    }
}

fn err_code(e: Error) -> c_int {
    match e {
        Error::Timeout => 1,
        Error::LinkLost => 2,
        Error::NoB2f => 3,
        Error::LoginFailed => 4,
        Error::NoPassword => 5,
        Error::Remote => 6,
        Error::ProposalChecksum => 7,
        Error::BadData => 8,
        Error::Store => 9,
        Error::Protocol => 10,
    }
}

/// Why the session failed (SBX_WL_E_*), 0 if it has not.
#[no_mangle]
pub extern "C" fn sbx_wl_error() -> c_int {
    match sess(st()).map(|sn| sn.state()) {
        Some(State::Failed(e)) => err_code(e),
        _ => 0,
    }
}

/// The other side's `***` line (or ours), NUL-terminated; returns its length.
#[no_mangle]
pub extern "C" fn sbx_wl_error_text(out: *mut c_char, cap: c_int) -> c_int {
    let t = sess(st()).map(|sn| sn.error_text()).unwrap_or(&[]);
    put_z(out, cap, t)
}

/// Next event: returns its kind (SBX_WL_EV_*), 0 when there is none; the
/// message ID (if any) into `mid` (13 bytes), `*err` for a failure.
#[no_mangle]
pub extern "C" fn sbx_wl_event(mid: *mut c_char, err: *mut c_int) -> c_int {
    let Some(e) = sess(st()).and_then(|sn| sn.next_event()) else {
        return 0;
    };
    let (kind, m, code) = match e {
        Event::LoggedIn => (1, None, 0),
        Event::Sent(m) => (2, Some(m), 0),
        Event::AlreadyHad(m) => (3, Some(m), 0),
        Event::Deferred(m) => (4, Some(m), 0),
        Event::Received(m) => (5, Some(m), 0),
        Event::ReceiveFailed(m) => (6, Some(m), 0),
        Event::Done => (7, None, 0),
        Event::Failed(e) => (8, None, err_code(e)),
    };
    if !mid.is_null() {
        put_z(mid, 13, m.as_ref().map(|m| m.as_bytes()).unwrap_or(&[]));
    }
    put(err, code);
    kind
}

/// Compressed bytes done and in all for the message moving now.
#[no_mangle]
pub extern "C" fn sbx_wl_progress(done: *mut u32, total: *mut u32) {
    let (d, t) = sess(st()).map(|sn| sn.progress()).unwrap_or((0, 0));
    put(done, d);
    put(total, t);
}

// ---- compression -------------------------------------------------------------------

fn lz_err(e: lzhuf::Error) -> c_int {
    match e {
        lzhuf::Error::OutputFull => -1,
        lzhuf::Error::Truncated => -2,
        lzhuf::Error::BadCrc => -3,
        lzhuf::Error::Corrupt => -4,
        lzhuf::Error::TooBig => -5,
    }
}

/// Compress a message for the outbox; returns the length or a negative
/// error (-1 output too small).
#[no_mangle]
pub extern "C" fn sbx_wl_compress(input: *const u8, len: c_int, out: *mut u8, cap: c_int) -> c_int {
    let (Some(i), Some(o)) = (slice(input, len), slice_mut(out, cap)) else {
        return -6;
    };
    match lzhuf::compress(work(), i, o) {
        Ok(n) => cap_i(n),
        Err(e) => lz_err(e),
    }
}

/// The uncompressed length of compressed data (from its header), or -1.
#[no_mangle]
pub extern "C" fn sbx_wl_compressed_size(input: *const u8, len: c_int) -> c_int {
    let Some(i) = slice(input, len) else {
        return -1;
    };
    match lzhuf::header(i) {
        Some((_, n)) => c_int::try_from(n).unwrap_or(-1),
        None => -1,
    }
}

/// Decompress (CRC and length checked); returns the length or a negative
/// error (-1 too small, -2 cut short, -3 bad CRC, -4 corrupt).
#[no_mangle]
pub extern "C" fn sbx_wl_decompress(
    input: *const u8,
    len: c_int,
    out: *mut u8,
    cap: c_int,
) -> c_int {
    let (Some(i), Some(o)) = (slice(input, len), slice_mut(out, cap)) else {
        return -6;
    };
    match lzhuf::decompress(work(), i, o) {
        Ok(n) => cap_i(n),
        Err(e) => lz_err(e),
    }
}

// ---- writing a message -------------------------------------------------------------

fn msg_err(e: message::MsgError) -> c_int {
    match e {
        message::MsgError::OutputFull => -1,
        message::MsgError::Missing(_) => -2,
        message::MsgError::TooLong(_) => -3,
        message::MsgError::BadChar(_) => -4,
        message::MsgError::Order => -5,
        message::MsgError::Files => -6,
        message::MsgError::Malformed => -7,
    }
}

/// A message ID from `seed` (call, time and a counter) into `out` (13 bytes).
#[no_mangle]
pub extern "C" fn sbx_wl_make_mid(seed: *const u8, len: c_int, out: *mut c_char) {
    let Some(s) = slice(seed, len) else { return };
    put_z(out, 13, &message::make_mid(s));
}

fn with_writer(f: impl FnOnce(&mut Writer, &mut [u8]) -> Result<(), message::MsgError>) -> c_int {
    let s = st();
    let Some(buf) = slice_mut(s.buf, cap(s.buf_cap)) else {
        return -5;
    };
    let Some(w) = writer(s) else { return -5 };
    match f(w, buf) {
        Ok(()) => 0,
        Err(e) => msg_err(e),
    }
}

/// Start writing a message into `buf` (kept until `sbx_wl_msg_finish`).
/// Date in UTC. Returns 0 or a negative error (SBX_WL_M_*).
#[no_mangle]
pub extern "C" fn sbx_wl_msg_begin(
    buf: *mut u8,
    cap_: c_int,
    mid: *const c_char,
    year: c_int,
    month: c_int,
    day: c_int,
    hour: c_int,
    minute: c_int,
    from: *const c_char,
    subject: *const c_char,
    mbo: *const c_char,
) -> c_int {
    let s = st();
    s.have_w = false;
    let Some(out) = slice_mut(buf, cap_) else {
        return -1;
    };
    let fits = |v: c_int, max: c_int| (0..=max).contains(&v);
    if !fits(year, 9999)
        || !fits(month, 12)
        || !fits(day, 31)
        || !fits(hour, 23)
        || !fits(minute, 59)
    {
        return -4;
    }
    let date = Date {
        year: year as u16,
        month: month as u8,
        day: day as u8,
        hour: hour as u8,
        minute: minute as u8,
    };
    let head = Head {
        mid: cbytes(mid),
        date,
        from: cbytes(from),
        subject: cbytes(subject),
        mbo: cbytes(mbo),
    };
    match Writer::begin(out, &head) {
        Ok(w) => {
            s.w.write(w);
            s.have_w = true;
            s.buf = buf;
            s.buf_cap = out.len();
            0
        }
        Err(e) => msg_err(e),
    }
}

/// Add a recipient.
#[no_mangle]
pub extern "C" fn sbx_wl_msg_to(addr: *const c_char) -> c_int {
    let a = cbytes(addr);
    with_writer(|w, b| w.to(b, a))
}

/// Add a copy recipient.
#[no_mangle]
pub extern "C" fn sbx_wl_msg_cc(addr: *const c_char) -> c_int {
    let a = cbytes(addr);
    with_writer(|w, b| w.cc(b, a))
}

/// Declare an attachment (before the body).
#[no_mangle]
pub extern "C" fn sbx_wl_msg_file(name: *const c_char, size: u32) -> c_int {
    let n = cbytes(name);
    with_writer(|w, b| w.file(b, n, size))
}

/// The body (ends the header).
#[no_mangle]
pub extern "C" fn sbx_wl_msg_body(data: *const u8, len: c_int) -> c_int {
    let Some(d) = slice(data, len) else { return -7 };
    with_writer(|w, b| w.body(b, d))
}

/// The next attachment's bytes (after the body, in declared order).
#[no_mangle]
pub extern "C" fn sbx_wl_msg_file_data(data: *const u8, len: c_int) -> c_int {
    let Some(d) = slice(data, len) else { return -7 };
    with_writer(|w, b| w.file_data(b, d))
}

/// Finish: returns the message length or a negative error.
#[no_mangle]
pub extern "C" fn sbx_wl_msg_finish() -> c_int {
    let s = st();
    let Some(w) = writer(s) else { return -5 };
    let r = match w.finish() {
        Ok(n) => cap_i(n),
        Err(e) => msg_err(e),
    };
    s.have_w = false;
    s.buf = core::ptr::null_mut();
    s.buf_cap = 0;
    r
}

// ---- reading a message -------------------------------------------------------------

fn parsed<'a>(raw: *const u8, len: c_int) -> Option<message::Message<'a>> {
    message::parse(slice(raw, len)?).ok()
}

/// Is this a well-formed message? 0 yes, else a negative error.
#[no_mangle]
pub extern "C" fn sbx_wl_read_check(raw: *const u8, len: c_int) -> c_int {
    let Some(r) = slice(raw, len) else { return -7 };
    match message::parse(r) {
        Ok(_) => 0,
        Err(e) => msg_err(e),
    }
}

/// The `index`th header called `name` (any case), NUL-terminated into
/// `out`; returns its length or -1 if there is none.
#[no_mangle]
pub extern "C" fn sbx_wl_read_header(
    raw: *const u8,
    len: c_int,
    name: *const c_char,
    index: c_int,
    out: *mut c_char,
    cap_: c_int,
) -> c_int {
    let Some(m) = parsed(raw, len) else { return -1 };
    let Ok(i) = usize::try_from(index) else {
        return -1;
    };
    let n = cbytes(name);
    match m.all(n).nth(i) {
        Some(v) => put_z(out, cap_, v),
        None => -1,
    }
}

/// Where the body is: its offset in `raw` into `*off`; returns its length
/// or -1.
#[no_mangle]
pub extern "C" fn sbx_wl_read_body(raw: *const u8, len: c_int, off: *mut c_int) -> c_int {
    let Some(m) = parsed(raw, len) else { return -1 };
    let b = m.body();
    // the body lies inside raw
    put(off, cap_i(b.as_ptr() as usize - raw as usize));
    cap_i(b.len())
}

/// The `index`th attachment: its name into `name`, its offset in `raw`
/// into `*off`; returns its length or -1 if there is none.
#[no_mangle]
pub extern "C" fn sbx_wl_read_file(
    raw: *const u8,
    len: c_int,
    index: c_int,
    name: *mut c_char,
    name_cap: c_int,
    off: *mut c_int,
) -> c_int {
    let Some(m) = parsed(raw, len) else { return -1 };
    let Ok(i) = usize::try_from(index) else {
        return -1;
    };
    let Some((n, data)) = m.files().nth(i) else {
        return -1;
    };
    if !name.is_null() {
        put_z(name, name_cap, n);
    }
    put(off, cap_i(data.as_ptr() as usize - raw as usize));
    cap_i(data.len())
}

// ---- CMS over the internet ("telnet") --------------------------------------------

/// Start a CMS session on a TCP connection the caller has just opened to
/// SBX_WLCMS_HOST:SBX_WLCMS_PORT. First configure the session with
/// `sbx_wl_config(SBX_WL_CLIENT, mycall, "WL2K", locator, 0, 0)` and set
/// the store. `access_code`: NULL for the CMS's public one ("CMSTelnet");
/// another telnet server may have its own (at most 32 characters). Then
/// drive it with `sbx_wlcms_rx/tx/tick` instead of `sbx_wl_rx/tx/tick`;
/// events, errors and progress of the mail itself come from `sbx_wl_*`.
/// Returns 0, or -1 (no session configured, or a bad access code).
#[no_mangle]
pub extern "C" fn sbx_wlcms_begin(access_code: *const c_char, now_ms: u32) -> c_int {
    let code = if access_code.is_null() {
        CMS_ACCESS_CODE
    } else {
        cbytes(access_code)
    };
    if code.is_empty() || code.len() > 32 || !code.iter().all(|c| (0x21..0x7F).contains(c)) {
        return -1;
    }
    let s = st();
    if !s.have_session {
        return -1;
    }
    s.login.write(Login::new(code));
    s.have_login = true;
    s.last_ms32 = now_ms;
    s.now = 0;
    if let Some((l, sn)) = cms(s) {
        l.start(sn, 0);
    }
    0
}

/// Bytes from the TCP connection.
#[no_mangle]
pub extern "C" fn sbx_wlcms_rx(data: *const u8, len: c_int) {
    let Some(d) = slice(data, len) else { return };
    let s = st();
    let mut store = CStore(s.ops);
    if let Some((l, sn)) = cms(s) {
        l.rx(sn, d, &mut store);
    }
}

/// Up to `cap` bytes for the TCP connection; the count (0: none now).
#[no_mangle]
pub extern "C" fn sbx_wlcms_tx(out: *mut u8, cap: c_int) -> c_int {
    let Some(o) = slice_mut(out, cap) else {
        return 0;
    };
    let s = st();
    let mut store = CStore(s.ops);
    cms(s)
        .map(|(l, sn)| cap_i(l.tx(sn, o, &mut store)))
        .unwrap_or(0)
}

/// Call often. `link_idle`: everything sent has left the socket.
#[no_mangle]
pub extern "C" fn sbx_wlcms_tick(now_ms: u32, link_idle: c_int) {
    let s = st();
    let now = clock(s, now_ms);
    if let Some((l, sn)) = cms(s) {
        l.tick(sn, now, link_idle != 0);
    }
}

/// The TCP connection closed.
#[no_mangle]
pub extern "C" fn sbx_wlcms_link_lost() {
    if let Some((l, sn)) = cms(st()) {
        l.link_lost(sn);
    }
}

/// 0 idle, 1 logging in, 2 mail session running (sbx_wl_state says
/// where), 3 done, 4 failed (sbx_wlcms_login_error, or sbx_wl_error once
/// the session had started). Close the connection at 3 or 4 once
/// sbx_wlcms_tx has nothing left.
#[no_mangle]
pub extern "C" fn sbx_wlcms_state() -> c_int {
    match cms(st()).map(|(l, sn)| l.state(sn)) {
        None | Some(LoginState::Idle) => 0,
        Some(LoginState::Login) => 1,
        Some(LoginState::Session(State::Done)) => 3,
        Some(LoginState::Session(State::Failed(_))) | Some(LoginState::Failed(_)) => 4,
        Some(LoginState::Session(_)) => 2,
    }
}

/// Why the login failed (SBX_WLCMS_E_*), 0 if it has not.
#[no_mangle]
pub extern "C" fn sbx_wlcms_login_error() -> c_int {
    match cms(st()).map(|(l, sn)| l.state(sn)) {
        Some(LoginState::Failed(e)) => match e {
            LoginError::Timeout => 1,
            LoginError::LinkLost => 2,
            LoginError::Remote => 3,
            LoginError::BadConfig => 4,
        },
        _ => 0,
    }
}

/// The CMS's `***` line that refused the login, NUL-terminated; returns
/// its length.
#[no_mangle]
pub extern "C" fn sbx_wlcms_error_text(out: *mut c_char, cap: c_int) -> c_int {
    let t = cms(st()).map(|(l, _)| l.error_text()).unwrap_or(&[]);
    put_z(out, cap, t)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn clock_survives_the_32_bit_wrap() {
        let s = st();
        s.last_ms32 = u32::MAX - 5;
        s.now = 1000;
        assert_eq!(clock(s, 10), 1016);
    }
}

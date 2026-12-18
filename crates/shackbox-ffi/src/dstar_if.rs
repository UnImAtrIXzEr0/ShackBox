//! C interface for D-STAR DR mode (see `include/shackbox_dstar.h`): routes,
//! the radio header, a reply route, and the nearest repeaters from a list
//! read line by line. Building a header transmits nothing. One task;
//! integers and pointers only.

use core::cell::UnsafeCell;
use core::ffi::{c_char, c_int, CStr};
use dstar_dr::{
    header, parse_header, reply_route, Access, Call, ListReader, Nearest, Route, HEADER_LEN,
};

/// Nearest repeaters kept.
pub const KEEP: usize = 8;

/// One repeater for C (56 bytes).
#[repr(C)]
#[derive(Clone, Copy)]
pub struct SbxDstarRpt {
    pub freq_hz: u32,
    pub offset_hz: i32,
    pub lat_e7: i32,
    pub lon_e7: i32,
    pub dist_m: u32,
    pub name: [c_char; 17],
    pub rpt1: [c_char; 9],
    pub gateway: [c_char; 9],
    pub pad: u8,
}

struct St {
    list: ListReader,
    near: Nearest<KEEP>,
}

struct Global(UnsafeCell<St>);
// One task only.
unsafe impl Sync for Global {}

static G: Global = Global(UnsafeCell::new(St {
    list: ListReader::new(),
    near: Nearest::new(0, 0, 0),
}));

fn st() -> &'static mut St {
    // SAFETY: one task, no re-entry.
    unsafe { &mut *G.0.get() }
}

/// # Safety
/// `p` is NULL or a C string.
unsafe fn cbytes<'a>(p: *const c_char) -> &'a [u8] {
    if p.is_null() {
        &[]
    } else {
        // SAFETY: per the contract.
        unsafe { CStr::from_ptr(p) }.to_bytes()
    }
}

/// Copy an 8-character field and a NUL into `out` (9 bytes).
///
/// # Safety
/// `out` is NULL or 9 bytes.
unsafe fn put9(out: *mut c_char, c: &Call) {
    if out.is_null() {
        return;
    }
    // SAFETY: per the contract.
    let o = unsafe { core::slice::from_raw_parts_mut(out.cast::<u8>(), 9) };
    if let Some(a) = o.get_mut(..8) {
        a.copy_from_slice(c);
    }
    if let Some(z) = o.get_mut(8) {
        *z = 0;
    }
}

fn field(p: &[u8]) -> Option<Call> {
    if p.len() > 8 {
        return None;
    }
    let mut c = [b' '; 8];
    for (o, &b) in c.iter_mut().zip(p) {
        *o = b.to_ascii_uppercase();
    }
    Some(c)
}

/// Build a route. `kind`: 0 simplex, 1 local CQ, 2 gateway CQ (`arg` the
/// far repeater's call, `arg_module` its module), 3 callsign (`arg` the
/// station), 4 reflector link (`arg` e.g. "REF001", `arg_module`), 5
/// command (`arg_module` 'U' unlink, 'E' echo, 'I' info). `rpt` and
/// `module` are the repeater used (not needed for simplex). The three
/// fields go to `ur`, `rpt1`, `rpt2` (9 bytes each, NUL-terminated). 1 if
/// built.
///
/// # Safety
/// Strings are NULL or NUL-terminated; outputs 9 bytes each.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_route(
    kind: c_int,
    rpt: *const c_char,
    module: c_int,
    arg: *const c_char,
    arg_module: c_int,
    ur: *mut c_char,
    rpt1: *mut c_char,
    rpt2: *mut c_char,
) -> c_int {
    if ur.is_null() || rpt1.is_null() || rpt2.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let (rpt, arg) = unsafe { (cbytes(rpt), cbytes(arg)) };
    let m = u8::try_from(module).unwrap_or(0);
    let am = u8::try_from(arg_module).unwrap_or(0);
    let r = if kind == 0 {
        Some(Route::simplex())
    } else {
        Access::new(rpt, m).and_then(|a| match kind {
            1 => Some(Route::local_cq(a)),
            2 => Route::gateway_cq(a, arg, am),
            3 => Route::callsign(a, arg),
            4 => Route::link(a, arg, am),
            5 => Route::command(a, am),
            _ => None,
        })
    };
    let Some(r) = r else { return 0 };
    // SAFETY: per the contract.
    unsafe {
        put9(ur, &r.ur);
        put9(rpt1, &r.rpt1);
        put9(rpt2, &r.rpt2);
    }
    1
}

/// The 41-byte radio header (flags, RPT2, RPT1, UR, MY, suffix, P_FCS).
/// 1 if made (calls valid).
///
/// # Safety
/// Strings NULL or NUL-terminated; `out` 41 bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_header(
    my: *const c_char,
    suffix: *const c_char,
    ur: *const c_char,
    rpt1: *const c_char,
    rpt2: *const c_char,
    out: *mut u8,
) -> c_int {
    if out.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let (my, sfx, u, r1, r2) = unsafe {
        (
            cbytes(my),
            cbytes(suffix),
            cbytes(ur),
            cbytes(rpt1),
            cbytes(rpt2),
        )
    };
    let (Some(ur), Some(rpt1), Some(rpt2)) = (field(u), field(r1), field(r2)) else {
        return 0;
    };
    let Some(h) = header(my, sfx, &Route { ur, rpt1, rpt2 }) else {
        return 0;
    };
    // SAFETY: per the contract.
    unsafe { core::slice::from_raw_parts_mut(out, HEADER_LEN) }.copy_from_slice(&h);
    1
}

/// Read a received header: 1 if its P_FCS is right, then the fields (any
/// output may be NULL; `sfx` 5 bytes, the others 9).
///
/// # Safety
/// `h` 41 bytes; outputs NULL or their sizes.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_parse(
    h: *const u8,
    ur: *mut c_char,
    rpt1: *mut c_char,
    rpt2: *mut c_char,
    my: *mut c_char,
    sfx: *mut c_char,
) -> c_int {
    if h.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let Some(p) = parse_header(unsafe { core::slice::from_raw_parts(h, HEADER_LEN) }) else {
        return 0;
    };
    // SAFETY: per the contract.
    unsafe {
        put9(ur, &p.route.ur);
        put9(rpt1, &p.route.rpt1);
        put9(rpt2, &p.route.rpt2);
        put9(my, &p.my);
        if !sfx.is_null() {
            let o = core::slice::from_raw_parts_mut(sfx.cast::<u8>(), 5);
            if let Some(a) = o.get_mut(..4) {
                a.copy_from_slice(&p.suffix);
            }
            if let Some(z) = o.get_mut(4) {
                *z = 0;
            }
        }
    }
    1
}

/// The route to answer the station of a received header (callsign
/// routing back through the same repeater module, or simplex). 1 if made.
///
/// # Safety
/// `h` 41 bytes; outputs 9 bytes each.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_reply(
    h: *const u8,
    ur: *mut c_char,
    rpt1: *mut c_char,
    rpt2: *mut c_char,
) -> c_int {
    if h.is_null() || ur.is_null() || rpt1.is_null() || rpt2.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let Some(p) = parse_header(unsafe { core::slice::from_raw_parts(h, HEADER_LEN) }) else {
        return 0;
    };
    let Some(r) = reply_route(&p) else { return 0 };
    // SAFETY: per the contract.
    unsafe {
        put9(ur, &r.ur);
        put9(rpt1, &r.rpt1);
        put9(rpt2, &r.rpt2);
    }
    1
}

/// Start reading a repeater list, keeping the 8 nearest to this position
/// (none further than `max_m`; 0 no limit).
#[no_mangle]
pub extern "C" fn sbx_dstar_list_begin(lat_e7: i32, lon_e7: i32, max_m: u32) {
    let s = st();
    s.list = ListReader::new();
    s.near = Nearest::new(lat_e7, lon_e7, max_m);
}

/// One line of the file (`len` bytes, no NUL needed). 1 if it was a
/// repeater, 0 header/comment/blank/bad.
///
/// # Safety
/// `line` holds `len` bytes.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_list_line(line: *const c_char, len: c_int) -> c_int {
    let Ok(n) = usize::try_from(len) else {
        return 0;
    };
    if line.is_null() {
        return 0;
    }
    // SAFETY: per the contract.
    let l = unsafe { core::slice::from_raw_parts(line.cast::<u8>(), n) };
    let s = st();
    match s.list.line(l) {
        Some(r) => {
            s.near.offer(&r);
            1
        }
        None => 0,
    }
}

/// Lines read and bad lines so far.
///
/// # Safety
/// Each pointer NULL or an int.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_list_stats(lines: *mut u32, bad: *mut u32) {
    let s = st();
    if !lines.is_null() {
        // SAFETY: the caller's int.
        unsafe { *lines = s.list.lines };
    }
    if !bad.is_null() {
        // SAFETY: the caller's int.
        unsafe { *bad = s.list.bad };
    }
}

/// Number of nearest repeaters kept (0..8).
#[no_mangle]
pub extern "C" fn sbx_dstar_near_count() -> c_int {
    c_int::try_from(st().near.iter().count()).unwrap_or(0)
}

/// The `i`th nearest (0 nearest). 1 if there is one.
///
/// # Safety
/// `out` NULL or one struct.
#[no_mangle]
pub unsafe extern "C" fn sbx_dstar_near_get(i: c_int, out: *mut SbxDstarRpt) -> c_int {
    let Some((d, r)) = usize::try_from(i).ok().and_then(|i| st().near.get(i)) else {
        return 0;
    };
    if out.is_null() {
        return 0;
    }
    let mut o = SbxDstarRpt {
        freq_hz: r.freq_hz,
        offset_hz: r.offset_hz,
        lat_e7: r.lat_e7,
        lon_e7: r.lon_e7,
        dist_m: *d,
        name: [0; 17],
        rpt1: [0; 9],
        gateway: [0; 9],
        pad: 0,
    };
    for (a, &b) in o.name.iter_mut().zip(r.name.iter()) {
        *a = b as c_char;
    }
    for (a, &b) in o.rpt1.iter_mut().zip(r.rpt1.iter()) {
        *a = b as c_char;
    }
    for (a, &b) in o.gateway.iter_mut().zip(r.gateway.iter()) {
        *a = b as c_char;
    }
    // SAFETY: per the contract.
    unsafe { *out = o };
    1
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn layout_is_fixed() {
        assert_eq!(core::mem::size_of::<SbxDstarRpt>(), 56);
        assert_eq!(core::mem::offset_of!(SbxDstarRpt, name), 20);
        assert_eq!(core::mem::offset_of!(SbxDstarRpt, rpt1), 37);
        assert_eq!(core::mem::offset_of!(SbxDstarRpt, gateway), 46);
    }
}

//! C interface for the receive audio feed (see `include/open705_audio.h`).
//!
//! `o705_audio_feed()` has the shape of Open705's `scope_audio_sample` hook:
//! it takes one 16-bit sample. Up to four consumers each get blocks of 64
//! samples at their own rate. Integers and pointers only; one task.

use audio::{Fanout, Sink};
use core::cell::UnsafeCell;
use core::ffi::c_int;

const N: usize = 4;

struct Global(UnsafeCell<Fanout<N>>);
// One task only.
unsafe impl Sync for Global {}

// All zeros at start, so that it stays in .bss.
static G: Global = Global(UnsafeCell::new(Fanout::new()));

fn fan() -> &'static mut Fanout<N> {
    // SAFETY: single task, no re-entry (a consumer must not call back in).
    unsafe { &mut *G.0.get() }
}

/// The rate of the samples fed in (Hz). Drops all consumers.
#[no_mangle]
pub extern "C" fn o705_audio_set_rate(hz: u32) {
    fan().set_input_rate(hz);
}

/// Add a consumer wanting `out_hz`; its number, or -1 if there is no room, no
/// callback or the rates do not convert.
#[no_mangle]
pub extern "C" fn o705_audio_add(out_hz: u32, sink: Option<Sink>) -> c_int {
    match sink {
        Some(f) => fan().add(out_hz, f).map_or(-1, |i| i as c_int),
        None => -1,
    }
}

#[no_mangle]
pub extern "C" fn o705_audio_remove(id: c_int) {
    if id >= 0 {
        fan().remove(id as usize);
    }
}

/// One sample of the feed.
#[no_mangle]
pub extern "C" fn o705_audio_feed(x: i16) {
    fan().feed(x);
}

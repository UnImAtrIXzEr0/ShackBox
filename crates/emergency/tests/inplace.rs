//! `NetLog::init_in` makes the log `new` makes, in place, and it works as
//! a log.
use emergency::checkin::{Entry, Kind, NetLog, TimeSource};
use std::mem::MaybeUninit;

#[test]
fn a_log_made_in_place_is_the_log_new_makes() {
    let mut slot: Box<MaybeUninit<NetLog<64>>> = Box::new_uninit();
    // Garbage first, as heap memory would be. SAFETY: one value's bytes.
    unsafe { core::ptr::write_bytes(slot.as_mut_ptr(), 0xA5, 1) };
    let log = NetLog::init_in(&mut slot);
    let mut want = NetLog::<64>::new();
    assert_eq!((log.len(), log.is_empty()), (0, true));
    let mut e = Entry::new();
    e.date = 20261217;
    e.time = 155300;
    e.source = TimeSource::Gps;
    e.kind = Kind::CheckIn;
    e.station.set_upper(b"k1abc");
    for _ in 0..70 {
        assert_eq!(log.add(e), want.add(e));
    }
    assert_eq!(log.len(), 64);
    for i in 0..64 {
        assert_eq!(log.get(i), want.get(i));
    }
}

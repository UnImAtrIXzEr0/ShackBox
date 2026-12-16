//! The APRS state is a static set up on first use. On the radio the first
//! call comes from a task with a small stack (Open705's "aprs" task had
//! 16 kB), so that set-up must not build the state on the stack. Each call
//! here runs on a thread with a stack far smaller than the state.

use shackbox_modes::{o705_aprs_frames_ok, o705_aprs_on_frame, o705_aprs_rx_start};

const SMALL_STACK: usize = 64 * 1024;

#[test]
fn first_use_fits_a_small_task_stack() {
    let t = std::thread::Builder::new()
        .stack_size(SMALL_STACK)
        .spawn(|| {
            o705_aprs_on_frame(None);   // the first use: the state set up here
            o705_aprs_rx_start();
            o705_aprs_frames_ok()
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), 0);
}

/// The receivers' work area (most of a megabyte) is made in place by a
/// claim, and a slot started: none of it may be built on the caller's stack
/// (Open705's mode tasks have tens of kB).
#[test]
fn claiming_the_receivers_work_area_fits_a_small_task_stack() {
    use shackbox_modes::ft4_if::o705_ft4_start;
    use shackbox_modes::ft8_if::o705_ft8_start;
    use shackbox_modes::rxmode_if::{o705_rxmode_claim, o705_rxmode_release};
    use shackbox_modes::wsprrx_if::o705_wsprrx_start;
    let t = std::thread::Builder::new()
        .stack_size(SMALL_STACK)
        .spawn(|| {
            let mut r = Vec::new();
            for mode in 1..=3 {
                r.push(o705_rxmode_claim(mode));
                r.push(match mode {
                    1 => o705_ft8_start(),
                    3 => o705_wsprrx_start(),
                    _ => o705_ft4_start(),
                });
                r.push(o705_rxmode_release(mode));
            }
            r
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), vec![0; 9]);
}

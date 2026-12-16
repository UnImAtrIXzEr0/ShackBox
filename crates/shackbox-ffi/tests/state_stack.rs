//! The APRS state is a static set up on first use. On the radio the first
//! call comes from a task with a small stack (Open705's "aprs" task had
//! 16 kB), so that set-up must not build the state on the stack. Each call
//! here runs on a thread with a stack far smaller than the state.

use shackbox_modes::{sbx_aprs_frames_ok, sbx_aprs_on_frame, sbx_aprs_rx_start};

const SMALL_STACK: usize = 64 * 1024;

#[test]
fn first_use_fits_a_small_task_stack() {
    let t = std::thread::Builder::new()
        .stack_size(SMALL_STACK)
        .spawn(|| {
            sbx_aprs_on_frame(None);   // the first use: the state set up here
            sbx_aprs_rx_start();
            sbx_aprs_frames_ok()
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), 0);
}

/// The receivers' work area (most of a megabyte) is made in place by a
/// claim, and a slot started: none of it may be built on the caller's stack
/// (Open705's mode tasks have tens of kB).
#[test]
fn claiming_the_receivers_work_area_fits_a_small_task_stack() {
    use shackbox_modes::ft4_if::sbx_ft4_start;
    use shackbox_modes::ft8_if::sbx_ft8_start;
    use shackbox_modes::rxmode_if::{sbx_rxmode_claim, sbx_rxmode_release};
    use shackbox_modes::wsprrx_if::sbx_wsprrx_start;
    let t = std::thread::Builder::new()
        .stack_size(SMALL_STACK)
        .spawn(|| {
            let mut r = Vec::new();
            for mode in 1..=3 {
                r.push(sbx_rxmode_claim(mode));
                r.push(match mode {
                    1 => sbx_ft8_start(),
                    3 => sbx_wsprrx_start(),
                    _ => sbx_ft4_start(),
                });
                r.push(sbx_rxmode_release(mode));
            }
            r
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), vec![0; 9]);
}

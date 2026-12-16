//! The APRS state is a static set up on first use. On the radio the first
//! call comes from a task with a small stack (Open705's "aprs" task had
//! 16 kB), so that set-up must not build the state on the stack. Each call
//! here runs on a thread with a stack far smaller than the state.

use open705_modes::{o705_aprs_frames_ok, o705_aprs_on_frame, o705_aprs_rx_start};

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

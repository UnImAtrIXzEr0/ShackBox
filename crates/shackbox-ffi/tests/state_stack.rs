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

/// The work areas the caller lends (SSTV receiver about 31 kB, contest log
/// about 62 kB, emergency state about 12.6 kB) are made in place: making
/// them from a thread whose stack is smaller than the SSTV and contest
/// states must not overflow it.
#[test]
fn making_the_caller_memory_states_fits_a_small_task_stack() {
    use shackbox_modes::contest_if::{sbx_contest_count_in, sbx_contest_work_init, sbx_contest_work_size};
    use shackbox_modes::emergency_if::{sbx_emg_log_count_in, sbx_emg_work_init, sbx_emg_work_size};
    use shackbox_modes::sstv_if::{sbx_sstv_rxw_busy, sbx_sstv_rxw_init, sbx_sstv_rxw_size};
    let t = std::thread::Builder::new()
        .stack_size(16 * 1024)
        .spawn(|| {
            let mut r = Vec::new();
            let (s, c, e) = (sbx_sstv_rxw_size(0x3ff), sbx_contest_work_size(), sbx_emg_work_size());
            let mut mem = vec![0u8; s.max(c).max(e) as usize];
            let m = mem.as_mut_ptr().cast();
            // SAFETY: m is that many bytes, used for one state at a time.
            unsafe {
                r.push(sbx_sstv_rxw_init(m, s, 0x3ff));
                r.push(sbx_sstv_rxw_busy(m));
                r.push(sbx_contest_work_init(m, c));
                r.push(sbx_contest_count_in(m) as i32);
                r.push(sbx_emg_work_init(m, e));
                r.push(sbx_emg_log_count_in(m));
            }
            r
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), vec![0; 6]);
}

/// The Field Day network log (about 42 kB) is made in place by
/// `sbx_fdnet_init`, never built on the caller's stack first.
#[test]
fn starting_the_field_day_network_log_fits_a_small_task_stack() {
    use shackbox_modes::fdnet_if::{sbx_fdnet_init, sbx_fdnet_status};
    let t = std::thread::Builder::new()
        .stack_size(16 * 1024)
        .spawn(|| {
            let mut m = [0u8; 96];
            let r = sbx_fdnet_init(5);
            // SAFETY: m is 96 bytes.
            (r, unsafe { sbx_fdnet_status(m.as_mut_ptr(), 96) }, m[4])
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), (0, 8, 5));
}

/// The Field Day network log in memory the caller lends (about 42 kB) is
/// made in place, and remade in place for another node.
#[test]
fn making_the_field_day_network_log_in_caller_memory_fits_a_small_task_stack() {
    use shackbox_modes::fdnet_if::{sbx_fdnet_init_in, sbx_fdnet_status_in, sbx_fdnet_work_init, sbx_fdnet_work_size};
    let t = std::thread::Builder::new()
        .stack_size(16 * 1024)
        .spawn(|| {
            let size = sbx_fdnet_work_size();
            let mut mem = vec![0u8; size as usize];
            let w = mem.as_mut_ptr().cast();
            let mut m = [0u8; 96];
            // SAFETY: w is size bytes, m is 96.
            unsafe {
                let a = sbx_fdnet_work_init(w, size);
                let b = sbx_fdnet_init_in(w, 9);
                (a, b, sbx_fdnet_status_in(w, m.as_mut_ptr(), 96), m[4])
            }
        })
        .expect("thread");
    assert_eq!(t.join().expect("the call ran out of stack"), (0, 0, 8, 9));
}

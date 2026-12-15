//! The AX.25 C interface through the real AFSK modem: the global link
//! ("W1BAW-1", as Open705 would call it) talks to a second link in the test
//! ("N0CALL"), with every frame turned into audio and back.
use aprs::Aprs;
use ax25link::{Config, Link};
use core::ffi::c_int;
use open705_modes::ax25_if::*;
use open705_modes::*;

/// Frequency samples (Q15 of 4000 Hz) to discriminator units (5 a Hz).
fn disc(f: i16) -> i16 {
    (f as f32 * 4000.0 / 32767.0 * 5.0) as i16
}

struct Remote {
    link: Link,
    modem: Aprs,
}

impl Remote {
    fn new() -> Remote {
        let mut modem = Aprs::new();
        modem.init();
        let mut link = Link::new(aprs::ax25::Addr::parse("N0CALL").unwrap(), Config::DEFAULT);
        link.listen(true);
        Remote { link, modem }
    }

    /// Our frames to audio, into the global side's demodulator.
    fn transmit(&mut self) -> bool {
        let mut any = false;
        let mut buf = [0u8; 400];
        while !self.modem.modulator.busy() {
            let Some(n) = self.link.poll_tx(&mut buf) else { break };
            assert!(self.modem.modulator.send(&buf[..n]));
            let mut samples = Vec::new();
            while self.modem.modulator.busy() {
                samples.push(disc(self.modem.modulator.next_sample()));
            }
            samples.extend([0i16; 600]); // quiet after the frame
            unsafe { o705_aprs_rx_samples(samples.as_ptr(), samples.len() as c_int) };
            any = true;
        }
        any
    }
}

/// The global side's frames to audio, into the remote's demodulator.
fn global_transmit(r: &mut Remote) {
    while o705_aprs_tx_pending() != 0 {
        o705_aprs_tx_start();
        let mut samples = Vec::new();
        let mut out = [0i16; 3];
        while unsafe { o705_aprs_tx_sample(0, out.as_mut_ptr()) } != 0 {
            samples.extend(out.iter().map(|&f| disc(f)));
        }
        samples.extend([0i16; 600]);
        let link = &mut r.link;
        r.modem.rx_samples(&samples, &mut |frame| link.rx_frame(frame));
    }
}

fn step(r: &mut Remote) {
    global_transmit(r);
    r.transmit();
    o705_ax25_tick(100);
    r.link.tick(100);
}

#[test]
fn connect_exchange_data_and_disconnect_through_the_modem() {
    o705_aprs_rx_start();
    assert_eq!(unsafe { o705_ax25_set_call(c"W1BAW-1".as_ptr()) }, 0);
    let mut r = Remote::new();

    assert_eq!(unsafe { o705_ax25_connect(c"N0CALL".as_ptr(), core::ptr::null()) }, 0);
    for _ in 0..100 {
        step(&mut r);
    }
    assert_eq!(o705_ax25_state(), 2);
    assert_eq!(o705_ax25_poll_event(), 1);
    assert_eq!(r.link.state(), ax25link::State::Connected);

    // A message up and a reply down, both through the modem.
    let up: Vec<u8> = (0..600u32).map(|i| b'a' + (i % 26) as u8).collect();
    let mut sent = 0;
    let (mut got_up, mut got_down) = (Vec::new(), Vec::new());
    let reply = b"73 de N0CALL, got it";
    let mut replied = false;
    let mut buf = [0u8; 256];
    for _ in 0..3000 {
        sent += unsafe { o705_ax25_send(up[sent..].as_ptr(), (up.len() - sent) as c_int) } as usize;
        step(&mut r);
        let n = r.link.read(&mut buf);
        got_up.extend_from_slice(&buf[..n]);
        if got_up.len() == up.len() && !replied {
            replied = r.link.send(reply) == reply.len();
        }
        let n = unsafe { o705_ax25_read(buf.as_mut_ptr(), buf.len() as c_int) } as usize;
        got_down.extend_from_slice(&buf[..n]);
        if got_down.len() == reply.len() && o705_ax25_idle() == 1 {
            break;
        }
    }
    assert_eq!(got_up, up);
    assert_eq!(got_down, reply);

    let mut name = [0 as core::ffi::c_char; 16];
    let n = unsafe { o705_ax25_peer(name.as_mut_ptr(), 16) };
    assert_eq!(n, 6);

    o705_ax25_disconnect();
    for _ in 0..100 {
        step(&mut r);
    }
    assert_eq!(o705_ax25_state(), 0);
    assert_eq!(o705_ax25_poll_event(), 11);

    // With the channel busy a waiting frame is held; when it clears it goes.
    o705_ax25_set_channel_busy(1);
    assert_eq!(unsafe { o705_ax25_connect(c"N0CALL".as_ptr(), core::ptr::null()) }, 0);
    assert_eq!(o705_ax25_has_tx(), 0);
    assert_eq!(o705_aprs_tx_pending(), 0);
    o705_ax25_set_channel_busy(0);
    assert_eq!(o705_ax25_has_tx(), 1);
    assert_eq!(o705_aprs_tx_pending(), 1);
}

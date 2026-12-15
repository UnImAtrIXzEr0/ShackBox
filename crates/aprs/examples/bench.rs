//! Receive speed: seconds of discriminator processed per second of CPU.
//! `cargo run -p aprs --release --example bench`
use aprs::Aprs;
use std::time::Instant;

fn main() {
    let secs = 120;
    let n = 24_000 * secs;
    let mut x = vec![0i16; n];
    let mut s: u32 = 1;
    for (i, v) in x.iter_mut().enumerate() {
        s = s.wrapping_mul(1664525).wrapping_add(1013904223);
        let t = i as f32 / 24000.0;
        *v = ((2.0 * std::f32::consts::PI * 1200.0 * t).sin() * 15000.0) as i16
            + ((s >> 20) as i16 - 2048);
    }
    let mut a = Aprs::new();
    a.init();
    let t0 = Instant::now();
    let mut frames = 0;
    for c in x.chunks(240) {
        a.rx_samples(c, &mut |_| frames += 1);
    }
    let dt = t0.elapsed().as_secs_f64();
    println!(
        "{secs} s of discriminator in {:.3} s: {:.0}x real time, {:.0} ns/sample",
        dt,
        secs as f64 / dt,
        dt * 1e9 / n as f64
    );
}

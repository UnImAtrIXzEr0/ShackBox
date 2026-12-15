//! The modem end to end: the modulator's frequency is what an ideal FM
//! discriminator gives, so it is fed back (x5 units a Hz) through channel
//! impairments: noise, FM twist, clock error, carrier offset.
mod common;
use aprs::{afsk::Modulator, Aprs, DISC_PER_HZ};
use common::{frame_from_tnc2, Rng};

const FRAMES: [&str; 3] = [
    "W1BAW-9>APZ705,WIDE1-1,WIDE2-1:=4337.88N/07019.50W-RV on the road",
    "K1ABC>APRS:!4903.50N/07201.75W>088/036/A=001234 mobile",
    "N0CALL>APRS::W1BAW-9  :Hello there{42",
];

/// The modulator's output for a frame, in Hz at 24 kHz.
fn modulate(frame: &[u8], deviation: f32) -> Vec<f32> {
    let mut m = Modulator::new();
    m.init();
    m.deviation_hz = deviation;
    assert!(m.send(frame));
    let mut out = Vec::new();
    while m.busy() {
        out.push(m.next_hz());
    }
    out
}

struct Channel {
    noise_hz: f64,
    /// First-order shelf: +x dB on space (pre-emphasis) or -x dB; one pole
    /// reaches about 5 dB at most between 1200 and 2200 Hz.
    twist_db: f64,
    /// Receiver clock ratio (1.001 = 1000 ppm fast).
    clock: f64,
    offset_hz: f64,
}

fn run(ch: &Channel, seed: u64, deviation: f32) -> usize {
    let mut rng = Rng(seed);
    // Idle noise, then each frame, then idle.
    let mut hz: Vec<f64> = (0..2400).map(|_| 0.0).collect();
    for t in FRAMES {
        hz.extend(
            modulate(&frame_from_tnc2(t), deviation)
                .iter()
                .map(|&v| v as f64),
        );
        hz.extend((0..1200).map(|_| 0.0));
    }
    // Twist: mix the signal with its derivative so 2200 Hz is scaled by
    // 10^(twist/20) relative to 1200 Hz.
    if ch.twist_db != 0.0 {
        let g = 10f64.powf(ch.twist_db / 20.0);
        // |1 + jk f| at 1200 = a, at 2200 = b; choose k so b/a = g (g>1),
        // or apply the inverse via a one-pole low-pass (g<1).
        if g > 1.0 {
            let (f1, f2) = (1200.0f64, 2200.0f64);
            let k = ((g * g - 1.0) / (f2 * f2 - g * g * f1 * f1)).sqrt();
            let dt = 1.0 / 24000.0;
            let mut prev = 0.0;
            for v in hz.iter_mut() {
                let d = (*v - prev) / dt / (2.0 * std::f64::consts::PI);
                prev = *v;
                *v += k * d;
            }
        } else {
            // One-pole low-pass whose 2200/1200 gain ratio is g (down to
            // about -5 dB, the most one pole can do).
            let fc = ((1200.0f64.powi(2) - g * g * 2200.0f64.powi(2)) / (g * g - 1.0)).sqrt();
            let a = (-2.0 * std::f64::consts::PI * fc / 24000.0).exp();
            let mut y = 0.0;
            for v in hz.iter_mut() {
                y = a * y + (1.0 - a) * *v;
                *v = y;
            }
        }
    }
    // Clock error: resample by linear interpolation.
    let n = (hz.len() as f64 / ch.clock) as usize;
    let mut rx = Vec::with_capacity(n);
    for i in 0..n {
        let t = i as f64 * ch.clock;
        let j = t as usize;
        if j + 1 >= hz.len() {
            break;
        }
        let fr = t - j as f64;
        let v = hz[j] * (1.0 - fr) + hz[j + 1] * fr + ch.offset_hz + ch.noise_hz * rng.gauss();
        rx.push((v * DISC_PER_HZ as f64).clamp(-32767.0, 32767.0) as i16);
    }
    let mut a = Aprs::new();
    a.init();
    let mut got = Vec::new();
    for chunk in rx.chunks(240) {
        a.rx_samples(chunk, &mut |f| got.push(f.to_vec()));
    }
    let want: Vec<Vec<u8>> = FRAMES.iter().map(|t| frame_from_tnc2(t)).collect();
    want.iter().filter(|w| got.contains(w)).count()
}

const CLEAN: Channel = Channel {
    noise_hz: 0.0,
    twist_db: 0.0,
    clock: 1.0,
    offset_hz: 0.0,
};

#[test]
fn clean_loopback() {
    assert_eq!(run(&CLEAN, 1, 3000.0), 3);
}

#[test]
fn low_and_high_deviation() {
    assert_eq!(run(&CLEAN, 2, 1500.0), 3);
    assert_eq!(run(&CLEAN, 3, 3500.0), 3);
}

#[test]
fn pre_emphasis_and_de_emphasis_twist() {
    for tw in [4.5, -4.5] {
        let ch = Channel {
            twist_db: tw,
            ..CLEAN
        };
        assert_eq!(run(&ch, 4, 3000.0), 3, "twist {tw} dB");
    }
}

#[test]
fn clock_error_and_carrier_offset() {
    let ch = Channel {
        clock: 1.002,
        offset_hz: 600.0,
        ..CLEAN
    };
    assert_eq!(run(&ch, 5, 3000.0), 3);
    let ch = Channel {
        clock: 0.998,
        offset_hz: -600.0,
        ..CLEAN
    };
    assert_eq!(run(&ch, 6, 3000.0), 3);
}

#[test]
fn moderate_noise() {
    let ch = Channel {
        noise_hz: 700.0,
        twist_db: 3.0,
        clock: 1.0005,
        offset_hz: 200.0,
    };
    let mut total = 0;
    for seed in 10..20 {
        total += run(&ch, seed, 3000.0);
    }
    assert!(total >= 28, "decoded {total} of 30");
}

/// Not a pass/fail test: prints decode rate against noise.
/// `cargo test -p aprs --release -- --ignored --nocapture noise_sweep`
#[test]
#[ignore]
fn noise_sweep() {
    for noise in [0.0, 500.0, 800.0, 1000.0, 1200.0, 1500.0, 2000.0] {
        let ch = Channel {
            noise_hz: noise,
            ..CLEAN
        };
        let ok: usize = (0..20).map(|s| run(&ch, 100 + s, 3000.0)).sum();
        println!("noise {noise:>6} Hz rms: {ok:>2}/60 frames");
    }
}

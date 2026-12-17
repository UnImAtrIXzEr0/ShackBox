//! Measurements of the DSB/ISB demodulators and modulators on synthetic
//! complex baseband. Run with `--nocapture` to see the numbers.
use sideband::{Band, Mode, Rx, Tx, RATES};
use std::f64::consts::PI;

/// Hann-windowed single-frequency DFT power of `x` at `f` (real signal).
fn tone_power(x: &[f32], f: f64, fs: f64) -> f64 {
    let n = x.len() as f64;
    let (mut re, mut im, mut wsum) = (0.0, 0.0, 0.0);
    for (k, &v) in x.iter().enumerate() {
        let w = 0.5 - 0.5 * (2.0 * PI * k as f64 / n).cos();
        let a = 2.0 * PI * f * k as f64 / fs;
        re += w * v as f64 * a.cos();
        im -= w * v as f64 * a.sin();
        wsum += w;
    }
    (re * re + im * im) / (wsum * wsum) * 4.0
}

fn db(p: f64) -> f64 {
    10.0 * p.max(1e-30).log10()
}

/// In-place radix-2 complex FFT.
fn fft(re: &mut [f64], im: &mut [f64]) {
    let n = re.len();
    let mut j = 0;
    for i in 1..n {
        let mut bit = n >> 1;
        while j & bit != 0 {
            j ^= bit;
            bit >>= 1;
        }
        j |= bit;
        if i < j {
            re.swap(i, j);
            im.swap(i, j);
        }
    }
    let mut len = 2;
    while len <= n {
        let a = -2.0 * PI / len as f64;
        for s in (0..n).step_by(len) {
            for k in 0..len / 2 {
                let (wr, wi) = ((a * k as f64).cos(), (a * k as f64).sin());
                let (ur, ui) = (re[s + k], im[s + k]);
                let (vr, vi) = (re[s + k + len / 2], im[s + k + len / 2]);
                let (tr, ti) = (vr * wr - vi * wi, vr * wi + vi * wr);
                re[s + k] = ur + tr;
                im[s + k] = ui + ti;
                re[s + k + len / 2] = ur - tr;
                im[s + k + len / 2] = ui - ti;
            }
        }
        len <<= 1;
    }
}

/// Welch power spectrum of complex samples, bins from -fs/2 to fs/2
/// (index 0 is -fs/2), segment `n`, half overlap, Blackman-Harris window.
fn spectrum(iq: &[(f32, f32)], n: usize) -> Vec<f64> {
    let w: Vec<f64> = (0..n)
        .map(|k| {
            let t = 2.0 * PI * k as f64 / n as f64;
            0.35875 - 0.48829 * t.cos() + 0.14128 * (2.0 * t).cos() - 0.01168 * (3.0 * t).cos()
        })
        .collect();
    let mut acc = vec![0.0; n];
    let mut s = 0;
    while s + n <= iq.len() {
        let mut re: Vec<f64> = (0..n).map(|k| iq[s + k].0 as f64 * w[k]).collect();
        let mut im: Vec<f64> = (0..n).map(|k| iq[s + k].1 as f64 * w[k]).collect();
        fft(&mut re, &mut im);
        for k in 0..n {
            acc[(k + n / 2) % n] += re[k] * re[k] + im[k] * im[k];
        }
        s += n / 2;
    }
    acc
}

/// Frequency of spectrum bin `k`.
fn bin_hz(k: usize, n: usize, fs: f64) -> f64 {
    (k as f64 - (n / 2) as f64) * fs / n as f64
}

/// The bandwidth holding 99 % of the power (0.5 % cut from each end).
fn occupied_bw(spec: &[f64], fs: f64) -> f64 {
    let total: f64 = spec.iter().sum();
    let n = spec.len();
    let mut c = 0.0;
    let mut lo = 0;
    for (k, p) in spec.iter().enumerate() {
        c += p;
        if c >= 0.005 * total {
            lo = k;
            break;
        }
    }
    c = 0.0;
    let mut hi = n - 1;
    for (k, p) in spec.iter().enumerate().rev() {
        c += p;
        if c >= 0.005 * total {
            hi = k;
            break;
        }
    }
    bin_hz(hi, n, fs) - bin_hz(lo, n, fs)
}

/// Noise-like test audio: a deterministic LCG, scaled to about -12 dBFS.
fn noise(len: usize, seed: u32) -> Vec<f32> {
    let mut s = seed;
    (0..len)
        .map(|_| {
            s = s.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
            ((s >> 8) as f32 / (1u32 << 24) as f32 - 0.5) * 0.5
        })
        .collect()
}

#[test]
fn isb_receive_separates_the_sidebands() {
    for &rate in &RATES {
        let fs = rate as f64;
        let len = rate as usize / 2;
        let mut worst_rej = f64::MAX;
        let (mut gmin, mut gmax) = (f64::MAX, f64::MIN);
        let mut f = 300.0;
        while f <= 2700.0 {
            // Tone on the upper side only, then on the lower side only.
            for side in [1.0f64, -1.0] {
                let mut rx = Rx::new(rate, Mode::Isb).unwrap();
                let mut up = Vec::new();
                let mut lo = Vec::new();
                for k in 0..len {
                    let a = 2.0 * PI * f * k as f64 / fs;
                    let (u, l) = rx.process(0.5 * a.cos() as f32, (0.5 * side * a.sin()) as f32);
                    if k >= len / 4 {
                        up.push(u);
                        lo.push(l);
                    }
                }
                let (want, other) = if side > 0.0 { (&up, &lo) } else { (&lo, &up) };
                let pw = tone_power(want, f, fs);
                let po = tone_power(other, f, fs);
                worst_rej = worst_rej.min(db(pw / po));
                if (400.0..=2600.0).contains(&f) {
                    let g = db(pw / 0.25);
                    gmin = gmin.min(g);
                    gmax = gmax.max(g);
                }
            }
            f += 100.0;
        }
        println!(
            "ISB rx {rate} Hz: worst sideband rejection 300..2700 Hz {worst_rej:.1} dB; \
             gain 400..2600 Hz {gmin:.2}..{gmax:.2} dB"
        );
        assert!(worst_rej > 60.0, "rejection {worst_rej:.1} dB at {rate}");
        assert!(
            gmin > -0.5 && gmax < 0.5,
            "passband {gmin:.2}..{gmax:.2} dB at {rate}"
        );
    }
}

#[test]
fn isb_receive_attenuates_outside_the_band() {
    let rate = 12_000;
    let fs = rate as f64;
    for (f, max_db) in [(50.0, -40.0), (3500.0, -40.0), (4500.0, -60.0)] {
        let mut rx = Rx::new(rate, Mode::Isb).unwrap();
        let mut up = Vec::new();
        for k in 0..6000 {
            let a = 2.0 * PI * f * k as f64 / fs;
            let (u, _) = rx.process(0.5 * a.cos() as f32, 0.5 * a.sin() as f32);
            if k >= 1500 {
                up.push(u);
            }
        }
        let g = db(tone_power(&up, f, fs) / 0.25);
        println!("ISB rx 12 kHz, upper channel at {f} Hz: {g:.1} dB");
        assert!(g < max_db, "{f} Hz passes at {g:.1} dB");
    }
}

/// Speech-like test audio: two tones under a slow syllable envelope with
/// short pauses.
fn speechy(k: usize, fs: f64) -> f64 {
    let t = k as f64 / fs;
    let env = (0.5 + 0.5 * (2.0 * PI * 3.0 * t).sin()).powi(2);
    env * (0.35 * (2.0 * PI * 523.0 * t).sin() + 0.25 * (2.0 * PI * 1187.0 * t).sin())
}

/// Best normalised correlation of `y` against `x` delayed by `d` in a range.
fn best_corr(x: &[f64], y: &[f32], d0: usize, start: usize) -> f64 {
    let mut best = 0.0f64;
    for d in d0.saturating_sub(3)..=d0 + 3 {
        let (mut sxy, mut sxx, mut syy) = (0.0, 0.0, 0.0);
        for k in start..y.len() {
            let a = x[k - d];
            let b = y[k] as f64;
            sxy += a * b;
            sxx += a * a;
            syy += b * b;
        }
        let c = sxy / (sxx * syy).sqrt();
        if c.abs() > best.abs() {
            best = c;
        }
    }
    best
}

#[test]
fn dsb_receive_locks_to_the_suppressed_carrier() {
    for &rate in &RATES {
        let fs = rate as f64;
        for &(df, ph) in &[(0.0, 1.0), (3.0, -2.0), (-12.0, 0.4), (30.0, 2.5)] {
            let len = rate as usize * 3;
            let audio: Vec<f64> = (0..len).map(|k| speechy(k, fs)).collect();
            let mut rx = Rx::new(rate, Mode::Dsb).unwrap();
            let mut out = Vec::with_capacity(len);
            for (k, a) in audio.iter().enumerate() {
                let p = 2.0 * PI * df * k as f64 / fs + ph;
                out.push(rx.process((a * p.cos()) as f32, (a * p.sin()) as f32).0);
            }
            let c = best_corr(&audio, &out, rx.delay(), len / 2);
            println!(
                "DSB rx {rate} Hz, carrier {df:+} Hz phase {ph:+}: correlation {c:+.4}, \
                 offset found {:+.2} Hz, lock {:.3}",
                rx.offset_hz(),
                rx.lock()
            );
            assert!(c.abs() > 0.995, "correlation {c}");
            assert!((rx.offset_hz() as f64 - df).abs() < 0.5);
            assert!(rx.lock() > 0.9);
        }
    }
}

#[test]
fn dsb_receive_in_noise() {
    let rate = 12_000;
    let fs = rate as f64;
    let len = rate as usize * 4;
    let audio: Vec<f64> = (0..len).map(|k| speechy(k, fs)).collect();
    // Noise at half the `noise` level: each part has variance 0.0052 over
    // the whole 6 kHz, of which 2.4/6 falls in the 300..2700 Hz band.
    let ni: Vec<f32> = noise(len, 1).iter().map(|v| v * 0.5).collect();
    let nq: Vec<f32> = noise(len, 2).iter().map(|v| v * 0.5).collect();
    let sig = audio[len / 2..].iter().map(|a| a * a).sum::<f64>() / (len / 2) as f64;
    let snr = sig / (0.25 * 0.25 / 12.0 * 2400.0 / 6000.0);
    // The best a perfect demodulator could do: sqrt(snr / (snr + 1)).
    let ideal = (snr / (snr + 1.0)).sqrt();
    let mut rx = Rx::new(rate, Mode::Dsb).unwrap();
    let mut out = Vec::with_capacity(len);
    for (k, a) in audio.iter().enumerate() {
        let p = 2.0 * PI * 7.0 * k as f64 / fs + 0.8;
        out.push(
            rx.process((a * p.cos()) as f32 + ni[k], (a * p.sin()) as f32 + nq[k])
                .0,
        );
    }
    let c = best_corr(&audio, &out, rx.delay(), len / 2);
    println!(
        "DSB rx 12 kHz in noise (SNR {:.1} dB in 2.4 kHz), +7 Hz: correlation {c:+.4} (ideal {ideal:.4}), \
         offset {:+.2} Hz, lock {:.3}",
        10.0 * snr.log10(),
        rx.offset_hz(),
        rx.lock()
    );
    assert!(c.abs() > ideal - 0.02);
    assert!((rx.offset_hz() - 7.0).abs() < 1.0);
}

#[test]
fn dsb_receive_without_costas_loses_level_to_phase() {
    // With the loop off a phase error p scales the audio by cos p.
    let rate = 12_000;
    let fs = rate as f64;
    let mut rx = Rx::new(rate, Mode::Dsb).unwrap();
    rx.set_costas(false);
    let mut out = Vec::new();
    for k in 0..12_000 {
        let a = 0.5 * (2.0 * PI * 1000.0 * k as f64 / fs).sin();
        out.push(
            rx.process((a * 1.0f64.cos()) as f32, (a * 1.0f64.sin()) as f32)
                .0,
        );
    }
    let g = (tone_power(&out[3000..], 1000.0, fs) / 0.25).sqrt();
    println!(
        "DSB rx, loop off, 1 rad phase error: level {g:.4} (cos 1 = {:.4})",
        1.0f64.cos()
    );
    assert!((g - 1.0f64.cos()).abs() < 0.01);
}

#[test]
fn dsb_transmit_suppresses_the_carrier() {
    for &rate in &RATES {
        let fs = rate as f64;
        let mut tx = Tx::new(rate, Mode::Dsb).unwrap();
        let mut iq = Vec::new();
        for k in 0..rate as usize {
            // A large DC offset on the audio: it must not become carrier.
            let a = 0.2 + 0.5 * (2.0 * PI * 1000.0 * k as f64 / fs).sin();
            iq.push(tx.process(a as f32, 0.0));
        }
        let i: Vec<f32> = iq[rate as usize / 4..].iter().map(|v| v.0).collect();
        let q_max = iq.iter().map(|v| v.1.abs()).fold(0.0, f32::max);
        let side = tone_power(&i, 1000.0, fs);
        let carrier = tone_power(&i, 0.0, fs);
        let dbc = db(carrier / side);
        println!("DSB tx {rate} Hz: carrier {dbc:.1} dB below one sideband pair (DC offset -14 dBFS on the audio)");
        assert!(dbc < -60.0);
        assert_eq!(q_max, 0.0);
    }
}

#[test]
fn dsb_and_isb_occupy_twice_the_bandwidth_of_ssb() {
    for &rate in &RATES {
        let fs = rate as f64;
        let len = rate as usize * 4;
        let a = noise(len, 7);
        let b = noise(len, 9);
        let run = |mode: Mode| {
            let mut tx = Tx::new(rate, mode).unwrap();
            let v: Vec<(f32, f32)> = (0..len).map(|k| tx.process(a[k], b[k])).collect();
            v[rate as usize / 10..].to_vec()
        };
        let n = 4096;
        let usb = spectrum(&run(Mode::Usb), n);
        let lsb = spectrum(&run(Mode::Lsb), n);
        let dsb = spectrum(&run(Mode::Dsb), n);
        let isb = spectrum(&run(Mode::Isb), n);
        let bu = occupied_bw(&usb, fs);
        let bl = occupied_bw(&lsb, fs);
        let bd = occupied_bw(&dsb, fs);
        let bi = occupied_bw(&isb, fs);
        // Power outside +-3200 Hz, relative to all.
        let out_of_band = |s: &[f64]| {
            let tot: f64 = s.iter().sum();
            let o: f64 = s
                .iter()
                .enumerate()
                .filter(|(k, _)| bin_hz(*k, n, fs).abs() > 3200.0)
                .map(|(_, p)| p)
                .sum();
            db(o / tot)
        };
        // SSB: power on the wrong side.
        let wrong_side = |s: &[f64], upper: bool| {
            let tot: f64 = s.iter().sum();
            let o: f64 = s
                .iter()
                .enumerate()
                .filter(|(k, _)| {
                    let f = bin_hz(*k, n, fs);
                    if upper {
                        f < -150.0
                    } else {
                        f > 150.0
                    }
                })
                .map(|(_, p)| p)
                .sum();
            db(o / tot)
        };
        println!(
            "tx {rate} Hz, 99% occupied bandwidth: USB {bu:.0} Hz, LSB {bl:.0} Hz, DSB {bd:.0} Hz, \
             ISB {bi:.0} Hz; DSB/USB {:.3}, ISB/USB {:.3}; outside +-3200 Hz: DSB {:.1} dB, ISB {:.1} dB; \
             SSB opposite side: USB {:.1} dB, LSB {:.1} dB",
            bd / bu,
            bi / bu,
            out_of_band(&dsb),
            out_of_band(&isb),
            wrong_side(&usb, true),
            wrong_side(&lsb, false),
        );
        assert!((1.9..=2.3).contains(&(bd / bu)), "DSB/USB {}", bd / bu);
        assert!((1.9..=2.3).contains(&(bi / bu)), "ISB/USB {}", bi / bu);
        assert!((bu - bl).abs() < 50.0);
        assert!(out_of_band(&dsb) < -60.0);
        assert!(out_of_band(&isb) < -60.0);
        assert!(wrong_side(&usb, true) < -60.0);
        assert!(wrong_side(&lsb, false) < -60.0);
    }
}

#[test]
fn isb_transmit_then_receive_keeps_the_channels_apart() {
    for &rate in &RATES {
        let fs = rate as f64;
        let len = rate as usize;
        let mut tx = Tx::new(rate, Mode::Isb).unwrap();
        let mut rx = Rx::new(rate, Mode::Isb).unwrap();
        let (mut up, mut lo) = (Vec::new(), Vec::new());
        for k in 0..len {
            let t = k as f64 / fs;
            let u = 0.8 * (2.0 * PI * 800.0 * t).sin();
            let l = 0.8 * (2.0 * PI * 1700.0 * t).sin();
            let (i, q) = tx.process(u as f32, l as f32);
            assert!(i.abs() <= 1.0 && q.abs() <= 1.0);
            let (a, b) = rx.process(i, q);
            if k >= len / 4 {
                up.push(a);
                lo.push(b);
            }
        }
        let u_in_u = tone_power(&up, 800.0, fs);
        let l_in_u = tone_power(&up, 1700.0, fs);
        let l_in_l = tone_power(&lo, 1700.0, fs);
        let u_in_l = tone_power(&lo, 800.0, fs);
        let gain = db(u_in_u / 0.64);
        println!(
            "ISB tx->rx {rate} Hz: upper level {gain:.2} dB (0.5 = -6.02), lower into upper {:.1} dB, \
             upper into lower {:.1} dB",
            db(l_in_u / u_in_u),
            db(u_in_l / l_in_l)
        );
        assert!((gain + 6.02).abs() < 0.3);
        assert!(db(l_in_u / u_in_u) < -60.0);
        assert!(db(u_in_l / l_in_l) < -60.0);
    }
}

#[test]
fn q15_buffers() {
    let mut tx = Tx::new(12_000, Mode::Isb).unwrap();
    let u: Vec<i16> = (0..480)
        .map(|k| ((k as f64 * 0.4).sin() * 16000.0) as i16)
        .collect();
    let l: Vec<i16> = (0..400)
        .map(|k| ((k as f64 * 0.9).sin() * 16000.0) as i16)
        .collect();
    let mut iq = vec![0i16; 2 * 480];
    // ISB needs both: the shorter channel sets the count.
    assert_eq!(tx.process_q15(&u, &l, &mut iq), 400);
    let mut rx = Rx::new(12_000, Mode::Isb).unwrap();
    let mut st = vec![0i16; 2 * 300];
    // Output room for 300 stereo pairs.
    assert_eq!(rx.process_q15(&iq[..800], &mut st), 300);
    let mut rx = Rx::new(12_000, Mode::Dsb).unwrap();
    let mut mono = vec![0i16; 400];
    assert_eq!(rx.process_q15(&iq[..800], &mut mono), 400);
    // LSB takes its audio from `lower`; `upper` may be empty.
    let mut tx = Tx::new(12_000, Mode::Lsb).unwrap();
    assert_eq!(tx.process_q15(&[], &l, &mut iq), 400);
    // DSB from `upper` alone.
    let mut tx = Tx::new(12_000, Mode::Dsb).unwrap();
    assert_eq!(tx.process_q15(&u, &[], &mut iq), 480);
    assert!(iq.chunks(2).all(|p| p[1] == 0));
    // Odd and empty buffers.
    assert_eq!(tx.process_q15(&[], &[], &mut iq), 0);
    assert_eq!(rx.process_q15(&[1, 2, 3], &mut mono), 1);
}

#[test]
fn set_band_narrows_the_filter() {
    let rate = 12_000;
    let fs = rate as f64;
    let mut rx = Rx::new(rate, Mode::Isb).unwrap();
    rx.set_band(Band { lo: 300, hi: 1800 }).unwrap();
    let mut up = Vec::new();
    for k in 0..6000 {
        let a = 2.0 * PI * 2500.0 * k as f64 / fs;
        let (u, _) = rx.process(0.5 * a.cos() as f32, 0.5 * a.sin() as f32);
        if k >= 1500 {
            up.push(u);
        }
    }
    let g = db(tone_power(&up, 2500.0, fs) / 0.25);
    println!("ISB rx band 300..1800, tone 2500 Hz: {g:.1} dB");
    assert!(g < -40.0);
}

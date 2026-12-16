//! FT4 receive on synthetic 12 kHz audio.
//!
//! The signals come from a test-only synthesiser written from the QEX 2020
//! paper's description (section 5): continuous phase, the frequency
//! deviation a sum of Gaussian-smoothed pulses with BT = 1, tones 20.833 Hz
//! apart, and a raised-cosine amplitude ramp over the first and last
//! (ramp) symbols. Nothing here has been checked against a real FT4
//! transmission.
use ft8::ft4::{self, Receiver, SYMBOLS, SYMBOL_SAMPLES, TONE_HZ};
use ft8::rx::{Spot, MAX_SPOTS};

const RATE: f64 = 12_000.0;
const CYCLE: usize = 90_000;

struct Rng(u64);
impl Rng {
    fn gauss(&mut self) -> f32 {
        let mut s = 0.0;
        for _ in 0..12 {
            self.0 = self
                .0
                .wrapping_mul(6364136223846793005)
                .wrapping_add(1442695040888963407);
            s += (self.0 >> 40) as f32 / (1u64 << 24) as f32;
        }
        s - 6.0
    }
}

/// The frequency pulse of the paper's equation (3), BT = 1, `t` in symbols
/// from the pulse's centre.
fn pulse(t: f64) -> f64 {
    let k = std::f64::consts::PI * (2.0 / std::f64::consts::LN_2).sqrt();
    let bt = 1.0;
    0.5 * (libm::erf(k * bt * (t + 0.5)) - libm::erf(k * bt * (t - 0.5)))
}

/// Add one FT4 transmission of `text` to `a`, its lowest tone at `f0`,
/// starting `start_s` into the cycle, peak amplitude `amp`.
fn add(a: &mut [f32], text: &str, f0: f64, start_s: f64, amp: f64) {
    let tones = ft4::symbols(&ft8::message::pack(text).unwrap());
    let n_sym = SYMBOL_SAMPLES as f64;
    let first = (start_s * RATE).round() as i64;
    let total = SYMBOLS * SYMBOL_SAMPLES;
    let mut phase = 0.0f64;
    for i in 0..total {
        let t = (i as f64 + 0.5) / n_sym; // in symbols
                                          // Each symbol's pulse reaches about 1.5 symbols either side.
        let k0 = (t as usize).saturating_sub(2);
        let mut dev = 0.0;
        for (k, &tone) in tones.iter().enumerate().skip(k0).take(5) {
            dev += tone as f64 * pulse(t - k as f64 - 0.5);
        }
        // Before the first and after the last symbol, the end tones held.
        if t < 2.0 {
            dev += tones[0] as f64 * (0..3).map(|j| pulse(t + j as f64 + 0.5)).sum::<f64>();
        }
        if t > SYMBOLS as f64 - 2.0 {
            dev += tones[SYMBOLS - 1] as f64
                * (0..3)
                    .map(|j| pulse(t - (SYMBOLS + j) as f64 - 0.5))
                    .sum::<f64>();
        }
        let f = f0 + TONE_HZ as f64 * dev;
        phase += 2.0 * std::f64::consts::PI * f / RATE;
        let env = if t < 1.0 {
            0.5 * (1.0 - (std::f64::consts::PI * t).cos())
        } else if t > SYMBOLS as f64 - 1.0 {
            0.5 * (1.0 - (std::f64::consts::PI * (SYMBOLS as f64 - t)).cos())
        } else {
            1.0
        };
        let n = first + i as i64;
        if n >= 0 && (n as usize) < a.len() {
            a[n as usize] += (amp * env * phase.sin()) as f32;
        }
    }
}

/// Noise sigma per sample for a tone of amplitude `amp` to be `snr_db` in
/// 2500 Hz (the noise is white over 6000 Hz).
fn sigma_for(amp: f32, snr_db: f32) -> f32 {
    let sig = amp * amp / 2.0;
    let n2500 = sig / libm::powf(10.0, snr_db / 10.0);
    libm::sqrtf(n2500 * 6000.0 / 2500.0)
}

/// Signals (text, Hz, start s, dB) and noise for `snr_ref` dB at full amplitude.
fn cycle(signals: &[(&str, f64, f64, f32)], snr_ref: f32, seed: u64) -> Vec<f32> {
    let mut a = vec![0.0f32; CYCLE];
    let amp = 3000.0f32;
    for (t, f, s, db) in signals {
        add(
            &mut a,
            t,
            *f,
            *s,
            (amp * libm::powf(10.0, (db - snr_ref) / 20.0)) as f64,
        );
    }
    let sg = sigma_for(amp, snr_ref);
    let mut r = Rng(seed);
    for x in a.iter_mut() {
        *x += sg * r.gauss();
    }
    a
}

fn receive(a: Vec<f32>, passes: usize) -> Vec<Spot> {
    std::thread::Builder::new()
        .stack_size(16 << 20)
        .spawn(move || {
            let mut rx = Box::new(Receiver::new());
            rx.start();
            let i: Vec<i16> = a
                .iter()
                .map(|&x| x.clamp(-32000.0, 32000.0) as i16)
                .collect();
            for c in i.chunks(480) {
                rx.push(c);
            }
            let mut out = [None; MAX_SPOTS];
            let n = rx.finish_passes(&mut out, passes);
            out.iter().take(n).flatten().copied().collect()
        })
        .unwrap()
        .join()
        .unwrap()
}

fn texts(r: &[Spot]) -> Vec<String> {
    r.iter().map(|s| s.text.as_str().to_string()).collect()
}

#[test]
fn a_clean_signal_decodes_with_its_frequency_and_timing() {
    let r = receive(cycle(&[("CQ K1ABC FN42", 1234.0, 0.5, 0.0)], 0.0, 1), 3);
    assert_eq!(texts(&r), ["CQ K1ABC FN42"]);
    let s = r[0];
    // Reported to the bin (10.4 Hz) and frame (12 ms) the search found:
    // within one of each.
    assert!((s.freq_hz - 1234.0).abs() < 10.5, "freq {}", s.freq_hz);
    assert!(s.dt_s.abs() < 0.025, "dt {}", s.dt_s);
}

#[test]
fn the_messages_of_a_contact_go_through() {
    let qso = [
        "CQ K1ABC FN42",
        "K1ABC W1AW EL98",
        "W1AW K1ABC -15",
        "K1ABC W1AW R-12",
        "W1AW K1ABC RR73",
        "K1ABC W1AW 73",
        "CQ TEST W9XYZ FN31",
    ];
    for (i, m) in qso.iter().enumerate() {
        let r = receive(
            cycle(
                &[(m, 600.0 + 250.0 * i as f64, 0.5, -5.0)],
                -5.0,
                10 + i as u64,
            ),
            1,
        );
        assert_eq!(texts(&r), [*m]);
    }
}

#[test]
fn frequencies_across_the_passband_and_both_timing_offsets_are_found() {
    for (i, (f, start)) in [
        (150.0, 0.5),
        (2900.0, 0.5),
        (1000.0, 0.0),
        (1000.0, -0.4),
        (1700.0, 1.9),
        (2210.3, 1.13),
    ]
    .iter()
    .enumerate()
    {
        let r = receive(
            cycle(
                &[("W1AW K1ABC R-07", *f, *start, -8.0)],
                -8.0,
                20 + i as u64,
            ),
            1,
        );
        let s = r
            .iter()
            .find(|s| s.text.as_str() == "W1AW K1ABC R-07")
            .unwrap_or_else(|| panic!("{f} Hz at {start} s"));
        assert!((s.freq_hz as f64 - f).abs() < 10.5, "{f} Hz: {}", s.freq_hz);
        assert!(
            (s.dt_s as f64 - (start - 0.5)).abs() < 0.025,
            "{start} s: dt {}",
            s.dt_s
        );
    }
}

#[test]
fn several_signals_at_once_all_decode() {
    let sigs = [
        ("CQ K1ABC FN42", 400.0, 0.5, -6.0),
        ("K1ABC W1AW EL98", 900.0, 0.6, -8.0),
        ("W1AW K1ABC -15", 1450.0, 0.4, -10.0),
        ("CQ W9XYZ FN31", 2000.0, 0.7, -7.0),
        ("W9XYZ PA9XYZ R-03", 2600.0, 0.5, -9.0),
    ];
    let r = receive(cycle(&sigs, -6.0, 30), 3);
    for (t, ..) in sigs {
        assert!(
            texts(&r).iter().any(|x| x == t),
            "missing {t}: {:?}",
            texts(&r)
        );
    }
    assert_eq!(r.len(), sigs.len(), "{:?}", texts(&r));
}

#[test]
fn a_weak_signal_under_a_strong_one_comes_out_after_subtraction() {
    // 12 dB apart, one tone from each other: the strong signal's tones sit
    // in the weak one's bins until it has been decoded and taken out. (At
    // 16 dB it comes out only two tones away, at 20 dB not at all: the fit
    // of one pure tone a symbol leaves the GFSK transitions behind.)
    let sigs = [
        ("CQ K1ABC FN42", 1000.0, 0.5, 0.0),
        ("W1AW W9XYZ RR73", 1000.0 + TONE_HZ as f64, 0.6, -12.0),
    ];
    let mut ok = 0;
    for seed in 0..4 {
        let mut a = vec![0.0f32; CYCLE];
        for (t, f, s, db) in sigs {
            add(&mut a, t, f, s, 6000.0 * 10f64.powf(db / 20.0));
        }
        let mut r = Rng(40 + seed);
        for x in a.iter_mut() {
            *x += 30.0 * r.gauss();
        }
        let (one, all) = (receive(a.clone(), 1), receive(a, 3));
        assert!(texts(&one).iter().any(|t| t == "CQ K1ABC FN42"));
        assert!(texts(&all).iter().any(|t| t == "CQ K1ABC FN42"));
        for q in &one {
            assert!(all.iter().any(|f| f.text == q.text));
        }
        if texts(&all).iter().any(|t| t == "W1AW W9XYZ RR73")
            && !texts(&one).iter().any(|t| t == "W1AW W9XYZ RR73")
        {
            ok += 1;
        }
    }
    assert_eq!(
        ok, 4,
        "the weak one came out only after subtraction in {ok} of 4"
    );
}

#[test]
fn noise_alone_decodes_nothing() {
    for seed in 50..60 {
        let mut a = vec![0.0f32; CYCLE];
        let mut r = Rng(seed);
        for x in a.iter_mut() {
            *x = 800.0 * r.gauss();
        }
        assert!(receive(a, 3).is_empty(), "seed {seed}");
    }
}

#[test]
fn an_ft8_signal_is_not_read_as_ft4_nor_ft4_as_ft8() {
    // FT8 audio into the FT4 receiver: nothing (different sync, tones and
    // scrambling).
    let mut a = vec![0.0f32; CYCLE];
    let syms = ft8::symbols(&ft8::message::pack("CQ K1ABC FN42").unwrap());
    let mut phase = 0.0f64;
    for (k, &t) in syms.iter().enumerate() {
        let w = 2.0 * std::f64::consts::PI * (1000.0 + 6.25 * t as f64) / RATE;
        for i in 0..1920 {
            let n = 6000 + k * 1920 + i;
            if n < a.len() {
                a[n] = (3000.0 * phase.sin()) as f32;
            }
            phase += w;
        }
    }
    assert!(receive(a, 3).is_empty());
    // FT4 audio into the FT8 receiver: nothing.
    let mut b = vec![0.0f32; 180_000];
    add(&mut b, "CQ K1ABC FN42", 1000.0, 0.5, 3000.0);
    let r = std::thread::Builder::new()
        .stack_size(16 << 20)
        .spawn(move || {
            let mut rx = Box::new(ft8::rx::Receiver::new());
            rx.start();
            let i: Vec<i16> = b.iter().map(|&x| x as i16).collect();
            rx.push(&i);
            let mut out = [None; MAX_SPOTS];
            rx.finish(&mut out)
        })
        .unwrap()
        .join()
        .unwrap();
    assert_eq!(r, 0);
}

/// Decodes out of `n` at each SNR, one signal a cycle, random frequency
/// and start.
fn rate(snr: f32, n: u64, seed0: u64) -> u64 {
    let mut ok = 0;
    for s in 0..n {
        let mut r = Rng(seed0 + s);
        let f = 300.0 + 2400.0 * (r.gauss() as f64 / 12.0 + 0.5).clamp(0.0, 1.0);
        let start = 0.3 + 0.4 * (r.gauss() as f64 / 12.0 + 0.5);
        let got = receive(
            cycle(&[("W1AW K1ABC -15", f, start, snr)], snr, seed0 * 7 + s),
            3,
        );
        if texts(&got).iter().any(|t| t == "W1AW K1ABC -15") {
            ok += 1;
        }
        // Never a wrong message.
        assert!(
            got.iter().all(|g| g.text.as_str() == "W1AW K1ABC -15"),
            "{:?}",
            texts(&got)
        );
    }
    ok
}

#[test]
fn weak_signals_decode_down_to_about_minus_13_db_with_a_plausible_snr() {
    // Measured (threshold_sweep, 40 cycles each): 39 at -12 dB, 31 at -13,
    // 21 at -14, 4 at -15, none at -16. The paper's threshold for belief
    // propagation on single symbols, which is what this receiver does, is
    // -15.3 dB in AWGN (-17.5 dB with its full decoder): about 1.3 dB better.
    assert!(rate(-12.0, 10, 100) >= 9);
    assert!(rate(-13.0, 10, 200) >= 6);
    let r = receive(cycle(&[("CQ K1ABC FN42", 1500.0, 0.5, -10.0)], -10.0, 7), 3);
    let s = r.first().expect("decoded at -10 dB");
    assert!((s.snr_db + 10.0).abs() < 3.0, "snr {}", s.snr_db);
}

/// The decode rate against SNR, for the record (cargo test --release -p ft8
/// --test ft4 -- --ignored --nocapture).
#[test]
#[ignore]
fn threshold_sweep() {
    for snr in [-10.0, -11.0, -12.0, -13.0, -14.0, -15.0, -16.0, -17.0] {
        println!(
            "{snr} dB: {} of 40",
            rate(snr, 40, 1000 + (-snr * 100.0) as u64)
        );
    }
}

/// What a cycle costs against an FT8 slot on this machine, both with ten
/// signals and the same noise (cargo test --release -p ft8 --test ft4 --
/// --ignored --nocapture relative_cost).
#[test]
#[ignore]
fn relative_cost() {
    use std::time::Instant;
    let calls = [
        "CQ K1ABC FN42",
        "K1ABC W1AW EL98",
        "W1AW K1ABC -15",
        "CQ W9XYZ FN31",
        "W9XYZ PA9XYZ R-03",
        "PA9XYZ W9XYZ RR73",
        "CQ W1AW FN31",
        "W1AW G4ABC -07",
        "G4ABC W1AW R-09",
        "CQ DX PA9XYZ EN52",
    ];
    std::thread::Builder::new()
        .stack_size(16 << 20)
        .spawn(move || {
          // Ten signals, then noise alone (every candidate fails the LDPC
          // decoder after all its iterations: the most work a round does).
          for n_sig in [calls.len(), 0] {
            // FT4.
            let mut a = vec![0.0f32; CYCLE];
            for (i, c) in calls.iter().take(n_sig).enumerate() {
                add(&mut a, c, 300.0 + 260.0 * i as f64, 0.4 + 0.03 * i as f64, 600.0);
            }
            let mut r = Rng(5);
            for x in a.iter_mut() {
                *x += 400.0 * r.gauss();
            }
            let a4: Vec<i16> = a.iter().map(|&x| x as i16).collect();
            // FT8: the same calls, as FT8.
            let mut b = vec![0.0f32; 180_000];
            for (i, c) in calls.iter().take(n_sig).enumerate() {
                let syms = ft8::symbols(&ft8::message::pack(c).unwrap());
                let mut ph = 0.0f64;
                let f0 = 300.0 + 260.0 * i as f64;
                for (k, &t) in syms.iter().enumerate() {
                    let w = 2.0 * std::f64::consts::PI * (f0 + 6.25 * t as f64) / RATE;
                    for j in 0..1920 {
                        b[6000 + 360 * i + k * 1920 + j] += (600.0 * ph.sin()) as f32;
                        ph += w;
                    }
                }
            }
            for x in b.iter_mut() {
                *x += 400.0 * r.gauss();
            }
            let a8: Vec<i16> = b.iter().map(|&x| x as i16).collect();
            for passes in [1, 3] {
                let mut out = [None; MAX_SPOTS];
                let mut rx4 = Box::new(Receiver::new());
                rx4.start();
                let t = Instant::now();
                rx4.push(&a4);
                let (p4, t) = (t.elapsed(), Instant::now());
                let n4 = rx4.finish_passes(&mut out, passes);
                let f4 = t.elapsed();
                let mut rx8 = Box::new(ft8::rx::Receiver::new());
                rx8.start();
                let t = Instant::now();
                rx8.push(&a8);
                let (p8, t) = (t.elapsed(), Instant::now());
                let n8 = rx8.finish_passes(&mut out, passes);
                let f8 = t.elapsed();
                println!(
                    "COST {n_sig} signals, {passes} round(s): FT4 push {:?} finish {:?} ({n4} decodes); FT8 push {:?} finish {:?} ({n8} decodes); finish FT4/FT8 {:.2}",
                    p4, f4, p8, f8, f4.as_secs_f64() / f8.as_secs_f64()
                );
            }
          }
        })
        .unwrap()
        .join()
        .unwrap();
}

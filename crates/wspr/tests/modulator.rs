//! The modulator's frequency samples carry the symbols, at the right pace.
use wspr::modulator::{seconds_to_start, Modulator, SAMPLES_PER_SYMBOL, TOTAL_SAMPLES};
use wspr::{symbols, SYMBOLS};

fn run(m: &mut Modulator) -> Vec<i16> {
    std::iter::from_fn(|| m.next_sample()).collect()
}

#[test]
fn samples_carry_the_symbols() {
    let syms = symbols("W1BAW", "FN43", 23).unwrap();
    let mut m = Modulator::new();
    assert!(!m.busy());
    m.start(&syms);
    let f = run(&mut m);
    assert_eq!(f.len() as u32, TOTAL_SAMPLES);
    assert!(!m.busy());
    // Within a symbol the frequency is constant, and ordering of tones follows
    // ordering of symbols, with equal steps between neighbours.
    let tone: Vec<i16> = f
        .chunks(SAMPLES_PER_SYMBOL as usize)
        .map(|c| {
            assert!(c.iter().all(|&v| v == c[0]));
            c[0]
        })
        .collect();
    assert_eq!(tone.len(), SYMBOLS);
    for a in 0..SYMBOLS {
        for b in 0..SYMBOLS {
            assert_eq!(syms[a] < syms[b], tone[a] < tone[b]);
        }
        let step = (tone[a] - tone[0]) as i32 - (syms[a] as i32 - syms[0] as i32) * 12;
        assert_eq!(step, 0);
    }
}

#[test]
fn offset_shifts_every_tone_equally_and_abort_stops() {
    let syms = symbols("K1JT", "FN20", 30).unwrap();
    let (mut a, mut b) = (Modulator::new(), Modulator::new());
    b.set_offset_hz(1500);
    a.start(&syms);
    b.start(&syms);
    let (fa, fb) = (run(&mut a), run(&mut b));
    let d = fb[0] - fa[0];
    assert!(d > 0 && fa.iter().zip(&fb).all(|(x, y)| y - x == d));
    b.start(&syms);
    b.next_sample();
    b.abort();
    assert!(!b.busy() && b.next_sample().is_none());
}

#[test]
fn start_is_one_second_into_an_even_minute() {
    for now in [0u32, 1, 2, 59, 60, 61, 119, 120, 121, 1_797_299_297] {
        let w = seconds_to_start(now);
        assert!(w <= 120);
        assert_eq!((now + w) % 120, 1);
    }
}

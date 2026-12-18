//! What the XARA modem costs: heap high-water mark and processing time,
//! measured on the PC through the C interface's `Link` (two modems joined
//! by their audio, each mode carrying data both ways).
//!
//! The heap is counted by a wrapper round the system allocator that also
//! charges what the radio's arena (`xara_heap`) would add per block: a
//! two-word header and rounding to two words. Sizes here are 64-bit, so
//! for the 32-bit radio the figure is on the high side (pointers and
//! `usize` are half the size there). The test fails if the high-water
//! mark reaches `HEAP_MIN`, the size the firmware is told to lend.
//!
//! The time is wall time on this PC for the receiving and transmitting
//! station work per second of audio; docs/XARA_PORT.md scales it to the
//! radio.
use shackbox_modes::xara_if::{HEAP_MIN, Link, MODE_FM_NARROW, MODE_FM_WIDE, ST_CONNECTED};
use std::alloc::{GlobalAlloc, Layout, System};
use std::sync::atomic::{AtomicUsize, Ordering};
use std::time::Instant;

struct Counting;

static LIVE: AtomicUsize = AtomicUsize::new(0);
static PEAK: AtomicUsize = AtomicUsize::new(0);

/// What the arena would take for this block (two-word header, two-word
/// grain), on this machine's word size.
fn charge(l: Layout) -> usize {
    let w = 2 * core::mem::size_of::<usize>();
    let pad = l.align().saturating_sub(w);
    w + (l.size().max(1) + pad).div_ceil(w) * w
}

// SAFETY: passes every call to the system allocator unchanged; only counts.
unsafe impl GlobalAlloc for Counting {
    unsafe fn alloc(&self, l: Layout) -> *mut u8 {
        // SAFETY: as System.
        let p = unsafe { System.alloc(l) };
        if !p.is_null() {
            let now = LIVE.fetch_add(charge(l), Ordering::Relaxed) + charge(l);
            PEAK.fetch_max(now, Ordering::Relaxed);
        }
        p
    }

    unsafe fn dealloc(&self, p: *mut u8, l: Layout) {
        LIVE.fetch_sub(charge(l), Ordering::Relaxed);
        // SAFETY: as System.
        unsafe { System.dealloc(p, l) }
    }
}

#[global_allocator]
static A: Counting = Counting;

struct Cost {
    peak: usize,
    secs_audio: f64,
    secs_cpu: f64,
    delivered: bool,
}

/// One modem's peak: A calls B, sends `n` bytes, B replies; both run on a
/// shared clock in 10 ms blocks with a little noise.
fn run(mode: i32, n: usize, ms: usize) -> Cost {
    let base = LIVE.load(Ordering::Relaxed);
    PEAK.store(base, Ordering::Relaxed);
    let mut a = Link::new("N0CALL", mode).expect("mode");
    let mut b = Link::new("K1ABC", mode).expect("mode");
    let fm = mode == MODE_FM_NARROW || mode == MODE_FM_WIDE;
    let blk = if fm { 240 } else { 120 };
    let rate = if fm { 24_000.0 } else { 12_000.0 };
    let (mut ab, mut ba) = (vec![0i16; blk], vec![0i16; blk]);
    let mut seed = 5u32;
    let mut noise = move || {
        seed = seed.wrapping_mul(1_103_515_245).wrapping_add(12_345);
        ((seed >> 16) as i32 % 64 - 32) as i16
    };
    // FM: frequency out (Q15 of 4000 Hz) becomes the discriminator in (5 a Hz).
    let carry = |v: i16| if fm { (i32::from(v) * 4000 * 5 / 32768) as i16 } else { v };
    let msg: Vec<u8> = (0..n as u32).map(|i| (i * 13 + 1) as u8).collect();
    assert!(a.connect("K1ABC"));
    let (mut got, mut sent) = (Vec::new(), false);
    let mut cpu = 0.0;
    let mut blocks = 0;
    for _ in 0..ms / 10 {
        let ra: Vec<i16> = ba.iter().map(|&v| carry(v).saturating_add(noise())).collect();
        let rb: Vec<i16> = ab.iter().map(|&v| carry(v).saturating_add(noise())).collect();
        let t = Instant::now();
        if fm {
            a.fm_process(&ra, &mut ab);
            b.fm_process(&rb, &mut ba);
        } else {
            a.hf_process(&ra, &mut ab);
            b.hf_process(&rb, &mut ba);
        }
        cpu += t.elapsed().as_secs_f64();
        blocks += 1;
        if a.state() == ST_CONNECTED && !sent {
            sent = true;
            a.send(&msg);
        }
        let mut buf = [0u8; 512];
        let k = b.read(&mut buf);
        got.extend_from_slice(&buf[..k]);
        if got.len() >= n {
            break;
        }
    }
    Cost {
        peak: PEAK.load(Ordering::Relaxed) - base,
        secs_audio: blocks as f64 * blk as f64 / rate,
        secs_cpu: cpu / 2.0,
        delivered: got == msg,
    }
}

#[test]
fn heap_high_water_and_time_per_mode() {
    let mut worst = 0;
    for (name, mode) in [("HF 500", 500), ("HF 2300", 2300), ("HF 2750", 2750), ("FM narrow", MODE_FM_NARROW), ("FM wide", MODE_FM_WIDE)] {
        let c = run(mode, 4000, 600_000);
        eprintln!(
            "xara cost {name}: heap peak {} kB, {:.1} s audio, {:.3} s PC time per station ({:.1} ms per second of audio), delivered {}",
            c.peak / 1024,
            c.secs_audio,
            c.secs_cpu,
            1000.0 * c.secs_cpu / c.secs_audio.max(1e-9),
            c.delivered
        );
        assert!(c.delivered, "{name}: 4000 bytes not delivered");
        worst = worst.max(c.peak);
    }
    eprintln!("xara cost: worst heap peak {} kB of {} kB lent", worst / 1024, HEAP_MIN / 1024);
    assert!(worst < HEAP_MIN, "heap peak {worst} reaches HEAP_MIN {HEAP_MIN}");
}

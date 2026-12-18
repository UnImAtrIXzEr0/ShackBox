//! LZHUF against wl2k-go's published test vectors (tests/data, see
//! docs/PROVENANCE.md) and round trips.

use winlink::lzhuf::{self, Error, Lzhuf};

fn load(name: &str) -> Vec<u8> {
    std::fs::read(format!("{}/tests/data/{name}", env!("CARGO_MANIFEST_DIR"))).unwrap()
}

fn work() -> Box<Lzhuf> {
    Box::new(Lzhuf::new())
}

#[test]
fn decodes_wl2k_go_vectors() {
    for name in ["gettysburg.txt", "e.txt"] {
        let text = load(name);
        let lzh = load(&format!("{name}.lzh"));
        let (_, size) = lzhuf::header(&lzh).unwrap();
        assert_eq!(size as usize, text.len());
        let mut out = vec![0u8; text.len()];
        let n = lzhuf::decompress(&mut work(), &lzh, &mut out).unwrap();
        assert_eq!(n, text.len());
        assert!(out == text, "{name} differs");
    }
}

#[test]
fn our_encoding_is_byte_identical_to_wl2k_go() {
    for name in ["gettysburg.txt", "e.txt"] {
        let text = load(name);
        let theirs = load(&format!("{name}.lzh"));
        let mut buf = vec![0u8; text.len() * 2 + 64];
        let n = lzhuf::compress(&mut work(), &text, &mut buf).unwrap();
        let ours = &buf[..n];
        println!(
            "{name}: {} bytes, ours {n}, wl2k-go {}, identical {}",
            text.len(),
            theirs.len(),
            ours == &theirs[..]
        );
        let mut out = vec![0u8; text.len()];
        assert_eq!(
            lzhuf::decompress(&mut work(), ours, &mut out).unwrap(),
            text.len()
        );
        assert!(out == text);
        // the same algorithm and settings: byte for byte the same output
        assert!(
            ours == &theirs[..],
            "{name}: encoding differs from wl2k-go's"
        );
    }
}

struct Rng(u64);
impl Rng {
    fn next(&mut self) -> u64 {
        self.0 = self
            .0
            .wrapping_mul(6364136223846793005)
            .wrapping_add(1442695040888963407);
        self.0 >> 33
    }
}

fn round_trip(data: &[u8]) -> usize {
    let mut buf = vec![0u8; data.len() * 2 + 64];
    let n = lzhuf::compress(&mut work(), data, &mut buf).unwrap();
    let mut out = vec![0u8; data.len()];
    assert_eq!(
        lzhuf::decompress(&mut work(), &buf[..n], &mut out).unwrap(),
        data.len()
    );
    assert!(out == data);
    n
}

#[test]
fn round_trips() {
    assert_eq!(round_trip(b""), 6);
    round_trip(b"A");
    round_trip(b"AB");
    round_trip(&[b' '; 5000]);
    round_trip(&[0u8; 70000]);
    let mut r = Rng(5);
    for len in [1, 2, 3, 59, 60, 61, 2047, 2048, 2049, 10000] {
        let random: Vec<u8> = (0..len).map(|_| r.next() as u8).collect();
        round_trip(&random);
        // repetitive data with few symbols: deep, skewed Huffman trees
        let skewed: Vec<u8> = (0..len * 5)
            .map(|_| {
                if r.next().is_multiple_of(50) {
                    (r.next() % 256) as u8
                } else {
                    b'x'
                }
            })
            .collect();
        round_trip(&skewed);
    }
}

#[test]
fn compresses_text() {
    let text = load("gettysburg.txt");
    assert!(round_trip(&text) < text.len() * 2 / 3);
}

#[test]
fn every_flipped_byte_is_refused() {
    let text = load("gettysburg.txt");
    let lzh = load("gettysburg.txt.lzh");
    let mut out = vec![0u8; text.len() + 10];
    for i in 0..lzh.len() {
        for bit in [0x01u8, 0x80] {
            let mut bad = lzh.clone();
            bad[i] ^= bit;
            let r = lzhuf::decompress(&mut work(), &bad, &mut out);
            // the CRC catches every single-bit error
            assert!(r.is_err(), "byte {i} bit {bit:x}: {r:?}");
        }
    }
}

#[test]
fn every_truncation_is_refused() {
    let lzh = load("gettysburg.txt.lzh");
    let mut out = vec![0u8; 4096];
    for cut in 0..lzh.len() {
        assert!(
            lzhuf::decompress(&mut work(), &lzh[..cut], &mut out).is_err(),
            "cut {cut}"
        );
    }
}

#[test]
fn small_output_buffers_are_errors_not_panics() {
    let text = load("gettysburg.txt");
    let lzh = load("gettysburg.txt.lzh");
    let mut out = vec![0u8; text.len() - 1];
    assert_eq!(
        lzhuf::decompress(&mut work(), &lzh, &mut out),
        Err(Error::OutputFull)
    );
    for cap in [0, 5, 6, 100, 500] {
        let mut buf = vec![0u8; cap];
        assert_eq!(
            lzhuf::compress(&mut work(), &text, &mut buf),
            Err(Error::OutputFull),
            "cap {cap}"
        );
    }
}

#[test]
fn random_garbage_never_panics() {
    let mut r = Rng(77);
    let mut out = vec![0u8; 3000];
    for _ in 0..3000 {
        let len = (r.next() % 300) as usize;
        let mut junk: Vec<u8> = (0..len).map(|_| r.next() as u8).collect();
        if junk.len() >= 6 {
            // a believable length and a correct CRC, so the decoder runs
            let size = (r.next() % 3000) as u32;
            junk[2..6].copy_from_slice(&size.to_le_bytes());
            let crc = winlink::crc::crc16(&junk[2..]);
            junk[..2].copy_from_slice(&crc.to_le_bytes());
        }
        let _ = lzhuf::decompress(&mut work(), &junk, &mut out);
    }
}

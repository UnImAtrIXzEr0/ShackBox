//! IMA ADPCM against an independent encoder, records end to end, slots and
//! the WAV header. Run with `--nocapture` for the numbers.
use voicemem::{
    crc32, slot_file, wav_header, Error, Header, Player, Recorder, Slots, State, HEADER_LEN,
};

/// Reference vector: 64 samples, their IMA ADPCM codes and decoded samples
/// as made by Python's `audioop.lin2adpcm` / `adpcm2lin` (the audioop-lts
/// package, run as a tool; state starts at predictor 0, index 0). See
/// docs/PROVENANCE.md.
const IN: [i16; 64] = [
    2000, 4064, 7649, 10328, 11787, 11852, 10515, 9935, 4417, 376, -3708, -7354, -10131, -11711,
    -9905, -10692, -8214, -4765, -753, 3347, 7053, 11924, 11622, 11946, 10857, 8485, 5109, 1129,
    -984, -6745, -9708, -11523, -11976, -11013, -8747, -3447, -1503, 2617, 6429, 9481, 3423, 3598,
    5347, 2700, 1734, 563, -674, -1832, -2773, -1387, 32767, -32768, -2773, -1832, -674, 563, 3734,
    2700, 3347, 3598, 3423, 2844, 1928, 2785,
];
const CODES: [u8; 64] = [
    7, 7, 7, 7, 7, 7, 7, 7, 9, 13, 11, 11, 11, 9, 2, 9, 4, 4, 4, 3, 3, 5, 8, 0, 8, 10, 11, 13, 9,
    13, 9, 9, 8, 1, 1, 5, 1, 2, 3, 2, 13, 8, 1, 9, 9, 8, 9, 9, 9, 1, 7, 15, 1, 0, 0, 0, 1, 8, 0, 8,
    0, 8, 8, 0,
];
const OUT: [i16; 64] = [
    11, 41, 104, 240, 533, 1164, 2521, 5431, 4185, 27, -3847, -7369, -10571, -11817, -9927, -10957,
    -8146, -4744, -627, 3247, 6769, 11801, 11132, 11740, 11187, 8671, 5469, 896, -929, -7017,
    -9448, -11657, -12326, -10501, -8841, -3306, -1097, 2251, 6511, 9278, 3743, 3007, 5015, 3190,
    1530, 1027, -345, -1591, -2725, -1695, 2989, -7056, -2750, -1445, -259, 819, 3760, 2869, 3679,
    2943, 3612, 3004, 2451, 2954,
];

#[test]
fn adpcm_matches_the_reference() {
    let mut e = State::default();
    let codes: Vec<u8> = IN.iter().map(|&x| e.encode(x)).collect();
    assert_eq!(codes, CODES);
    let mut d = State::default();
    let out: Vec<i16> = CODES.iter().map(|&c| d.decode(c)).collect();
    assert_eq!(out, OUT);
    // Both ends finish in the same state as the reference (2954, 65).
    assert_eq!(
        e,
        State {
            pred: 2954,
            index: 65
        }
    );
    assert_eq!(e, d);
}

fn speechy(n: usize) -> Vec<i16> {
    (0..n)
        .map(|k| {
            let t = k as f64 / 8000.0;
            let env = (0.5 + 0.5 * (2.0 * std::f64::consts::PI * 3.0 * t).sin()).powi(2);
            (env * (9000.0 * (2.0 * std::f64::consts::PI * 350.0 * t).sin()
                + 5000.0 * (2.0 * std::f64::consts::PI * 1320.0 * t).sin())) as i16
        })
        .collect()
}

fn snr_db(a: &[i16], b: &[i16]) -> f64 {
    let s: f64 = a.iter().map(|&x| f64::from(x).powi(2)).sum();
    let n: f64 = a
        .iter()
        .zip(b)
        .map(|(&x, &y)| (f64::from(x) - f64::from(y)).powi(2))
        .sum();
    10.0 * (s / n).log10()
}

/// Record `pcm` in pieces of `piece` samples into a file image.
fn record(pcm: &[i16], piece: usize, max: u32) -> (Vec<u8>, Header) {
    let mut r = Recorder::new(b"CQ POTA", 3, 8000, max);
    let mut data = Vec::new();
    let mut buf = [0u8; 37];
    let mut rest = pcm;
    while !rest.is_empty() && !r.full() {
        let k = piece.min(rest.len());
        let (taken, wrote) = r.push(&rest[..k], &mut buf);
        data.extend_from_slice(&buf[..wrote]);
        rest = &rest[taken..];
        assert!(taken > 0 || r.full());
    }
    let mut tail = [0u8; 1];
    let (n, h) = r.finish(&mut tail);
    data.extend_from_slice(&tail[..n]);
    let mut file = h.to_bytes().to_vec();
    file.extend_from_slice(&data);
    (file, h)
}

fn play(file: &[u8], piece: usize, room: usize) -> (Vec<i16>, Result<(), Error>) {
    let mut p = match Player::new(&file[..HEADER_LEN]) {
        Ok(p) => p,
        Err(e) => return (vec![], Err(e)),
    };
    let mut out = Vec::new();
    let mut pcm = vec![0i16; room];
    let mut rest = &file[HEADER_LEN..];
    loop {
        let k = piece.min(rest.len());
        let (taken, wrote) = p.push(&rest[..k], &mut pcm);
        out.extend_from_slice(&pcm[..wrote]);
        rest = &rest[taken..];
        if taken == 0 {
            break;
        }
    }
    (out, p.finish())
}

#[test]
fn records_round_trip_in_any_pieces() {
    for &len in &[0usize, 1, 2, 3, 8001, 40_000] {
        let pcm = speechy(len);
        for &(rp, pp, room) in &[
            (1usize, 1usize, 2usize),
            (7, 3, 5),
            (160, 64, 128),
            (4096, 4096, 8192),
        ] {
            let (file, h) = record(&pcm, rp, u32::MAX);
            assert_eq!(h.samples as usize, len);
            assert_eq!(file.len(), HEADER_LEN + len.div_ceil(2));
            let (out, ok) = play(&file, pp, room);
            assert_eq!(ok, Ok(()), "len {len} pieces {rp}/{pp}/{room}");
            assert_eq!(out.len(), len);
            // The same decode as one straight pass.
            let mut e = State::default();
            let mut d = State::default();
            let direct: Vec<i16> = pcm.iter().map(|&x| d.decode(e.encode(x))).collect();
            assert_eq!(out, direct);
        }
    }
    let pcm = speechy(40_000);
    let (file, _) = record(&pcm, 160, u32::MAX);
    let (out, _) = play(&file, 4096, 8192);
    let snr = snr_db(&pcm[800..], &out[800..]);
    println!(
        "IMA ADPCM speech-like 5 s: SNR {snr:.1} dB, {} bytes for 40000 samples",
        file.len()
    );
    assert!(snr > 20.0);
}

#[test]
fn level_is_kept() {
    // A 1 kHz tone at -6 dBFS comes back within 0.5 dB. (IMA ADPCM itself
    // raises this tone by 0.24 dB: audioop's encoder gives the same.)
    let pcm: Vec<i16> = (0..16_000)
        .map(|k| (16384.0 * (2.0 * std::f64::consts::PI * 1000.0 * k as f64 / 8000.0).sin()) as i16)
        .collect();
    let (file, _) = record(&pcm, 500, u32::MAX);
    let (out, ok) = play(&file, 500, 1000);
    assert_eq!(ok, Ok(()));
    // The 1 kHz part's amplitude (a fit of sine and cosine), so the
    // coding noise is not counted as level.
    let amp = |v: &[i16]| {
        let (mut c, mut s) = (0.0, 0.0);
        for (k, &x) in v.iter().enumerate().skip(8000) {
            let a = 2.0 * std::f64::consts::PI * 1000.0 * k as f64 / 8000.0;
            c += f64::from(x) * a.cos();
            s += f64::from(x) * a.sin();
        }
        (c * c + s * s).sqrt()
    };
    let db = 20.0 * (amp(&out) / amp(&pcm)).log10();
    println!(
        "1 kHz -6 dBFS: level change {db:+.3} dB, SNR {:.1} dB",
        snr_db(&pcm[8000..], &out[8000..])
    );
    assert!(db.abs() < 0.5);
}

#[test]
fn the_length_limit_stops_recording() {
    let pcm = speechy(10_000);
    let (file, h) = record(&pcm, 333, 4001);
    assert_eq!(h.samples, 4001);
    assert_eq!(file.len(), HEADER_LEN + 2001);
    let (out, ok) = play(&file, 100, 100);
    assert_eq!((out.len(), ok), (4001, Ok(())));
}

#[test]
fn damage_is_found() {
    let (file, h) = record(&speechy(3000), 100, u32::MAX);
    // Every single flipped bit, in the header or the data, is refused.
    let mut refused = 0;
    for k in 0..file.len() {
        for bit in 0..8 {
            let mut f = file.clone();
            f[k] ^= 1 << bit;
            let (_, r) = play(&f, 512, 1024);
            assert!(r.is_err(), "byte {k} bit {bit}");
            refused += 1;
        }
    }
    println!("{refused} single-bit flips refused");
    // Cut short.
    let (_, r) = play(&file[..file.len() - 1], 512, 1024);
    assert_eq!(r, Err(Error::Short));
    // Header errors by kind.
    let mut f = file.clone();
    f[0] = b'X';
    assert_eq!(Player::new(&f).err(), Some(Error::Magic));
    let mut f = file.clone();
    f[4] = 2;
    assert_eq!(Player::new(&f).err(), Some(Error::Version));
    let mut f = file.clone();
    f[5] = 9;
    assert_eq!(Player::new(&f).err(), Some(Error::Codec));
    let mut f = file.clone();
    f[16] ^= 1;
    assert_eq!(Player::new(&f).err(), Some(Error::Field));
    assert_eq!(Player::new(&file[..20]).err(), Some(Error::Short));
    // The header reads back as written.
    let back = Header::parse(&file).unwrap();
    assert_eq!(back, h);
    assert_eq!(back.name_str(), b"CQ POTA");
    assert_eq!(back.mode, 3);
    // The CRC is the plain CRC-32 of the whole file without its CRC field.
    let mut whole = file[..36].to_vec();
    whole.extend_from_slice(&file[HEADER_LEN..]);
    assert_eq!(crc32(0, &whole), h.crc);
}

#[test]
fn names_are_cleaned() {
    let r = Recorder::new(b"a\x01b\xffcdefghijklmnop", 0, 8000, 10);
    let mut r = r;
    let (_, h) = r.finish(&mut []);
    assert_eq!(h.name_str(), b"a_b_cdefghij");
    let mut r = Recorder::new(b"CQ\0junk", 0, 8000, 10);
    let (_, h) = r.finish(&mut []);
    assert_eq!(h.name_str(), b"CQ");
}

#[test]
fn slots() {
    assert_eq!(&slot_file(0).unwrap()[..9], b"VMEM1.SBV");
    assert_eq!(&slot_file(7).unwrap()[..9], b"VMEM8.SBV");
    assert_eq!(slot_file(8), None);
    let mut s = Slots::new();
    assert_eq!(s.first_free(), Some(0));
    let (_, h) = record(&speechy(12_000), 100, u32::MAX);
    s.set(0, Some(&h));
    s.set(1, Some(&h));
    s.set(3, Some(&h));
    assert_eq!(s.first_free(), Some(2));
    assert_eq!(s.length_ms(0), 1500);
    assert_eq!(s.length_ms(2), 0);
    assert_eq!(s.name(1), Some(&b"CQ POTA"[..]));
    assert_eq!(s.name(2), None);
    s.set(1, None);
    assert!(!s.is_used(1));
    assert_eq!(s.first_free(), Some(1));
    for i in 0..8 {
        s.set(i, Some(&h));
    }
    assert_eq!(s.first_free(), None);
    s.set(99, None); // ignored
}

#[test]
fn wav_header_fields() {
    let h = wav_header(8000, 8000);
    assert_eq!(&h[0..4], b"RIFF");
    assert_eq!(u32::from_le_bytes(h[4..8].try_into().unwrap()), 36 + 16_000);
    assert_eq!(&h[8..16], b"WAVEfmt ");
    assert_eq!(u16::from_le_bytes([h[20], h[21]]), 1); // PCM
    assert_eq!(u16::from_le_bytes([h[22], h[23]]), 1); // mono
    assert_eq!(u32::from_le_bytes(h[24..28].try_into().unwrap()), 8000);
    assert_eq!(u32::from_le_bytes(h[28..32].try_into().unwrap()), 16_000);
    assert_eq!(u16::from_le_bytes([h[32], h[33]]), 2);
    assert_eq!(u16::from_le_bytes([h[34], h[35]]), 16);
    assert_eq!(&h[36..40], b"data");
    assert_eq!(u32::from_le_bytes(h[40..44].try_into().unwrap()), 16_000);
}

#[test]
fn wav_export_reads_in_python() {
    // Write a memory out as WAV and, when python3 is there, read it back
    // with Python's own wave module.
    let pcm = speechy(8000);
    let (file, h) = record(&pcm, 160, u32::MAX);
    let (out, ok) = play(&file, 512, 1024);
    assert_eq!(ok, Ok(()));
    let mut wav = wav_header(h.samples, u32::from(h.rate)).to_vec();
    for x in &out {
        wav.extend_from_slice(&x.to_le_bytes());
    }
    let path = std::env::temp_dir().join(format!("voicemem_test_{}.wav", std::process::id()));
    std::fs::write(&path, &wav).unwrap();
    let r = std::process::Command::new("python3")
        .arg("-c")
        .arg("import wave,sys; w=wave.open(sys.argv[1]); print(w.getnchannels(), w.getsampwidth(), w.getframerate(), w.getnframes())")
        .arg(&path)
        .output();
    let _ = std::fs::remove_file(&path);
    match r {
        Ok(o) if o.status.success() => {
            let s = String::from_utf8_lossy(&o.stdout);
            println!("python wave: {s}");
            assert_eq!(s.trim(), "1 2 8000 8000");
        }
        _ => println!("python3 not available: WAV not cross-read"),
    }
}

#![allow(dead_code)]
use aprs::ax25::{encode_ui, Addr};

/// Build a UI frame (no FCS) from TNC2 text "SRC>DST,DIGI:info".
pub fn frame_from_tnc2(s: &str) -> Vec<u8> {
    let (head, info) = s.split_once(':').unwrap();
    let (src, rest) = head.split_once('>').unwrap();
    let mut parts = rest.split(',');
    let dst = Addr::parse(parts.next().unwrap()).unwrap();
    let digis: Vec<Addr> = parts.map(|p| Addr::parse(p).unwrap()).collect();
    let src = Addr::parse(src).unwrap();
    let mut out = vec![0u8; 400];
    let n = encode_ui(&dst, &src, &digis, info.as_bytes(), &mut out).unwrap();
    out.truncate(n);
    out
}

/// Small deterministic RNG (xorshift) with a Gaussian helper.
pub struct Rng(pub u64);
impl Rng {
    pub fn next_u32(&mut self) -> u32 {
        let mut x = self.0;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.0 = x;
        (x >> 32) as u32
    }
    pub fn uniform(&mut self) -> f64 {
        (self.next_u32() as f64 + 0.5) / 4294967296.0
    }
    pub fn gauss(&mut self) -> f64 {
        let (u1, u2) = (self.uniform(), self.uniform());
        (-2.0 * u1.ln()).sqrt() * (2.0 * std::f64::consts::PI * u2).cos()
    }
}

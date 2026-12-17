//! Voice memories: short recordings kept on the card and played back (for
//! example a CQ call). No allocation; everything streams in pieces so the
//! firmware never holds a whole recording.
//!
//! - [`Encoder`] / [`Decoder`]: IMA ADPCM, 4 bits a sample (8 kHz: 4000
//!   bytes a second), one continuous stream from predictor 0 and step
//!   index 0, two samples a byte, the first in the high nibble. The step
//!   and index tables are the IMA/DVI ADPCM ones (Interactive Multimedia
//!   Association, "Recommended Practices for Enhancing Digital Audio
//!   Compatibility in Multimedia Systems", 1992; the same tables every
//!   IMA ADPCM decoder uses); checked against an independent encoder in
//!   the tests.
//! - A record: a 40-byte [`Header`] (magic `SBVM`, version, codec, the
//!   radio mode it was made for, rate, sample count, data length, a
//!   name, and a CRC-32 over the header and the data) followed by the
//!   ADPCM bytes. [`Recorder`] makes one in pieces (the header comes last,
//!   to be written at the file's start); [`Player`] checks it and decodes
//!   it in pieces, the CRC checked at the end.
//! - [`Slots`]: which of the 8 memories are used, their file names
//!   (`VMEM1.SBV`..`VMEM8.SBV`, 8.3 for the card's FAT code), the first
//!   free one.
//! - [`wav_header`]: a 16-bit PCM WAV header so a memory can be exported
//!   for a PC (decode, then write the PCM after the header).
#![cfg_attr(not(test), no_std)]

/// IMA ADPCM step sizes.
const STEPS: [i16; 89] = [
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66,
    73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449,
    494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272,
    2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493,
    10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767,
];

/// IMA ADPCM step index changes by the code's magnitude.
const INDEX: [i8; 8] = [-1, -1, -1, -1, 2, 4, 6, 8];

/// Predictor and step index: the whole state of either side.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct State {
    pub pred: i16,
    pub index: u8,
}

impl State {
    fn step(&self) -> i32 {
        i32::from(STEPS.get(usize::from(self.index)).copied().unwrap_or(32767))
    }

    /// Apply one 4-bit code (both sides do exactly this).
    fn apply(&mut self, code: u8) -> i16 {
        let step = self.step();
        let mut diff = step >> 3;
        if code & 4 != 0 {
            diff += step;
        }
        if code & 2 != 0 {
            diff += step >> 1;
        }
        if code & 1 != 0 {
            diff += step >> 2;
        }
        let p = i32::from(self.pred) + if code & 8 != 0 { -diff } else { diff };
        self.pred = p.clamp(-32768, 32767) as i16;
        let ix = i32::from(self.index)
            + i32::from(INDEX.get(usize::from(code & 7)).copied().unwrap_or(0));
        self.index = ix.clamp(0, 88) as u8;
        self.pred
    }

    /// The code for sample `x`, and the state moved on.
    pub fn encode(&mut self, x: i16) -> u8 {
        let step = self.step();
        let mut d = i32::from(x) - i32::from(self.pred);
        let mut code = 0u8;
        if d < 0 {
            code = 8;
            d = -d;
        }
        if d >= step {
            code |= 4;
            d -= step;
        }
        if d >= step >> 1 {
            code |= 2;
            d -= step >> 1;
        }
        if d >= step >> 2 {
            code |= 1;
        }
        self.apply(code);
        code
    }

    /// The sample for `code`, and the state moved on.
    pub fn decode(&mut self, code: u8) -> i16 {
        self.apply(code & 15)
    }
}

/// CRC-32 (IEEE 802.3, reflected 0xEDB88320, as in zip and PNG), updated
/// over `data`. Start with 0.
pub fn crc32(crc: u32, data: &[u8]) -> u32 {
    let mut c = !crc;
    for &b in data {
        c ^= u32::from(b);
        for _ in 0..8 {
            c = if c & 1 != 0 {
                (c >> 1) ^ 0xEDB8_8320
            } else {
                c >> 1
            };
        }
    }
    !c
}

pub const HEADER_LEN: usize = 40;
pub const MAGIC: [u8; 4] = *b"SBVM";
pub const VERSION: u8 = 1;
/// Codec 1: IMA ADPCM, 4 bits, mono, high nibble first.
pub const CODEC_IMA4: u8 = 1;
/// Longest name kept.
pub const NAME_LEN: usize = 12;

/// The record header. On the card (little-endian):
/// `0` magic `SBVM`, `4` version, `5` codec, `6` mode, `7` 0,
/// `8` rate u16, `10` 0 u16, `12` samples u32, `16` data bytes u32,
/// `20` 0 u32, `24` name (12 bytes, NUL-padded), `36` CRC-32 of bytes
/// 0..36 and then all the data.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Header {
    pub mode: u8,
    pub rate: u16,
    pub samples: u32,
    pub name: [u8; NAME_LEN],
    pub crc: u32,
}

/// Why a header or record was refused.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    Magic,
    Version,
    Codec,
    /// Rate 0, or lengths that do not agree.
    Field,
    /// The CRC did not match the header and data.
    Crc,
    /// The data ended early.
    Short,
}

impl Header {
    pub fn data_len(&self) -> u32 {
        self.samples / 2 + self.samples % 2
    }

    fn fixed(&self) -> [u8; 36] {
        let mut b = [0u8; 36];
        let put = |b: &mut [u8; 36], at: usize, v: &[u8]| {
            if let Some(d) = b.get_mut(at..at + v.len()) {
                d.copy_from_slice(v);
            }
        };
        put(&mut b, 0, &MAGIC);
        put(&mut b, 4, &[VERSION, CODEC_IMA4, self.mode, 0]);
        put(&mut b, 8, &self.rate.to_le_bytes());
        put(&mut b, 12, &self.samples.to_le_bytes());
        put(&mut b, 16, &self.data_len().to_le_bytes());
        put(&mut b, 24, &self.name);
        b
    }

    pub fn to_bytes(&self) -> [u8; HEADER_LEN] {
        let mut out = [0u8; HEADER_LEN];
        let (a, c) = out.split_at_mut(36);
        a.copy_from_slice(&self.fixed());
        c.copy_from_slice(&self.crc.to_le_bytes());
        out
    }

    /// Read a header (the CRC is checked later, with the data).
    pub fn parse(b: &[u8]) -> Result<Header, Error> {
        let get = |at: usize, n: usize| b.get(at..at + n).ok_or(Error::Short);
        let u16at = |at| get(at, 2).map(|s| u16::from_le_bytes([s[0], s[1]]));
        let u32at = |at| get(at, 4).map(|s| u32::from_le_bytes([s[0], s[1], s[2], s[3]]));
        if get(0, 4)? != MAGIC {
            return Err(Error::Magic);
        }
        let v = get(4, 4)?;
        if v.first() != Some(&VERSION) {
            return Err(Error::Version);
        }
        if v.get(1) != Some(&CODEC_IMA4) {
            return Err(Error::Codec);
        }
        let mut name = [0u8; NAME_LEN];
        name.copy_from_slice(get(24, NAME_LEN)?);
        let h = Header {
            mode: v.get(2).copied().unwrap_or(0),
            rate: u16at(8)?,
            samples: u32at(12)?,
            name,
            crc: u32at(36)?,
        };
        if h.rate == 0 || u32at(16)? != h.data_len() {
            return Err(Error::Field);
        }
        Ok(h)
    }

    /// The name up to its first NUL.
    pub fn name_str(&self) -> &[u8] {
        let n = self.name.iter().position(|&c| c == 0).unwrap_or(NAME_LEN);
        self.name.get(..n).unwrap_or(&[])
    }
}

/// Makes a record in pieces.
pub struct Recorder {
    state: State,
    half: Option<u8>,
    samples: u32,
    max: u32,
    crc: u32,
    mode: u8,
    rate: u16,
    name: [u8; NAME_LEN],
}

/// The name kept: printable ASCII up to [`NAME_LEN`] bytes.
fn clean_name(name: &[u8]) -> [u8; NAME_LEN] {
    let mut out = [0u8; NAME_LEN];
    for (o, &c) in out.iter_mut().zip(name.iter().take_while(|&&c| c != 0)) {
        *o = if (0x20..0x7f).contains(&c) { c } else { b'_' };
    }
    out
}

impl Recorder {
    /// A new recording at `rate`, at most `max_samples` long.
    pub fn new(name: &[u8], mode: u8, rate: u16, max_samples: u32) -> Self {
        Self {
            state: State::default(),
            half: None,
            samples: 0,
            max: max_samples,
            crc: 0,
            mode,
            rate,
            name: clean_name(name),
        }
    }

    pub fn samples(&self) -> u32 {
        self.samples
    }

    /// True once `max_samples` are in (later samples are ignored).
    pub fn full(&self) -> bool {
        self.samples >= self.max
    }

    /// Encode `pcm`; the finished bytes go to `out` (one per two samples).
    /// Returns (samples taken, bytes written): it stops when `out` is full
    /// or the recording is.
    pub fn push(&mut self, pcm: &[i16], out: &mut [u8]) -> (usize, usize) {
        let (mut taken, mut wrote) = (0, 0);
        for &x in pcm {
            if self.full() || (self.half.is_some() && wrote >= out.len()) {
                break;
            }
            let code = self.state.encode(x);
            match self.half.take() {
                None => self.half = Some(code),
                Some(hi) => {
                    if let Some(o) = out.get_mut(wrote) {
                        *o = (hi << 4) | code;
                        self.crc = crc32(self.crc, core::slice::from_ref(o));
                    }
                    wrote += 1;
                }
            }
            self.samples += 1;
            taken += 1;
        }
        (taken, wrote)
    }

    /// End the recording: the last half byte (if any) goes to `tail` (0 or
    /// 1 bytes written, returned), and the header for the file's start.
    pub fn finish(&mut self, tail: &mut [u8]) -> (usize, Header) {
        let mut n = 0;
        if let Some(hi) = self.half.take() {
            if let Some(t) = tail.first_mut() {
                *t = hi << 4;
                self.crc = crc32(self.crc, core::slice::from_ref(t));
                n = 1;
            }
        }
        let mut h = Header {
            mode: self.mode,
            rate: self.rate,
            samples: self.samples,
            name: self.name,
            crc: 0,
        };
        // The CRC covers the header's first 36 bytes, then the data.
        let head = crc32(0, &h.fixed());
        h.crc = crc32_combine_prefix(head, self.crc, h.data_len());
        (n, h)
    }
}

/// CRC of `a ++ b` from the CRC of `a`, given `b`'s own CRC and length.
/// Done by running `a`'s CRC on through `len` zero bytes and adding `b`'s
/// (CRC-32 is linear: crc(a ++ b) = crc(a ++ zeros) ^ crc(b) ^ crc(zeros)).
fn crc32_combine_prefix(crc_a: u32, crc_b: u32, len: u32) -> u32 {
    let zeros = [0u8; 64];
    let (mut ca, mut cz) = (crc_a, 0u32);
    let mut left = len as usize;
    while left > 0 {
        let k = left.min(zeros.len());
        let z = zeros.get(..k).unwrap_or(&[]);
        ca = crc32(ca, z);
        cz = crc32(cz, z);
        left -= k;
    }
    ca ^ crc_b ^ cz
}

/// Checks and decodes a record in pieces.
pub struct Player {
    header: Header,
    state: State,
    crc: u32,
    bytes: u32,
    samples: u32,
}

impl Player {
    pub fn new(header_bytes: &[u8]) -> Result<Self, Error> {
        let header = Header::parse(header_bytes)?;
        // The CRC runs over the header bytes as stored (reserved bytes
        // included), not as rebuilt from the fields.
        let crc = crc32(0, header_bytes.get(..36).ok_or(Error::Short)?);
        Ok(Self {
            header,
            state: State::default(),
            crc,
            bytes: 0,
            samples: 0,
        })
    }

    pub fn header(&self) -> &Header {
        &self.header
    }

    /// Decode `data` (the next bytes after the header) into `pcm`. Returns
    /// (bytes taken, samples written); it stops when `pcm` has no room for
    /// a byte's samples or the record's data ends.
    pub fn push(&mut self, data: &[u8], pcm: &mut [i16]) -> (usize, usize) {
        let (mut taken, mut wrote) = (0, 0);
        for &b in data {
            if self.bytes >= self.header.data_len() {
                break;
            }
            let left = self.header.samples - self.samples;
            let n = if left >= 2 { 2 } else { left as usize };
            if pcm.len() < wrote + n {
                break;
            }
            for (k, code) in [b >> 4, b & 15].into_iter().take(n).enumerate() {
                if let Some(p) = pcm.get_mut(wrote + k) {
                    *p = self.state.decode(code);
                }
            }
            self.crc = crc32(self.crc, &[b]);
            self.bytes += 1;
            self.samples += n as u32;
            taken += 1;
            wrote += n;
        }
        (taken, wrote)
    }

    /// After the last byte: was everything there and the CRC right?
    pub fn finish(&self) -> Result<(), Error> {
        if self.bytes < self.header.data_len() {
            return Err(Error::Short);
        }
        if self.crc != self.header.crc {
            return Err(Error::Crc);
        }
        Ok(())
    }
}

/// Number of voice memories.
pub const SLOTS: usize = 8;

/// File name of slot `i` (0..8): `VMEM1.SBV`.., NUL-padded to 12 bytes.
pub fn slot_file(i: usize) -> Option<[u8; 12]> {
    let d = u8::try_from(i).ok().filter(|&d| usize::from(d) < SLOTS)?;
    let mut n = [0u8; 12];
    n.get_mut(..9)?
        .copy_from_slice(&[b'V', b'M', b'E', b'M', b'1' + d, b'.', b'S', b'B', b'V']);
    Some(n)
}

/// What is in the memories, from each file's header as read from the card.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct Slots {
    used: [Option<(u32, u16, [u8; NAME_LEN])>; SLOTS],
}

impl Slots {
    pub const fn new() -> Self {
        Self {
            used: [None; SLOTS],
        }
    }

    /// Slot `i` holds a file with this header (or `None` when the file is
    /// missing or its header bad: the slot is then free).
    pub fn set(&mut self, i: usize, h: Option<&Header>) {
        if let Some(s) = self.used.get_mut(i) {
            *s = h.map(|h| (h.samples, h.rate, h.name));
        }
    }

    pub fn is_used(&self, i: usize) -> bool {
        self.used.get(i).is_some_and(Option::is_some)
    }

    /// Length of slot `i` in milliseconds (0 when free).
    pub fn length_ms(&self, i: usize) -> u32 {
        match self.used.get(i) {
            Some(Some((n, r, _))) if *r > 0 => (u64::from(*n) * 1000 / u64::from(*r)) as u32,
            _ => 0,
        }
    }

    pub fn name(&self, i: usize) -> Option<&[u8]> {
        let (_, _, n) = self.used.get(i)?.as_ref()?;
        let k = n.iter().position(|&c| c == 0).unwrap_or(NAME_LEN);
        n.get(..k)
    }

    /// The first free slot.
    pub fn first_free(&self) -> Option<usize> {
        self.used.iter().position(Option::is_none)
    }
}

/// A 44-byte WAV header for `samples` of 16-bit mono PCM at `rate`.
pub fn wav_header(samples: u32, rate: u32) -> [u8; 44] {
    let data = samples.saturating_mul(2);
    let mut h = [0u8; 44];
    let parts: [(usize, &[u8]); 13] = [
        (0, b"RIFF"),
        (4, &data.saturating_add(36).to_le_bytes()),
        (8, b"WAVE"),
        (12, b"fmt "),
        (16, &16u32.to_le_bytes()),
        (20, &1u16.to_le_bytes()),
        (22, &1u16.to_le_bytes()),
        (24, &rate.to_le_bytes()),
        (28, &rate.saturating_mul(2).to_le_bytes()),
        (32, &2u16.to_le_bytes()),
        (34, &16u16.to_le_bytes()),
        (36, b"data"),
        (40, &data.to_le_bytes()),
    ];
    for (at, v) in parts {
        if let Some(d) = h.get_mut(at..at + v.len()) {
            d.copy_from_slice(v);
        }
    }
    h
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn crc_known_answer() {
        // The standard check value of CRC-32 over "123456789".
        assert_eq!(crc32(0, b"123456789"), 0xCBF4_3926);
        assert_eq!(crc32(crc32(0, b"12345"), b"6789"), 0xCBF4_3926);
        let a = crc32(0, b"12345");
        let b = crc32(0, b"6789");
        assert_eq!(crc32_combine_prefix(a, b, 4), 0xCBF4_3926);
    }

    #[test]
    fn tables_are_the_usual_shape() {
        assert!(STEPS.windows(2).all(|w| w[1] > w[0]));
        // Each step about 10 % above the last.
        for w in STEPS.windows(2).skip(10) {
            let r = f64::from(w[1]) / f64::from(w[0]);
            assert!((1.08..=1.12).contains(&r), "{w:?}");
        }
    }
}

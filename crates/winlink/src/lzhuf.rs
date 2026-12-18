//! LZHUF compression as B2F uses it (FBB "B1/B2" format): a 2-byte CRC
//! (little-endian, [`crate::crc`]) of everything after it, the
//! uncompressed length as 4 bytes little-endian, then LZSS with a
//! 2048-byte window and 60-byte look-ahead whose literals, lengths and
//! position high bits are coded with an adaptive Huffman tree.
//!
//! The algorithm is Okumura and Yoshizaki's LZHUF (1988, "use, distribute
//! and modify freely"); the B2F settings (2048-byte window, space-filled
//! start, CRC and length header) follow wl2k-go's MIT Go port
//! (docs/PROVENANCE.md). Written again here for `no_std`: the work area is
//! a caller-owned [`Lzhuf`] (about 22 KB) so nothing is allocated, and the
//! position code tables are built from their code lengths instead of being
//! typed in.
//!
//! One change from the original encoder: Huffman codes longer than 16
//! bits are written whole (the original kept only 16 bits of the code in a
//! 16-bit word, which would corrupt the stream in the rare case the
//! adaptive tree grows that deep). Decoders read codes bit by bit through
//! the tree, so this changes nothing they can see except correctness.

/// Window.
pub const N: usize = 2048;
/// Look-ahead (longest match).
pub const F: usize = 60;
const THRESHOLD: usize = 2;
const N_CHAR: usize = 256 - THRESHOLD + F;
const T: usize = N_CHAR * 2 - 1;
const R: usize = T - 1;
const MAX_FREQ: u32 = 0x8000;
const NIL: u16 = N as u16;

/// CRC and length in front of the data.
pub const HEADER: usize = 6;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Error {
    /// The output buffer is too small.
    OutputFull,
    /// The input ends before the stated length was decoded.
    Truncated,
    /// The CRC does not match.
    BadCrc,
    /// The data decodes past its stated length.
    Corrupt,
    /// Input longer than the format's 31-bit length.
    TooBig,
}

/// Position high-bit code lengths: how many of the 64 values get each
/// length (3 bits: 1 value, 4: 3, 5: 8, 6: 12, 7: 24, 8: 16). The codes
/// are canonical: each value's code follows the previous one.
const P_COUNTS: [(u8, usize); 6] = [(3, 1), (4, 3), (5, 8), (6, 12), (7, 24), (8, 16)];

const fn p_tables() -> ([u8; 64], [u8; 64]) {
    let mut code = [0u8; 64];
    let mut len = [0u8; 64];
    let mut next: u32 = 0;
    let mut i = 0;
    let mut g = 0;
    while g < P_COUNTS.len() {
        let (l, n) = P_COUNTS[g];
        let mut k = 0;
        while k < n {
            code[i] = next as u8;
            len[i] = l;
            next += 1 << (8 - l);
            i += 1;
            k += 1;
        }
        g += 1;
    }
    (code, len)
}

const P_TABLES: ([u8; 64], [u8; 64]) = p_tables();
const P_CODE: [u8; 64] = P_TABLES.0;
const P_LEN: [u8; 64] = P_TABLES.1;

/// For decoding: the value (upper six bits of the position) and code length
/// of each possible first byte.
const fn d_tables() -> ([u8; 256], [u8; 256]) {
    let mut code = [0u8; 256];
    let mut len = [0u8; 256];
    let mut i = 0;
    while i < 64 {
        let l = P_LEN[i];
        let span = 1usize << (8 - l);
        let start = P_CODE[i] as usize;
        let mut b = start;
        while b < start + span {
            code[b] = i as u8;
            len[b] = l;
            b += 1;
        }
        i += 1;
    }
    (code, len)
}

const D_TABLES: ([u8; 256], [u8; 256]) = d_tables();
const D_CODE: [u8; 256] = D_TABLES.0;
const D_LEN: [u8; 256] = D_TABLES.1;

/// Work area for one compression or decompression at a time.
pub struct Lzhuf {
    freq: [u32; T + 1],
    prnt: [u16; T + N_CHAR],
    son: [u16; T],
    dad: [u16; N + 1],
    lson: [u16; N + 1],
    rson: [u16; N + 257],
    text: [u8; N + F - 1],
    match_len: usize,
    match_pos: usize,
}

impl Default for Lzhuf {
    fn default() -> Self {
        Lzhuf::new()
    }
}

impl Lzhuf {
    /// All zero: fit for a `static` in `.bss`.
    pub const fn new() -> Lzhuf {
        Lzhuf {
            freq: [0; T + 1],
            prnt: [0; T + N_CHAR],
            son: [0; T],
            dad: [0; N + 1],
            lson: [0; N + 1],
            rson: [0; N + 257],
            text: [0; N + F - 1],
            match_len: 0,
            match_pos: 0,
        }
    }

    fn start_huff(&mut self) {
        for i in 0..N_CHAR {
            self.freq[i] = 1;
            self.son[i] = (i + T) as u16;
            self.prnt[i + T] = i as u16;
        }
        let mut i = 0;
        let mut j = N_CHAR;
        while j <= R {
            self.freq[j] = self.freq[i] + self.freq[i + 1];
            self.son[j] = i as u16;
            self.prnt[i] = j as u16;
            self.prnt[i + 1] = j as u16;
            i += 2;
            j += 1;
        }
        self.freq[T] = 0xffff;
        self.prnt[R] = 0;
    }

    /// Halve the counts and rebuild the tree (when the root reaches MAX_FREQ).
    fn reconst(&mut self) {
        let mut j = 0;
        for i in 0..T {
            if self.son[i] as usize >= T {
                self.freq[j] = self.freq[i].div_ceil(2);
                self.son[j] = self.son[i];
                j += 1;
            }
        }
        let mut i = 0;
        let mut j = N_CHAR;
        while j < T {
            let f = self.freq[i] + self.freq[i + 1];
            let mut k = j;
            while f < self.freq[k - 1] {
                k -= 1;
            }
            self.freq.copy_within(k..j, k + 1);
            self.freq[k] = f;
            self.son.copy_within(k..j, k + 1);
            self.son[k] = i as u16;
            i += 2;
            j += 1;
        }
        for i in 0..T {
            let k = self.son[i] as usize;
            if k >= T {
                self.prnt[k] = i as u16;
            } else {
                self.prnt[k] = i as u16;
                self.prnt[k + 1] = i as u16;
            }
        }
    }

    /// Count symbol `c` and keep the tree ordered by frequency.
    fn update(&mut self, c: usize) {
        if self.freq[R] == MAX_FREQ {
            self.reconst();
        }
        let mut c = self.prnt[c + T] as usize;
        loop {
            self.freq[c] += 1;
            let k = self.freq[c];
            if k > self.freq[c + 1] {
                let mut l = c + 1;
                while k > self.freq[l + 1] {
                    l += 1;
                }
                self.freq[c] = self.freq[l];
                self.freq[l] = k;

                let i = self.son[c] as usize;
                self.prnt[i] = l as u16;
                if i < T {
                    self.prnt[i + 1] = l as u16;
                }
                let j = self.son[l] as usize;
                self.son[l] = i as u16;
                self.prnt[j] = c as u16;
                if j < T {
                    self.prnt[j + 1] = c as u16;
                }
                self.son[c] = j as u16;
                c = l;
            }
            c = self.prnt[c] as usize;
            if c == 0 {
                break;
            }
        }
    }

    fn init_tree(&mut self) {
        for i in N + 1..=N + 256 {
            self.rson[i] = NIL;
        }
        for i in 0..N {
            self.dad[i] = NIL;
        }
    }

    fn insert_node(&mut self, r: usize) {
        let mut cmp: i32 = 1;
        let mut p = N + 1 + self.text[r] as usize;
        self.rson[r] = NIL;
        self.lson[r] = NIL;
        self.match_len = 0;
        loop {
            if cmp >= 0 {
                if self.rson[p] != NIL {
                    p = self.rson[p] as usize;
                } else {
                    self.rson[p] = r as u16;
                    self.dad[r] = p as u16;
                    return;
                }
            } else if self.lson[p] != NIL {
                p = self.lson[p] as usize;
            } else {
                self.lson[p] = r as u16;
                self.dad[r] = p as u16;
                return;
            }
            let mut i = 1;
            while i < F {
                cmp = self.text[r + i] as i32 - self.text[p + i] as i32;
                if cmp != 0 {
                    break;
                }
                i += 1;
            }
            if i > THRESHOLD {
                let pos = (r.wrapping_sub(p) & (N - 1)) - 1;
                if i > self.match_len {
                    self.match_pos = pos;
                    self.match_len = i;
                    if i >= F {
                        break;
                    }
                }
                if i == self.match_len && pos < self.match_pos {
                    self.match_pos = pos;
                }
            }
        }
        // r replaces p in the tree
        self.dad[r] = self.dad[p];
        self.lson[r] = self.lson[p];
        self.rson[r] = self.rson[p];
        let (l, rr) = (self.lson[p] as usize, self.rson[p] as usize);
        self.dad[l] = r as u16;
        self.dad[rr] = r as u16;
        let d = self.dad[p] as usize;
        if self.rson[d] as usize == p {
            self.rson[d] = r as u16;
        } else {
            self.lson[d] = r as u16;
        }
        self.dad[p] = NIL;
    }

    fn delete_node(&mut self, p: usize) {
        if self.dad[p] == NIL {
            return;
        }
        let q;
        if self.rson[p] == NIL {
            q = self.lson[p] as usize;
        } else if self.lson[p] == NIL {
            q = self.rson[p] as usize;
        } else {
            let mut qq = self.lson[p] as usize;
            if self.rson[qq] != NIL {
                while self.rson[qq] != NIL {
                    qq = self.rson[qq] as usize;
                }
                let dq = self.dad[qq] as usize;
                self.rson[dq] = self.lson[qq];
                let lq = self.lson[qq] as usize;
                self.dad[lq] = dq as u16;
                self.lson[qq] = self.lson[p];
                let lp = self.lson[p] as usize;
                self.dad[lp] = qq as u16;
            }
            self.rson[qq] = self.rson[p];
            let rp = self.rson[p] as usize;
            self.dad[rp] = qq as u16;
            q = qq;
        }
        self.dad[q] = self.dad[p];
        let d = self.dad[p] as usize;
        if self.rson[d] as usize == p {
            self.rson[d] = q as u16;
        } else {
            self.lson[d] = q as u16;
        }
        self.dad[p] = NIL;
    }
}

struct BitWriter<'a> {
    out: &'a mut [u8],
    pos: usize,
    acc: u8,
    n: u8,
    full: bool,
}

impl BitWriter<'_> {
    fn bit(&mut self, b: bool) {
        self.acc = (self.acc << 1) | b as u8;
        self.n += 1;
        if self.n == 8 {
            self.byte();
        }
    }

    fn byte(&mut self) {
        match self.out.get_mut(self.pos) {
            Some(o) => *o = self.acc,
            None => self.full = true,
        }
        self.pos += 1;
        self.acc = 0;
        self.n = 0;
    }

    /// The top `len` bits of the 8-bit `code`.
    fn bits8(&mut self, len: u8, code: u8) {
        for k in 0..len {
            self.bit(code & (0x80 >> k) != 0);
        }
    }

    fn finish(&mut self) {
        if self.n > 0 {
            self.acc <<= 8 - self.n;
            self.byte();
        }
    }
}

fn encode_char(z: &mut Lzhuf, w: &mut BitWriter, c: usize) {
    // Walk leaf to root, then send the bits root first. At most T levels.
    let mut path = [0u64; T.div_ceil(64)];
    let mut depth = 0;
    let mut k = z.prnt[c + T] as usize;
    loop {
        if k & 1 != 0 {
            if let Some(word) = path.get_mut(depth / 64) {
                *word |= 1 << (depth % 64);
            }
        }
        depth += 1;
        k = z.prnt[k] as usize;
        if k == R || depth >= T {
            break;
        }
    }
    for d in (0..depth).rev() {
        let b = path
            .get(d / 64)
            .map(|word| word >> (d % 64) & 1 != 0)
            .unwrap_or(false);
        w.bit(b);
    }
    z.update(c);
}

fn encode_position(w: &mut BitWriter, c: usize) {
    let i = (c >> 6) & 63;
    w.bits8(P_LEN[i], P_CODE[i]);
    w.bits8(6, ((c & 0x3f) << 2) as u8);
}

/// Compress `input` into `out` in B2 format; returns the bytes written.
pub fn compress(z: &mut Lzhuf, input: &[u8], out: &mut [u8]) -> Result<usize, Error> {
    if input.len() > i32::MAX as usize {
        return Err(Error::TooBig);
    }
    if out.len() < HEADER {
        return Err(Error::OutputFull);
    }
    let (head, body) = out.split_at_mut(HEADER);
    let mut w = BitWriter {
        out: body,
        pos: 0,
        acc: 0,
        n: 0,
        full: false,
    };
    if !input.is_empty() {
        z.start_huff();
        z.init_tree();
        let mut s = 0usize;
        let mut r = N - F;
        z.text[..r].fill(b' ');
        let mut src = input.iter();
        let mut len = 0;
        while len < F {
            match src.next() {
                Some(&c) => z.text[r + len] = c,
                None => break,
            }
            len += 1;
        }
        for i in 1..=F {
            z.insert_node(r - i);
        }
        z.insert_node(r);
        loop {
            if z.match_len > len {
                z.match_len = len;
            }
            if z.match_len <= THRESHOLD {
                z.match_len = 1;
                let c = z.text[r] as usize;
                encode_char(z, &mut w, c);
            } else {
                encode_char(z, &mut w, 255 - THRESHOLD + z.match_len);
                encode_position(&mut w, z.match_pos);
            }
            let last = z.match_len;
            let mut i = 0;
            while i < last {
                let Some(&c) = src.next() else { break };
                z.delete_node(s);
                z.text[s] = c;
                if s < F - 1 {
                    z.text[s + N] = c;
                }
                s = (s + 1) & (N - 1);
                r = (r + 1) & (N - 1);
                z.insert_node(r);
                i += 1;
            }
            while i < last {
                i += 1;
                z.delete_node(s);
                s = (s + 1) & (N - 1);
                r = (r + 1) & (N - 1);
                len -= 1;
                if len > 0 {
                    z.insert_node(r);
                }
            }
            if len == 0 {
                break;
            }
            if w.full {
                return Err(Error::OutputFull);
            }
        }
        w.finish();
    }
    if w.full {
        return Err(Error::OutputFull);
    }
    let n = w.pos;
    let size = (input.len() as u32).to_le_bytes();
    let mut crc = crate::crc::Crc16::new();
    crc.update(&size);
    crc.update(body.get(..n).unwrap_or(&[]));
    head[..2].copy_from_slice(&crc.value().to_le_bytes());
    head[2..].copy_from_slice(&size);
    Ok(HEADER + n)
}

/// The CRC and uncompressed length in front of B2 compressed data.
pub fn header(input: &[u8]) -> Option<(u16, u32)> {
    let h = input.get(..HEADER)?;
    Some((
        u16::from_le_bytes([h[0], h[1]]),
        u32::from_le_bytes([h[2], h[3], h[4], h[5]]),
    ))
}

/// Check the CRC of B2 compressed data without decoding it.
pub fn check_crc(input: &[u8]) -> bool {
    match (header(input), input.get(2..)) {
        (Some((crc, _)), Some(rest)) => crate::crc::crc16(rest) == crc,
        _ => false,
    }
}

struct BitReader<'a> {
    data: &'a [u8],
    pos: usize,
    acc: u32,
    n: u32,
    short: bool,
}

impl BitReader<'_> {
    fn bits(&mut self, n: u32) -> u32 {
        while self.n < n {
            let b = match self.data.get(self.pos) {
                Some(&b) => b,
                None => {
                    self.short = true;
                    0
                }
            };
            self.pos += 1;
            self.acc = (self.acc << 8) | b as u32;
            self.n += 8;
        }
        self.n -= n;
        (self.acc >> self.n) & ((1 << n) - 1)
    }
}

/// Decompress B2 data into `out`; returns the length written (the length
/// in the header). The CRC and the length are both checked.
pub fn decompress(z: &mut Lzhuf, input: &[u8], out: &mut [u8]) -> Result<usize, Error> {
    let Some((_, size)) = header(input) else {
        return Err(Error::Truncated);
    };
    if !check_crc(input) {
        return Err(Error::BadCrc);
    }
    let size = size as usize;
    if size > i32::MAX as usize {
        return Err(Error::TooBig);
    }
    let Some(dst) = out.get_mut(..size) else {
        return Err(Error::OutputFull);
    };
    if size == 0 {
        return Ok(0);
    }
    let mut rd = BitReader {
        data: input.get(HEADER..).unwrap_or(&[]),
        pos: 0,
        acc: 0,
        n: 0,
        short: false,
    };
    z.start_huff();
    z.text[..N - F].fill(b' ');
    let mut r = N - F;
    let mut count = 0;
    while count < size {
        // character
        let mut c = z.son[R] as usize;
        while c < T {
            c += rd.bits(1) as usize;
            c = z.son[c] as usize;
        }
        c -= T;
        z.update(c);
        if rd.short {
            return Err(Error::Truncated);
        }
        if c < 256 {
            dst[count] = c as u8;
            count += 1;
            z.text[r] = c as u8;
            r = (r + 1) & (N - 1);
        } else {
            // position
            let mut i = rd.bits(8) as usize;
            let hi = (D_CODE[i] as usize) << 6;
            let mut j = D_LEN[i] as u32;
            j -= 2;
            while j > 0 {
                i = (i << 1) + rd.bits(1) as usize;
                j -= 1;
            }
            if rd.short {
                return Err(Error::Truncated);
            }
            let pos = hi | (i & 0x3f);
            let start = r.wrapping_sub(pos + 1) & (N - 1);
            let n = c + THRESHOLD - 255;
            for k in 0..n {
                if count >= size {
                    // a match running past the stated length
                    return Err(Error::Corrupt);
                }
                let b = z.text[(start + k) & (N - 1)];
                dst[count] = b;
                count += 1;
                z.text[r] = b;
                r = (r + 1) & (N - 1);
            }
        }
    }
    Ok(size)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn position_tables_are_a_prefix_code() {
        // Kraft sum exactly 1 over 8-bit codes: every first byte decodes.
        let total: usize = P_LEN.iter().map(|&l| 1usize << (8 - l)).sum();
        assert_eq!(total, 256);
        for i in 0..64 {
            let b = P_CODE[i] as usize;
            assert_eq!(D_CODE[b] as usize, i);
            assert_eq!(D_LEN[b], P_LEN[i]);
        }
        // a few entries of the classic table, for orientation
        assert_eq!(
            &P_CODE[..8],
            &[0x00, 0x20, 0x30, 0x40, 0x50, 0x58, 0x60, 0x68]
        );
        assert_eq!(P_CODE[63], 0xFF);
    }
}

//! Belief-propagation (sum-product) decoding of the FT8 (174,91) code.
//!
//! Soft values are log-likelihood ratios with a positive value meaning the
//! bit is probably 1. The decoder passes messages between the 174 bit nodes
//! and the 83 parity checks until every check is satisfied or it gives up.

use crate::tables::{MN, NM, NUM_ROWS};
use crate::{K, N};

const M: usize = 83;

/// Parity checks that fail for these hard bits.
pub fn failed_checks(bits: &[u8; N]) -> usize {
    let mut n = 0;
    for (row, &len) in NM.iter().zip(&NUM_ROWS) {
        let mut x = 0;
        for &i in &row[..len as usize] {
            x ^= bits[i as usize - 1];
        }
        n += x as usize;
    }
    n
}

/// Decode `llr` (174 values). Returns the 174 corrected bits if all 83
/// checks hold within `max_iters` rounds. The all-zeros word, which is a
/// codeword but not a message, is refused.
pub fn decode(llr: &[f32; N], max_iters: u32) -> Option<[u8; N]> {
    // Messages check -> bit, one per (bit, which of its three checks).
    let mut to_bit = [[0.0f32; 3]; N];
    // Messages bit -> check, one per (check, position in the check).
    let mut to_check = [[0.0f32; 7]; M];
    let mut bits = [0u8; N];

    for _ in 0..max_iters {
        // Hard decision from the channel value plus what the checks say.
        let mut ones = 0;
        for n in 0..N {
            let t = llr[n] + to_bit[n][0] + to_bit[n][1] + to_bit[n][2];
            bits[n] = (t > 0.0) as u8;
            ones += bits[n] as u32;
        }
        if ones == 0 {
            return None;
        }
        if failed_checks(&bits) == 0 {
            return Some(bits);
        }
        // Bit -> check: everything the bit knows except from that check.
        for m in 0..M {
            for idx in 0..NUM_ROWS[m] as usize {
                let n = NM[m][idx] as usize - 1;
                let mut t = llr[n];
                for k in 0..3 {
                    if MN[n][k] as usize - 1 != m {
                        t += to_bit[n][k];
                    }
                }
                to_check[m][idx] = libm::tanhf(-t / 2.0);
            }
        }
        // Check -> bit: the product of the other bits' tanh.
        for n in 0..N {
            for k in 0..3 {
                let m = MN[n][k] as usize - 1;
                let mut p = 1.0f32;
                for idx in 0..NUM_ROWS[m] as usize {
                    if NM[m][idx] as usize - 1 != n {
                        p *= to_check[m][idx];
                    }
                }
                to_bit[n][k] = -2.0 * libm::atanhf(p.clamp(-0.999_999, 0.999_999));
            }
        }
    }
    None
}

/// Normalised min-sum: the same schedule as [`decode`] without the
/// hyperbolic tangents, about ten times cheaper per iteration. The check
/// message is the product of the other bits' signs times the smallest
/// magnitude among them, scaled by `ALPHA`.
pub fn decode_min_sum(llr: &[f32; N], max_iters: u32) -> Option<[u8; N]> {
    const ALPHA: f32 = 0.8;
    let mut to_bit = [[0.0f32; 3]; N];
    // Messages bit -> check, one per (check, position in the check).
    let mut to_check = [[0.0f32; 7]; M];
    let mut bits = [0u8; N];
    for _ in 0..max_iters {
        let mut ones = 0;
        for n in 0..N {
            let t = llr[n] + to_bit[n][0] + to_bit[n][1] + to_bit[n][2];
            bits[n] = (t > 0.0) as u8;
            ones += bits[n] as u32;
        }
        if ones == 0 {
            return None;
        }
        if failed_checks(&bits) == 0 {
            return Some(bits);
        }
        for m in 0..M {
            for idx in 0..NUM_ROWS[m] as usize {
                let n = NM[m][idx] as usize - 1;
                let mut t = llr[n];
                for k in 0..3 {
                    if MN[n][k] as usize - 1 != m {
                        t += to_bit[n][k];
                    }
                }
                to_check[m][idx] = t;
            }
        }
        for n in 0..N {
            for k in 0..3 {
                let m = MN[n][k] as usize - 1;
                let mut neg = false;
                let mut min = f32::MAX;
                let mut others = 0;
                for idx in 0..NUM_ROWS[m] as usize {
                    if NM[m][idx] as usize - 1 != n {
                        let v = to_check[m][idx];
                        neg ^= v < 0.0;
                        min = min.min(v.abs());
                        others += 1;
                    }
                }
                // Same orientation as the sum-product update: bit = 1 when
                // positive, and the sign flips with an odd count of others.
                let sign = if neg ^ (others % 2 == 1) { -1.0 } else { 1.0 };
                to_bit[n][k] = -sign * ALPHA * min;
            }
        }
    }
    None
}

/// The 91 message-plus-CRC bits of a decoded word, packed into 12 bytes.
pub fn message_bits(bits: &[u8; N]) -> [u8; 12] {
    let mut a = [0u8; 12];
    for i in 0..K {
        a[i / 8] |= bits[i] << (7 - i % 8);
    }
    a
}

// MD5 (RFC 1321), written from the RFC for ShackBox's web installer. MIT.
// Used only for the IC-705 package's own checksums: Web Crypto has no MD5.
const K = new Int32Array(64);
for (let i = 0; i < 64; i++) K[i] = Math.floor(Math.abs(Math.sin(i + 1)) * 4294967296) | 0;
const R = [7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
  5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21];

/** MD5 of the bytes @data (a Uint8Array), as 16 bytes. */
export function md5(data) {
  let a0 = 0x67452301, b0 = 0xefcdab89 | 0, c0 = 0x98badcfe | 0, d0 = 0x10325476;
  const M = new Int32Array(16);
  function block(buf, off) {
    for (let j = 0; j < 16; j++) {
      const p = off + j * 4;
      M[j] = buf[p] | (buf[p + 1] << 8) | (buf[p + 2] << 16) | (buf[p + 3] << 24);
    }
    let A = a0, B = b0, C = c0, D = d0;
    for (let i = 0; i < 64; i++) {
      let F, g;
      if (i < 16) { F = (B & C) | (~B & D); g = i; }
      else if (i < 32) { F = (D & B) | (~D & C); g = (5 * i + 1) & 15; }
      else if (i < 48) { F = B ^ C ^ D; g = (3 * i + 5) & 15; }
      else { F = C ^ (B | ~D); g = (7 * i) & 15; }
      F = (F + A + K[i] + M[g]) | 0;
      A = D; D = C; C = B;
      B = (B + ((F << R[i]) | (F >>> (32 - R[i])))) | 0;
    }
    a0 = (a0 + A) | 0; b0 = (b0 + B) | 0; c0 = (c0 + C) | 0; d0 = (d0 + D) | 0;
  }
  const n = data.length, full = n - (n % 64);
  for (let off = 0; off < full; off += 64) block(data, off);
  const rem = n - full;
  const tail = new Uint8Array(rem < 56 ? 64 : 128);
  tail.set(data.subarray(full));
  tail[rem] = 0x80;
  const bits = n * 8, lo = bits % 4294967296, hi = Math.floor(bits / 4294967296);
  const L = tail.length;
  for (let i = 0; i < 4; i++) { tail[L - 8 + i] = (lo >>> (8 * i)) & 255; tail[L - 4 + i] = (hi >>> (8 * i)) & 255; }
  block(tail, 0);
  if (L === 128) block(tail, 64);
  const out = new Uint8Array(16);
  [a0, b0, c0, d0].forEach((v, k) => { for (let i = 0; i < 4; i++) out[k * 4 + i] = (v >>> (8 * i)) & 255; });
  return out;
}

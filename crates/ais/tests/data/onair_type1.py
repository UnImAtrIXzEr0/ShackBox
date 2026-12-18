#!/usr/bin/env python3
"""Derive the on-air bits of one AIS burst straight from ITU-R M.1371-6,
for crates/ais/tests/onair.rs. Independent of the crate and of
tests/common (no shared code): bit by bit, as the standard says.

Message: the payload of the published example sentence
  !AIVDM,1,1,,B,177KQJ5000G?tO`K>RA1wUbN0TKH,0*5C
(gpsd "AIVDM/AIVDO protocol decoding"; see docs/PROVENANCE.md).

Steps (M.1371-6 Annex 2):
 1. Six-bit armour undone: each character c -> v = c - 48, minus 8 more
    if over 40; six bits, most significant first. These are the message
    table bits, top to bottom, MSB first (A2-3.3.7).
 2. Grouped into bytes of 8 from the top of the table; each byte output
    least significant bit first (A2-3.3.7, Table 17 example).
 3. FCS: CRC-16 of ISO/IEC 13239 (generator x^16+x^12+x^5+1), register
    preset to ones, over the data bits in output order; the ones
    complement of the remainder is sent, highest-order term first
    (A2-3.2.2.6).
 4. Bit stuffing over data and FCS: a 0 after five 1s (A2-3.2.2.1).
 5. Training sequence 24 bits of alternating 0 and 1 starting with 0
    (A2-3.2.2.3), start flag 01111110, end flag (A2-3.2.2.4, .7).
 6. NRZI: a 0 changes the level, a 1 keeps it (A2-2.6).
Prints the level sequence as a hex string, 1 = high, packed MSB first.
"""
P = "177KQJ5000G?tO`K>RA1wUbN0TKH"

msg_bits = []
for ch in P:
    v = ord(ch) - 48
    if v > 40:
        v -= 8
    msg_bits += [(v >> k) & 1 for k in range(5, -1, -1)]
assert len(msg_bits) == 168

out = []
for i in range(0, 168, 8):
    out += list(reversed(msg_bits[i:i + 8]))  # LSB of each byte first

reg = 0xFFFF
for b in out:
    fb = ((reg >> 15) & 1) ^ b
    reg = (reg << 1) & 0xFFFF
    if fb:
        reg ^= 0x1021
fcs = reg ^ 0xFFFF
fcs_bits = [(fcs >> k) & 1 for k in range(15, -1, -1)]

# Self-check: data + FCS through the same register leaves the
# ISO/IEC 13239 good remainder 0x1D0F.
reg = 0xFFFF
for b in out + fcs_bits:
    fb = ((reg >> 15) & 1) ^ b
    reg = (reg << 1) & 0xFFFF
    if fb:
        reg ^= 0x1021
assert reg == 0x1D0F, hex(reg)

stuffed, ones = [], 0
for b in out + fcs_bits:
    stuffed.append(b)
    ones = ones + 1 if b else 0
    if ones == 5:
        stuffed.append(0)
        ones = 0

flag = [0, 1, 1, 1, 1, 1, 1, 0]
air = [k % 2 for k in range(24)] + flag + stuffed + flag

level, levels = 1, []
for b in air:
    if b == 0:
        level ^= 1
    levels.append(level)
while len(levels) % 8:
    levels.append(level)  # held: no further changes
hexs = bytes(int("".join(map(str, levels[i:i + 8])), 2) for i in range(0, len(levels), 8)).hex()
print("air bits", len(air), "stuffed zeros", len(stuffed) - 184, "fcs", hex(fcs))
print("first data bits on air", "".join(map(str, out[:16])))
print(hexs)

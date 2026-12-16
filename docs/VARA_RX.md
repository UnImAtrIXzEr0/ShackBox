# VARA HF monitor (receive only)

`crates/vara` listens to VARA HF and decodes the frames it can, from the
radio's 12 kHz receive audio. It never transmits, connects or answers. The
C side is `include/shackbox_vara_rx.h` (`crates/shackbox-ffi/src/vara_rx_if.rs`).

## Where it comes from

It is a Rust port of the approach of **vara-by-ear**
(github.com/whatthebaud/vara-by-ear, commit `39a44cf6`, `vara_turbo_decode.py`).
Its `LICENSE` was read before anything else: MIT, "Copyright (c) 2026
whatthebaud". vara-by-ear works out VARA's two generator seeds from the
received audio instead of building them in. Its code was checked for that:
it has no seeds, codewords or phrase lists in it.

What vara-by-ear does build in, and what this crate takes from it, is the
procedure: the generator's arithmetic, the frame layout of each level, the
code and the checksum. All of it is in `crates/vara/src/format.rs` and
nothing else in the crate holds a format fact.

Not used: XARA's code or tables, the themodernham write-up, and anything
taken from VARA's program by disassembly or memory dumps. No GPL code was
read.

**One flag on provenance.** vara-by-ear's level table (`ROWS`, the symbols,
tone bins, rates and so on of the 17 rows of each bandwidth) carries the
comment "(section 7)" and names no source. It may come from a written
description of VARA, possibly one this project is not to use. vara-by-ear
presents the table as format, not as something learned, and its licence is
MIT, so it was ported; but where the table first came from is not known.
Only 500 Hz rows 1, 2, 3 and 15 are used to decode. Rows 4 to 14 are used
only to step the generator past their draws (their sizes decide how many
draws there are), which they must, because VARA draws every row's tables in
order.

## What it decodes

| | |
|---|---|
| 500 Hz tone shift, levels 1, 2 and 3 | Decoded: CQ and beacons, the first frames of a connection, unconnected traffic at those levels. |
| The callsign frame after a CQ (500 Hz row 15) | Decoded: the caller's callsign and bandwidth. |
| Payload | Raw bytes, plain text where it is text, the connection header's callsign. |
| Not done | PSK and OFDM levels (most of a connection's data), 2300 and 2750 Hz tone shift, control frames, Morse ID, compressed text, unpacking beacons. |

Compressed text needs a phrase list. vara-by-ear learns it from OFDM
lessons (`lessons.flac`, `learn_phrases.py`), and OFDM is not ported, so the
phrase list is not learned here. Beacon frames (as in `sample.flac`) are
packed with vara-by-ear's built-in word lists; those are not ported either,
so a beacon's payload is shown as bytes, not as its callsign and grid.

## The pipeline

1. **Front end** (`dsp.rs`). 12 kHz real audio to complex baseband at
   750 Hz with 1500 Hz at 0 Hz: one complex-tapped 481-tap FIR that both
   mixes and filters (flat to about +-300 Hz), keeping every 16th output.
   The last 8.2 s are kept in a ring.
2. **Detector** (`rx.rs`). Every quarter of a level-1 symbol, a 128-point
   FFT of the last symbol: is one tone clearly above the band (6.5 times
   its median), and above what is always in its bin (a slow average per
   bin, so a steady carrier is not a hopping signal)? Ten such rows in
   sixteen start a burst; four or fewer end it. A burst is reported at
   once with its length, tuning offset and tone count: that is the
   detect-only output. Its length gives a guess at the frame (level 1 about
   5.3 s, levels 2 and 3 about 4.85 s, the callsign frame 3.9 s, a control
   frame about 1.3 s).
3. **Keeping audio**. 0.9 s after a burst ends (a frame's last symbols are
   often below the noise), the 7 s up to that point are copied into one of
   four slots, if the detector found the stretch busy with a tone holding
   for at least two rows in six or more bins. A data frame that follows a
   control frame in one burst is at the end, so the end is what is kept. A
   burst that goes on past a slot (a busy band) is kept a slot at a time.
   Bursts' edges are not trusted any further: every frame start in a slot
   is searched, as vara-by-ear searches the whole recording.
4. **Finding a frame** (`fsk.rs`). With a level's tables, every start (an
   eighth of a symbol apart) and tuning (+-60 Hz in quarter bins) is
   scored by how many of the 24 pilots have their expected tone as the
   strongest of the tones they could be; 14 of 24 or more is a candidate.
5. **Reading it**. Each symbol's tone powers (median-normalised square
   roots) become soft bits through the Gray map, are put back in coded
   order with the channel interleaver, and go to the turbo decoder
   (`turbo.rs`: two 8-state recursive codes, max-log BCJR, 8 iterations).
   The decoded bits, with the whitening removed, must pass the CRC-16.
   The callsign frame is accepted also if it re-encodes to exactly what was
   heard (as vara-by-ear does).
6. **What the frame says** (`frame.rs`): control byte, payload, the next
   level offered, the connection header's callsign, the callsign frame.

## Learning the seeds

VARA draws every table (interleavers, hop patterns, pilots, whitening) from
a 24-bit generator after seeding it. Seeding can only reach 65,536 states
(the generator's low byte is never changed), and there are two seeds: one
for the tables, one for the whitening. Until both are known, kept slots go
to the search (`seeds.rs`) instead of the decoder:

1. **Table seed.** For each frame start in the kept slots (two or more
   slots, up to 1,024 starts), the strongest clear tone at each pilot's
   place is noted (vara-by-ear's `strongest_tone`). Then for each of the
   65,536 seedable states the level's hops and pilots are drawn and
   compared: the score is the most pilots that land within 3 quarter bins
   at any start. The best must reach 18 of 24, and no more than 64 states
   may tie for it. Levels 1, 2 and 3 are tried in turn.
2. **Whitening seed.** The frames are found with the tied tables, decoded
   with each tied state in both bit orders, and every whitening state is
   tried. The checksum is linear, so each try is one 16-bit compare against
   a sorted list (vara-by-ear runs the CRC; the answer is the same).
3. **Choosing.** A state that passes the checksum of two or more frames and
   leaves their padding empty; if several table states give identical
   frames, the one with the smallest seeding number (vara-by-ear's rule).

The search is incremental: `work(budget)` does at most `budget` units (one
table state, 256 whitening states, or one decode) and returns. The seeds
found are reported (`Event::Seeds`), and should be saved and loaded on the
next start (`store.rs`, `sbx_vara_rx_seeds_save` / `_load`), so the search
runs once per VARA version, not per power-on.

### Saved seeds

18 bytes in a caller's buffer (the SD card): `VSD1`, the format generation
(`format::FORMAT_GENERATION`, little-endian u16), two zero bytes, the table
and whitening states (little-endian u32), and a CRC-16 of the first 16
bytes, big-endian. Loading refuses short or damaged bytes, another format
generation, and states that no seeding gives.

## Learned from the signal, and assumed

| Learned from the audio | Assumed (in `format.rs`, from vara-by-ear) |
|---|---|
| The table seed (hop patterns, pilots, interleavers) | The generator: 24-bit LCG `x*0xFD43FD + 0xC39EC3`, reset 0x395886, low byte kept by seeding |
| The whitening seed | How seeding maps a number to a state; the float rounding of each draw |
| Each frame's start and tuning | The order in which tables are drawn, row by row; how permutations are drawn (rejection) |
| Which level a frame is | The level table (rows, symbols, tone bins, rates); 24 pilots and their places |
| | The turbo code (constituent codes, puncturing, tail), the CRC-16 (GENIBUS), the control byte, the 0x14 end mark, callsign packing |

The tests check the assumed parts against vara-by-ear's own code: the
tables drawn for two states at levels 1, 2, 3 and 15 hash the same as
vara-by-ear's `build_levels` gives, and the encoder's on-air bits hash the
same as its `turbo_encode` (`tables.rs`, `fsk.rs` tests).

## What was tried

**Synthetic** (`crates/vara/tests/rx.rs`; frames made by a test synthesiser
from the same assumptions, so these show the receiver is consistent with
them, not that they are right):

- levels 1, 2, 3 and the callsign frame decode with given seeds;
- both seeds are learned from three level-1 frames, then those frames are
  decoded; the search spreads over small steps;
- level 1 in white noise, 4 frames each: 4 of 4 from +10 dB down to -9 dB
  SNR in 2500 Hz;
- noise and a steady carrier give no frame and teach no seeds;
- a receiver made in zeroed memory (as on the radio) works.

**Real audio**, from vara-by-ear's repository, used in place by an ignored
test (`VARA_WAV=... cargo test -p vara --release --test rx -- --ignored
--nocapture`), not copied here:

- `sample.flac` (42.5 s off the air on 40 m through a KiwiSDR, three
  stations' beacons, a busy band with a steady carrier): the seeds are
  learned from the three level-2 frames and all three decode with a valid
  checksum, at 2.95 s, 24.23 s and 35.66 s, 22 to 24 pilots of 24. Their
  bytes begin `2164c23c39ce1b51ad2e23`, `2164c24c69ac1ad0972e8b` and
  `2164c65c59ce5b438f5a2b`, as vara-by-ear's own published output of the
  same recording shows (its README picture; times there 2.93, 24.21,
  35.64 s). The two control frames are not decoded (not ported).
- `lessons.flac`: the seeds are learned from its three level-1 frames,
  which decode to "lessons", "plain" and "packed". Its OFDM lessons are
  not decoded.
- Both recordings give the same seeds (table 0xc04586, whitening
  0x007286). These are results; no seed is in the code.

vara-by-ear itself was run only in parts. Its dependencies numba and
soundfile could not be installed (no pip here), so they were replaced by
do-nothing stand-ins in a scratch directory, and the FLAC files were
decoded to WAV by a small decoder written for the purpose (its output
matches each file's stored MD5). Without numba the whole decoder is pure
Python, and a run on `sample.flac` had printed nothing after half an hour
and was stopped. Its `build_levels`, `turbo_encode` and `strongest_tone`
were run on their own: to make the test hashes, and to look at where the
frames are. The comparison of whole decodes is with vara-by-ear's
published output for `sample.flac`, above.

## Memory and time

- The receiver is 235 kB (x86-64 build; four 21 kB slots of baseband, the
  8.2 s ring, the seed search's tables and the decoder's work arrays). On
  the radio it lives in the receivers' shared work area
  (`SBX_RXMODE_VARA`), which is already 911 kB for WSPR, so it adds no RAM.
  No heap. The stack it needs is a few kB.
- On a PC (Intel i5-1035G4, one core): `sample.flac` with known seeds,
  front end, detection and decoding together, 0.4 s for 42.5 s of audio.
  The seed search: about 2 s for a level-1 table scan (about 300 starts),
  6 s for level 2 (about 800 starts), and well under 0.1 s for the
  whitening scan and checks. `sample.flac` took 8.2 s in all (level 1
  failed, level 2 found), `lessons.flac` 2.0 s.
- On the radio's Cortex-A9 at about 384 MHz it was **not measured**.
  Guessing it 25 to 50 times slower than the PC core: a level-1 scan 1 to
  2 minutes, level 2 3 to 5, all three levels failing 10 to 15 minutes of
  background work, done once and then saved. Decoding a kept slot with
  known seeds a few seconds. Call `work()` with a budget of a few hundred
  units at a time from a low-priority task.

## When VARA changes

A VARA release can change the seeds, or the format, or both.

- **Seeds only.** Nothing to change in code: saved seeds stop decoding
  (frames found by their pilots, if any, fail the checksum). Forget them
  (`sbx_vara_rx_forget_seeds`) and the monitor learns the new ones from
  the next frames it hears.
- **Format.** Change `crates/vara/src/format.rs` only, and raise
  `FORMAT_GENERATION` so old saved seeds are refused. What may move: the
  generator constants, a row of the level table (symbols, bins, rate), the
  pilot count and places (`tables::pilot_positions`), the puncturing and
  rate tables, the CRC, the control bits. If the table search stops
  finding a clear winner, look first at the level table and pilots; if the
  table seed is found but no whitening seed passes the checksum, look at
  the code, the CRC and the bit order. The synthesiser in
  `crates/vara/tests/common` builds frames from `format.rs` too, so the
  synthetic tests pass whatever it says: only a real recording shows a
  change is right. Keep a short recording of each VARA version for that.

## What the firmware needs

- The 12 kHz receive audio from the SSB path (as for FT8 and WSPR receive:
  Open705's scope audio feed; see CLAUDE.md), upper sideband, with the
  VARA signal centred on 1500 Hz (a VARA station's dial frequency).
- `sbx_rxmode_claim(SBX_RXMODE_VARA)`, `sbx_vara_rx_start()`, then
  `sbx_vara_rx_seeds_load()` with the file from the SD card if there is one.
- Push audio as it comes (`sbx_vara_rx_push`, cheap) and, from a
  low-priority task, call `sbx_vara_rx_work()` and read
  `sbx_vara_rx_next_event()`. On `SBX_VARA_EV_SEEDS`, save
  `sbx_vara_rx_seeds_save()` to the SD card.
- A screen: bursts, frames (level, callsign, text), and the search's
  progress (`sbx_vara_rx_status`).
- Not tested on a radio. Nothing in it can key the transmitter.

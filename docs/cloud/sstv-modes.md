# cloud/sstv-modes: more SSTV modes

Cloud session, 2026-12-17. No radio; everything below ran on a PC.
Not merged: Bruce's local session reviews and merges after the freeze.

## What was built

- `crates/sstv`: Scottie S1, S2 and DX; Robot 36 and 72 (Y, R-Y, B-Y);
  PD90, PD120 and PD180, next to Martin M1/M2. Each mode is a list of
  segments (from the end of one sync pulse to the end of the next) made of
  tones and scans, so one encoder and one streaming 12 kHz decoder serve
  all ten. The VIS code picks the mode. `Decoder::set_modes(mask)` chooses
  which modes may start a picture; `Decoder::tuning_dhz()` reports the
  tuning error measured on the sync tone. Pictures up to 640 x 496;
  `Image::line` and `Event::Line` now carry `width x 3` bytes.
- Three decoder changes that also apply to Martin (all 11 of its old tests
  still pass):
  - the next sync's end is the middle of a symmetric 12-sample step with
    the "after" level capped at black. The old "largest rise" picked a
    false edge when a bright scan followed the porch: Robot 36 lost the
    tuning from line 164 on (mean error 27 of 255);
  - a scan that runs straight into a sync pulse (Robot 36 colour, Scottie
    blue, PD's second Y) holds its last clean pixel over the 6-sample blur;
  - a pixel under 6 samples long is read from the 3 samples around its
    middle (less noise in Robot and PD; Martin and Scottie unchanged).
- Decoder RAM: 12,800 frequency samples (25.6 kB, for Scottie DX's
  1050 ms segment) plus 5 x 640 bytes of scans and a 1920-byte line.
- C interface (`shackbox_sstv.h`): mode codes 3..10, `sbx_sstv_width`,
  `sbx_sstv_height`, `sbx_sstv_rx_modes`. **Receive starts with only
  Martin M1/M2 enabled**, so the firmware's current SSTV page (written for
  320 x 256) sees nothing new until it calls `sbx_sstv_rx_modes`.
- Sources in `docs/PROVENANCE.md`: the Dayton Paper (J. L. Barber N7CXI,
  2000) for timings and VIS codes, BT.601 for the colour formulas. No GPL
  SSTV code (slowrx, QSSTV, MMSSTV) was read.

## Tests that ran (all pass)

`cargo test --workspace --release`: 525 passed, 0 failed, 17 ignored
(the ignored ones are the existing real-audio surveys). `cargo clippy
--workspace --all-targets`: no warnings. `make -C crates/shackbox-ffi/c
test`: all ten C host tests pass, including the new `test_sstv` (PD120,
496 lines, start, order and green/red levels through the C prototypes;
Robot 36 refused while only Martin is enabled).

`crates/sstv/tests/modes.rs` (13 tests), mean absolute error of 255 per
pixel, sharp bar edges left out:

| Mode | clean | 30 dB | 20 dB | clock 0.997 / 1.003 | tuned -40 / +50 Hz |
|---|---|---|---|---|---|
| Scottie S1 | 0.88 | 5.0 | 15.3 | 1.8 / 0.7 | 0.9 / 0.9 |
| Scottie S2 | 0.92 | 5.3 | 15.9 | 1.8 / 0.7 | 1.0 / 1.0 |
| Scottie DX | 0.87 | 2.5 | 7.5 | 1.8 / 0.7 | 0.9 / 0.9 |
| Robot 36 | 1.80 | 9.9 | 27.9 | 4.1 / 1.0 | 1.9 / 1.9 |
| Robot 72 | 1.77 | 9.8 | 27.7 | 4.0 / 1.0 | 1.9 / 1.8 |
| PD90 | 1.71 | 7.4 | 21.7 | 4.6 / 0.8 | 2.0 / 1.8 |
| PD120 | 1.71 | 9.9 | 28.0 | 4.6 / 0.8 | 1.8 / 1.8 |
| PD180 | 1.74 | 9.9 | 28.1 | 4.4 / 1.0 | 1.9 / 1.8 |

SNR is in 3 kHz. No lines were missing in any of these runs. The Y, R-Y,
B-Y modes are noisier because colour-difference noise is multiplied up to
2 times into R, G and B (and Robot 36's colour scans are 1.65 samples a
pixel at 12 kHz); their limits in the test are 1.5 times (Robot 36: 2
times) those of the RGB modes.

Also checked: line lengths equal the sums of the paper's parts (S1
428.22 ms, S2 277.692, DX 1050.3, Robot 36 150, Robot 72 300, PD90 703.04
a line pair, PD120 508.48, PD180 754.24; Martin unchanged at 446.446 and
226.798); picture times round to the names (36, 72, 90, 126, 187 s); the
audio length is preamble plus picture to within 2 samples; every VIS code
and mode number distinct; for every new mode a wrong parity bit starts no
picture while the same slot with the right tone does; a mode left out of
the mask is ignored and the mode alone in the mask starts; transmitter
rates 8, 24 and 48 kHz resampled to 12 kHz (Robot 36, S2, PD90); four
pictures of different modes back to back all start and end; a PD90
picture cut off ends with Lost; the tuning read-out within 5 Hz of a
-40/+50 Hz shift; YCbCr round trip within 2 levels.

## Not tested

- **No real SSTV audio, station or program.** The encoder and decoder agree
  with each other and with the paper's figures only. No public-domain SSTV
  recording was found in this session. A first real test would be an ISS
  SSTV event (PD120 or PD180) or a recording decoded by another program.
- Nothing on a radio: not the ARM's speed, not real SSB audio (AGC,
  fading, filters), not the firmware's SSTV page with the new modes (it
  still asks only for Martin).
- The Robot 36 even/odd separator tone is sent but not used by the decoder
  to check line parity; a lost line pair is not resynchronised by it.
- Slant beyond the per-line sync, and noise below 20 dB, were not
  measured for the new modes.
- Transmit needs the SSB audio transmit path, which the firmware does not
  have; nothing was sent on the air.

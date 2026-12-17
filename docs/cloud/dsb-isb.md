# cloud/dsb-isb: DSB and ISB receive and transmit (library only)

Cloud session, 2026-12-17. No radio; everything below ran on a PC.
Not merged: Bruce's local session reviews and merges. Part of the Ideas
item "DSB and ISB".

## What was built

- `crates/sideband` (no_std, no allocation, `libm` only), on complex
  baseband (I/Q, carrier at 0 Hz, upper sideband = positive frequencies)
  at 12, 24 or 48 kHz:
  - One complex band-pass `lp(n) e^(j w0 n)` (Blackman windowed sinc,
    255 / 511 / 1023 taps: 21 ms at every rate) passes the audio band
    (default 300..2700 Hz, settable 100..6000 Hz) on the upper side; its
    conjugate the lower side. The real part is symmetric and the imaginary
    part antisymmetric, so each output costs about N/2 multiply-adds.
  - `Rx` (`Mode::Dsb`): in-phase output through the band-pass with a
    Costas loop (6 Hz loop, on by default) for the suppressed carrier's
    phase, plus a frequency-locked aid on the squared signal that pulls in
    errors up to +-50 Hz and switches off once the loop holds. Reports the
    frequency error and a lock measure.
  - `Rx` (`Mode::Isb`): upper and lower sideband as two channels
    (`Usb`/`Lsb` give one).
  - `Tx`: DSB from one audio channel (I only), ISB from two (each at half
    level so the sum stays in range), USB/LSB. No carrier: the band-pass
    passes no DC.
  - **Transmit is library only**: it computes samples and keys nothing.
    The firmware has no SSB/IQ transmit path yet; any use must sit behind
    the transmit switch (OFF by default), the max power cap, the SWR trip
    and the watchdog, and be bench-checked first. Written in the crate
    docs, the C header and the ffi module.
- `crates/shackbox-ffi`: `src/sideband_if.rs`, `include/shackbox_sideband.h`
  (`sbx_dsb_*`, `sbx_isb_*`, `sbx_sideband_*`), `c/test_sideband.c`.
  No static state: the caller gives the memory (`sbx_sideband_rx_bytes()`
  = 24,664 bytes, `_tx_bytes()` = 24,616 bytes on x86-64; heap while a
  page is open), the object is built in place (zero-filled, never on the
  stack; `Mode` is `repr(u8)` so zero is valid), and the pointer is the
  handle, checked by a tag word and the mode. ISB stereo: lower left,
  upper right (swap setting). Integers and pointers only; `abi_guard`
  covers the file.

## Tests that ran (all pass)

- `cargo test --workspace --release`: 128 test binaries, 775 passed,
  0 failed, 21 ignored (other crates' real-recording tests). Re-run of
  `-p sideband -p shackbox-ffi` after the last ffi change: all pass.
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (Open705 clone next to the repo):
  every C test passes, `test_sideband` included.
- `crates/sideband/tests/sideband.rs` (numbers from `--nocapture`):
  - ISB receive, tone on one side, 300..2700 Hz in 100 Hz steps: worst
    opposite-sideband rejection 103.4 dB (12 kHz), 101.6 dB (24 kHz),
    101.0 dB (48 kHz); gain 400..2600 Hz flat to 0.00 dB.
  - Outside the band (12 kHz, upper channel): 50 Hz -79.3 dB, 3500 Hz
    -107.3 dB, 4500 Hz -126.6 dB. Band narrowed to 300..1800: 2500 Hz at
    -105.4 dB.
  - DSB receive, speech-like audio (two tones under a 3 Hz syllable
    envelope), carrier errors 0 / +3 / -12 / +30 Hz at phases 1 / -2 /
    0.4 / 2.5 rad, all three rates: correlation with the sent audio
    |1.0000|, frequency error found exactly, lock measure 1.000 (sign of
    the audio may flip: the usual DSB 180-degree ambiguity, inaudible).
  - DSB receive in white noise, SNR 10.8 dB in 2.4 kHz, +7 Hz: correlation
    0.9601 against 0.9612 for a perfect demodulator; error found 7.19 Hz;
    lock measure 0.338 (noise lowers it; documented as a quality figure).
  - Loop off with a 1 rad phase error: level 0.5403 = cos 1, as expected.
  - DSB transmit with a -14 dBFS DC offset on the audio: carrier 81.3 /
    82.4 / 83.0 dB below the sideband pair.
  - 99 % occupied bandwidth (noise audio): USB 2455 Hz, LSB 2452 Hz, DSB
    5414 Hz, ISB 5408 Hz at 12 kHz (DSB/USB 2.205, ISB/USB 2.203; same at
    24 and 48 kHz); power outside +-3200 Hz about -109 dB; SSB opposite
    side about -108 dB.
  - ISB transmit then receive: each channel back at -6.02 dB (half
    level), crosstalk -114 dB or better.
  - Buffer handling in Q15 (short and odd buffers, LSB from the lower
    input, DSB Q channel all zero), rate and band refusals, filter
    symmetry against a direct convolution.
- `crates/shackbox-ffi` unit tests: bad handles (null, short, unbuilt,
  wrong kind or mode, negative counts) refused; ISB through the C calls
  with the swap. `c/test_sideband.c`: malloc'd memory, ISB modulator into
  ISB receiver (upper tone right, other side -120 dB), DSB with a 9 Hz
  carrier error found as 9000 mHz, lock 100 %, level within 0.01 dB.
- A bug caught by the C test and fixed before commit: a receiver built in
  zero-filled memory had the carrier loop off (now `configure` turns it
  on).

## Not done / not tested

- Nothing on a radio, no real DSB/ISB recording (none available).
- Not wired into the firmware: the receive side needs complex baseband
  (I/Q) from the SHARC, which today sends demodulated audio and the FM
  discriminator to the ARM, not I/Q; either a new SHARC word for I/Q at
  12 kHz or doing this on the SHARC. The stereo jack output path is
  firmware work too.
- Transmit needs an SSB/IQ transmit path the firmware does not have, and
  then the transmit switch, power cap, SWR trip, watchdog and a bench
  check. DSB/ISB take twice the bandwidth of SSB: mind busy bands.
- Cortex-A9 time not measured. Rough count: 12 kHz receive is about 256
  multiply-adds a sample (3 M/s) for ISB, about the same plus a sine and
  cosine for DSB with the loop; 48 kHz is 16 times that. Use 12 kHz on the radio.
- The Costas loop was tuned on synthetic speech-like audio only; real
  voice with long pauses, fading and a drifting transmitter is untested.

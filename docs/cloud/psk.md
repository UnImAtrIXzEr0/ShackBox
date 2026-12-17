# cloud/psk: PSK31, PSK63 and PSK125

Built by a cloud session on 2026-12-17 with no radio. PC-tested only, on
synthetic audio. Nothing here has been on the air or on a ShackBox build.
Not merged into master (weekend feature freeze); Bruce's local session
reviews and merges.

## What was built

- `crates/psk` (no_std, no allocation, `libm` only):
  - `varicode`: G3PLX's Varicode for ASCII 0-127 and a bit decoder.
    Typed, then checked entry by entry against ITU-R M.2034 (all 128
    match). ARRL's "PSK31 Specification" page has the same table but its
    copy is misaligned around codes 90-95; M.2034 was used.
  - `modulator`: queued text (256 bytes) to audio at 8, 12, 16, 24 or
    48 kHz. A 0 bit is a phase reversal; the amplitude follows a cosine
    through zero at each reversal. Half a symbol fade in, about 1.5 s of
    reversals, the text (LF sent as CR LF, bytes above 127 as '?'),
    reversals while the queue is empty, then after `finish()` half a second
    of carrier and a half-symbol fade out. `stop()` ends at once.
    **Audio only**: it keys nothing.
  - `rx`: audio to text at the same rates. Mixer, triangular decimating
    filter to 16 points a symbol, a capture filter feeding a squared-signal
    coarse AFC (pulls in a signal up to about 50 Hz off; the AFC is held to
    +-60 Hz), a raised-cosine receive filter 1.5 symbols long, symbol timing
    from the envelope dips at reversals (with symbols added or dropped when
    the timing wraps), differential detection, a fine decision-directed AFC,
    and a squelch on the average of cos(2 x phase step): a slow 48-symbol
    average opens at 0.45 (settable), a quick 12-symbol one opens at 0.75 by
    itself so a clean signal opens in about 17 symbols. Prints printable
    ASCII and LF (CR dropped).
  - Sizes: `Receiver` 3984 bytes, `Modulator` 336 bytes.
- `crates/shackbox-ffi`: `src/psk_if.rs`, `include/shackbox_psk.h`
  (`sbx_psk_rx_*`, `sbx_psk_tx_*`; integers and pointers only; the
  `abi_guard` test covers both files), `c/test_psk.c` added to the C
  Makefile. No `dv_mode`: PSK needs the SSB audio paths, not the FM
  frequency path.

## Tests that ran (all pass)

`cargo test --workspace --release` (96 test binaries after merging master, 0 failed),
`cargo clippy --workspace --all-targets` (no warnings),
`cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`,
`make -C crates/shackbox-ffi/c test` (all C host tests including master's test_acars, with a clone of
Open705 for `modes.h`; `test_psk` passes each mode with a 30 Hz offset).

`crates/psk/tests/psk.rs` (the receiver tests use a test-only
synthesiser written separately from the crate's modulator):

- Varicode structure: 128 distinct codes, all 88 valid patterns of up to 9
  bits used once and 40 of 10 bits, none with "00"; the bit decoder reads
  text and rejects runs longer than any code.
- Modulator: exact length (fade + 48 + data + 16 + fade symbols), quiet
  start and end, no clicks (sample-to-sample step never beyond a full-scale
  sine's), refusals, queue full at 256, `clear`, `stop`, '?' for non-ASCII.
- Spectrum: for random text the power 4, 5, 6, 8 and 12 baud from the
  carrier is more than 40 dB below the peak, every mode.
- Round trip modulator to receiver: every mode at 8, 12, 16, 24 and 48 kHz,
  text with LF exact, no bad codes.
- Independent synthesiser, clean: every mode exact.
- Frequency offset -50, -35, -20, -7, +7, +20, +35, +50 Hz, every mode:
  text copied and the AFC reading within 2 Hz of the true offset.
- Transmitter clock off by -0.5, -0.1, +0.1, +0.5 %: every mode exact.
- Noise alone: 10 minutes of white noise per mode prints nothing; a steady
  carrier alone prints nothing. Measured separately (tests/probe.rs,
  `--ignored`): over 40 minutes of noise per mode the slow squelch average
  peaked at 0.35 (opens at 0.45) and the quick one at 0.64 (opens at 0.75).
- Squelch opening time on a clean signal (probe): 17 symbols on frequency;
  PSK31 43 symbols at 50 Hz off, PSK63 37, PSK125 33 (the preamble is 48,
  94 and 188 symbols).
- Unread text: the 256-byte ring keeps the first 256 and counts the rest.

Noise sweep (`noise_sweep`, white noise, SNR in 2500 Hz against the
steady-carrier power, 4 runs of 180 characters each after a lead-in copy;
character error rate by edit distance, squelch at its default):

| SNR dB | PSK31 | | SNR dB | PSK63 | | SNR dB | PSK125 |
|---|---|---|---|---|---|---|---|
| -13 | 100 % | | -10 | 99.7 % | | -7 | 85 % |
| -12 | 81 % | | -9 | 48 % | | -6 | 38 % |
| -11 | 37 % | | -8 | 14 % | | -5 | 11 % |
| -10 | 6.1 % | | -7 | 6.7 % | | -4 | 5.0 % |
| -9 | 0.97 % | | -6 | 2.9 % | | -3 | 1.7 % |
| -8 | 0 % | | -5 | 1.1 % | | -2 | 0.6 % |

The test guards PSK31 at -9 dB, PSK63 at -5 dB and PSK125 at -2 dB (each
under 2 %). With the squelch off the demodulator alone gives PSK31 12.5 %
at -11 dB and 48 % at -12 dB: the squelch costs about 1 dB at the weak
edge. Tried and kept: a receive filter 1.5 symbols long instead of the
exact matched filter (2 symbols): PSK31 at -10 dB went from 12 % to 4 %.
Tried and dropped: a faster coarse AFC while the squelch is closed: PSK31
at -9 dB went from 1 % to 29 % (it wanders when the squelch flickers).
PSK63 is about 4 dB worse than PSK31 rather than the 3 dB the rate alone
explains; not investigated.

PC speed: 60 s of 12 kHz audio in 14 ms (PSK31) and 18 ms (PSK125) on a
2.1 GHz Xeon; not measured on the ARM.

## Not tested / not done

- No radio, no real recordings, nothing on air. The detector's real PSK31
  sample (qsl.net, unlicensed, not in the repo) was not available here.
- Not tried against another PSK program (fldigi etc.) either way.
- Fading, multipath, impulse noise, a second signal close by, real AGC.
- QPSK31/63 (optional item): not built.
- No waterfall or click-to-tune; the caller gives the audio frequency.
- Transmit needs the SSB audio transmit path (not in the firmware yet) and
  must go through the transmit switch, power cap and watchdog; then a
  bench check of the spectrum (the 40 dB figure above is the audio only).
- Firmware wiring, the screen, the README and site entries: Bruce's local
  session.

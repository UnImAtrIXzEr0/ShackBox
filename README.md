# shackbox-modes

Digital modes in Rust for [Open705](https://github.com/va3bpf/Open705), the
open-source IC-705 firmware. Each mode is a portable `no_std` crate tested
with `cargo test` on a PC, then linked into Open705's C program as a static
library behind its `struct dv_mode` interface.

Status: **APRS, CW, WSPR (transmit and receive), FT8 (transmit, receive and
contact sequencing), AX.25 connected mode, a packet BBS, a logbook and an
antenna SWR sweep, all tested off the radio only.** Not yet built into
Open705 or run on a 705. Receiving WSPR and FT8 needs SSB audio on the ARM. Open705's remote-audio feed
already carries it (read in the source, not tried on a radio); it needs
sharing between the web page and a decoder. See CLAUDE.md.

## What's here

| Path | What |
| --- | --- |
| `crates/aprs` | AFSK 1200 modem, HDLC, AX.25, APRS parsing (plain, compressed, Mic-E, objects, messages, status), station table, SmartBeaconing, digipeater, map geometry |
| `crates/cw` | Morse table and prosigns, text keyer (WPM, Farnsworth, weight), adaptive CW decoder |
| `crates/wspr` | WSPR type 1 encoder (packing, FEC, 162 symbols), a frequency modulator for Open705's transmit path, and a receiver (spectrogram, sync search, Fano decoder) |
| `crates/ft8` | FT8: message packing, CRC, LDPC encoder and belief-propagation decoder, a receiver (streaming spectrogram, Costas sync search, soft decisions, repeated passes), a Gaussian-shaped transmit modulator, and a contact sequencer |
| `crates/ax25link` | AX.25 v2.0 connected mode: windowed I frames, flow control, retries, digipeater paths, frame reject |
| `crates/bbs` | Personal packet BBS: mailbox commands, store interface, band lock, ID timer |
| `crates/logbook` | QSO log: ADIF export and import, dupe check, POTA activation count |
| `crates/antenna` | Contained SWR sweep using the radio's own SWR bridge: plan limits, state machine, analysis |
| `crates/rtty` | RTTY: ITA2 Baudot tables, an FSK decoder (45.45, 50, 75, 100 baud; mark/space and two noise reference channels) and a transmit modulator for the 24 kHz path |
| `crates/hell` | Feld Hell (Hellschreiber): our own 5x7 font, a keyed-tone audio transmitter and a picture receiver (columns of grey pixels, with a clock loop that follows the sender's rate) |
| `crates/hell` (`fm`) | FM Hell: the same picture, each pixel a frequency (ink up, blank down, default shift 245 Hz as in IZ8BLY's FSK-Hell; not the MSK FM-Hell); fits Open705's frequency transmit and discriminator receive paths |
| `crates/aprs/src/radar.rs` | APRS radar view logic: stations by bearing and distance, fading, range rings, tap (`shackbox_radar.h`) |
| `crates/mapfile`, `tools/mapbake` | Baked street maps for the SD card: a streaming reader (`shackbox_mapfile.h`) and a PC tool that bakes an OpenStreetMap extract (format in `docs/MAP_FORMAT.md`) |
| `web/` | The radio's Wi-Fi map page (radar and baked street map, plain JS) and its map reader; `sbx_webmap_stations_json` supplies the station list |
| `crates/audio` | Receive audio fan-out: rate conversion (16, 9.6, 8, 24, 48 kHz to a decoder's rate) and up to four consumers behind one feed |
| `crates/sstv` | SSTV Martin M1 and M2: encoder and a streaming decoder (analytic-signal frequency, VIS, per-line sync, tuning correction); synthetic audio only, format from memory, not checked against a real station (`shackbox_sstv.h`) |
| `crates/detect` | Mode detector: from six seconds of 12 kHz audio, guesses noise, carrier, CW, RTTY (with shift), AFSK 1200, Hell, FT8, PSK31 or WSPR from the spectrum, the keying and the way tone pairs alternate |
| `crates/shackbox-ffi` | C interface (`include/shackbox_*.h`), the `dv_aprs`, `dv_wspr`, `dv_ft8` and `dv_rtty` modes (`c/*_mode.c`), host C tests |
| `docs/INTEGRATION.md` | How to link it into Open705, the float-ABI rule, what to measure on the radio |
| `docs/OPEN705_ISSUE.md` | Draft feature issue for Open705 (agree before coding, per their rules) |
| `CLAUDE.md` | Handoff notes and the plan, for Claude Code |

## Build and test

```sh
cargo test --workspace --release                       # Rust tests
cargo test -p aprs --release -- --ignored --nocapture noise_sweep
cargo run  -p aprs --release --example bench           # receive speed
git clone https://github.com/va3bpf/Open705.git ../Open705
make -C crates/shackbox-ffi/c test OPEN705=../../../../Open705   # C interface via Open705's modes.h
cargo build --release -p shackbox-ffi --target armv7a-none-eabihf   # the IC-705 library
```

## Results so far (PC)

- Parsing matches aprslib on plain, timestamped, compressed, Mic-E (with
  altitude), object, message and status packets.
- Modem loopback: all frames through ±4.5 dB FM twist, 1500 to 3500 Hz
  deviation, ±2000 ppm clock error with ±600 Hz carrier offset.
- Noise sweep (white noise across the 24 kHz discriminator, 3 kHz
  deviation): 60/60 frames up to 1000 Hz rms, 57/60 at 1200, 38/60 at 1500.
  A relative benchmark for future changes, not a real-world sensitivity
  figure.
- Speed: about 1800x real time on the PC (23 ns a sample).
- The C test sends a beacon through `dv_aprs.tx_sample`, feeds it back
  through `dv_aprs.rx_samples`, and gets the frame and the station back.

### CW (PC)

- Keyer: exact PARIS timing (3.000 s for "PARIS " at 20 WPM), Farnsworth
  spacing, prosigns.
- Decoder: every character at 12 to 40 WPM once locked (it starts at 20 WPM
  and locks within the first word at 40), through Farnsworth spacing, a
  15 to 30 WPM jump and hand-sent timing off by up to 20%. It has an SNR
  squelch: noise alone prints about 0.2 characters in 30 s. On synthetic
  white noise (20 WPM, 2000 Hz tone): about 0.4% of characters wrong at
  11 dB in 250 Hz, 4% at 9 dB, 25% at 7 dB, and below about 5 dB it prints
  little instead of garbage. Not tried on real receiver audio (AGC, QSB,
  fading).
  `cargo test -p cw --release -- --ignored --nocapture cw_noise_sweep`

### WSPR (PC)

- Encoder matches a published known answer; the receiver (mixer, decimator,
  spectrogram, sync search, Fano decoder) decodes 10 of 10 synthetic signals
  at -27 dB in 2500 Hz, 6 of 10 at -28, 2 of 10 at -29; several at once;
  noise alone decodes nothing. WSPR has no CRC, so a spot should be shown
  only once it repeats. Synthetic noise only: no real recordings tried.

### FT8 (PC)

- LDPC, CRC and message packing round-trip; every codeword satisfies every
  parity check. The transmit modulator's output is decoded by our own receiver.
- Receiver on real recordings (ft8_lib's test files, run in place and not
  copied here, see docs/PROVENANCE.md): 299 of the 353 messages WSJT-X
  decoded (85%), plus 21 it did not, all passing the CRC. By WSJT-X's own
  SNR: 97 of 99 at 0 dB and above, 119 of 132 from -9 to -1 dB, 52 of 68
  from -15 to -10, and 31 of 54 at -16 dB and below. Each decoded signal is
  subtracted from the audio and the search repeated (one round alone gets
  69%). About 0.3 s a slot on the PC; not measured on the ARM.
  `cargo test -p ft8 --release --test real_audio -- --ignored --nocapture`

### RTTY (PC)

- Synthetic audio only; no real recordings yet. Text decodes exactly at
  8, 12, 24 and 48 kHz and at 45.45, 50, 75 and 100 baud, with tones up to
  18 Hz off and a sender clock up to 1.5% off, and with reversed polarity.
- Noise (white, signal 45.45 baud, text 55 characters, 20 runs each):
  0% of characters wrong at +4 dB in 2500 Hz, 11% at +2, 65% at 0, and the
  squelch keeps noise alone from printing. Measured with
  `cargo test -p rtty --release --test rtty -- --ignored --nocapture noise_sweep`.
- Not tried: real receiver audio (AGC, fading, off-frequency drift), a
  decoder that tunes itself, multiple stop-bit lengths other than 1.5.

### Hell (PC)

- Synthetic audio only; no real recordings. The picture decodes exactly
  (every pixel, after the first two columns) at 8, 12 and 24 kHz, with the
  sender's clock 0.5% fast or slow, and with white noise (rms 3000 against a
  tone of amplitude 8000) added. Noise alone draws nothing (under 20 columns
  in 20 s). Where a column starts is not in the signal: the screen has to
  offer a slip control. The first two columns of a transmission can be wrong,
  because the squelch opens after the first ink has gone by.
- Not tried: real receiver audio, noise levels near the limit (no sweep
  yet), Slow Hell, PSK Hell, automatic column alignment.

### Mode detection (PC)

- Signals made by the other crates' own transmitters (CW at 15, 25 and 35
  wpm, RTTY at 170 and 425 Hz shift, AFSK 1200 from the APRS modulator, Hell,
  FT8 and a steady carrier), with white noise, six windows each at different
  starting points. Every one is named right at 20, 10 and 0 dB in 2500 Hz
  (confidence 50 or more). At -5 dB RTTY, AFSK and Hell are still right and
  CW, FT8 and the carrier become "unknown"; below that it says "unknown" or
  "noise". It never named a different mode: that is a test over -5 to -20 dB.
- Noise alone is "noise" at five levels from 10 to 12000 (rms). A voice-like
  sound (harmonics of a 120, 170 or 200 Hz pitch, with syllable-rate level
  changes and noise) is not named as a digital mode: the first version called
  it CW, and a rule against several strong tones apart fixed that.
- PSK31 (with data and idling, whose spectrum is two lines 31 Hz apart) is
  named at 20, 10 and 0 dB, by the clock line its phase reversals put in the
  signal's level. WSPR is named by the spread of its four tones (about 4 Hz,
  seen with a fine transform over the six seconds): in about half of the
  six second windows. The rest come out as "carrier" or "unknown", because a
  stretch of WSPR that happens to use two neighbouring tones looks like a
  plain carrier; a real carrier was never called WSPR (30 windows).
- Not tried: real receiver audio, voice recordings, two signals at once, CW
  sent by hand, real SSTV recordings, slot timing, fading, PSK63 or QPSK31. The mode names are
  guesses to offer.

## License

MIT, like Open705.

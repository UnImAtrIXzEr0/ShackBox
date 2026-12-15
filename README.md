# open705-modes

Digital modes in Rust for [Open705](https://github.com/va3bpf/Open705), the
open-source IC-705 firmware. Each mode is a portable `no_std` crate tested
with `cargo test` on a PC, then linked into Open705's C program as a static
library behind its `struct dv_mode` interface.

Status: **APRS, CW, WSPR transmit, AX.25 connected mode, a packet BBS and an
antenna SWR sweep, all tested off the radio only.** Not yet built into
Open705 or run on a 705.

## What's here

| Path | What |
| --- | --- |
| `crates/aprs` | AFSK 1200 modem, HDLC, AX.25, APRS parsing (plain, compressed, Mic-E, objects, messages, status), station table, SmartBeaconing, digipeater, map geometry |
| `crates/cw` | Morse table and prosigns, text keyer (WPM, Farnsworth, weight), adaptive CW decoder |
| `crates/wspr` | WSPR type 1 encoder (packing, FEC, 162 symbols), a frequency modulator for Open705's transmit path, and a receiver (spectrogram, sync search, Fano decoder) |
| `crates/ft8` | FT8 message packing, CRC, LDPC encoder and belief-propagation decoder, and a receiver (streaming spectrogram, Costas sync search, soft decisions) |
| `crates/ax25link` | AX.25 v2.0 connected mode: windowed I frames, flow control, retries, digipeater paths |
| `crates/bbs` | Personal packet BBS: mailbox commands, store interface, band lock, ID timer |
| `crates/logbook` | QSO log: ADIF export and import, dupe check, POTA activation count |
| `crates/antenna` | Contained SWR sweep using the radio's own SWR bridge: plan limits, state machine, analysis |
| `crates/open705-ffi` | C interface (`include/open705_aprs.h`), the `dv_aprs` mode (`c/aprs_mode.c`), a host C test |
| `docs/INTEGRATION.md` | How to link it into Open705, the float-ABI rule, what to measure on the radio |
| `docs/OPEN705_ISSUE.md` | Draft feature issue for Open705 (agree before coding, per their rules) |
| `CLAUDE.md` | Handoff notes and the plan, for Claude Code |

## Build and test

```sh
cargo test --workspace --release                       # Rust tests
cargo test -p aprs --release -- --ignored --nocapture noise_sweep
cargo run  -p aprs --release --example bench           # receive speed
git clone https://github.com/va3bpf/Open705.git ../Open705
make -C crates/open705-ffi/c test OPEN705=../../../../Open705   # C interface via Open705's modes.h
cargo build --release -p open705-ffi --target armv7a-none-eabihf   # the IC-705 library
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
  15 to 30 WPM jump, hand-sent timing off by up to 20%, and noise at 1500
  rms against a 2000 tone (0 errors in 10 runs). At 3000 rms (about 5 dB
  SNR in a 250 Hz bandwidth) it falls apart: the baseline to improve on.
  `cargo test -p cw --release -- --ignored --nocapture cw_noise_sweep`

## License

MIT, like Open705.

# cloud/xmas-morse: CW sidetone for the Christmas start-up greeting

Branch `cloud/xmas-morse` (cloud session, 2026-12-18). Library and C
interface only; nothing in firmware/, site/ or CLAUDE.md was touched. Not
merged into master. Nothing ran on a radio. Nothing transmits.

## What was built

- `crates/cw/src/sidetone.rs`: `Sidetone`, text to keyed sine audio samples
  for the speaker. Pitch 200..1500 Hz, 5..60 WPM ("PARIS" timing from the
  existing keyer), peak level 0..32767, sample rate 8, 12, 16, 24 or 48 kHz
  (anything else refused). Raised-cosine edges, 5 ms by default (0..20 ms;
  0 is hard keying, for comparisons). The ramp up starts at key-down and the
  ramp down at key-up, so the half-amplitude width of each mark is the
  keyer's mark length. `stop()` drops the queue and fades out over the edge
  time instead of cutting off.
- Receive-side audio only: `Sidetone` owns a private `Keyer` ticked once per
  audio sample and exposes no key or PTT state, so there is nothing for it to
  drive a key line or transmitter with.
- C interface `sbx_cw_sidetone_*` in `crates/shackbox-ffi/src/cw_sidetone_if.rs`,
  prototypes in the sidetone section of `include/shackbox_cw.h`:
  `start(rate, pitch, wpm, level)`, `set_rise_ms`, `send`, `read(out, n)`,
  `busy`, `stop`. Integers and pointers only; added to the `abi_guard` list.
  Its own state (about 330 bytes of .bss), separate from the transmit keyer
  in `cw_if.rs`.

## Tests that ran (all passed)

- `crates/cw` sidetone unit tests (4):
  - "MERRY CHRISTMAS 73" at 20 WPM at every rate (8/12/16/24/48 kHz): the
    marks and gaps measured from the audio (peak envelope, half-level
    threshold) match the Morse table run for run, each within one tone
    period + 1.5 ms of 1, 3 or 7 dits of 60 ms; the whole message is
    within 1% of 170 dits (10.2 s).
  - Click-free edges: Goertzel power from 1000 to 3500 Hz (300 Hz and more
    from the 700 Hz pitch) against the pitch over "MERRY 73" at 8 kHz:
    shaped worst -65.8 dB, hard-keyed worst -43.1 dB. The test requires the
    shaped one to be 20 dB better than hard keying and below -50 dB.
  - Level and pitch: peak 9900..10000 for level 10000; steady RMS within 50
    of level/sqrt 2; zero-crossing pitch within 15 Hz of 700; level 0 is
    silent.
  - 44.1 kHz and 0 Hz refused; `stop()` mid-dah fades within the 5 ms edge
    (40 samples at 8 kHz), then silence.
- `shackbox-ffi` (3 new + abi_guard): the greeting through the C interface
  at 12 kHz (10.2 s, peak 7900..8000); bad input (bad rate, NULL, negative
  n, not started); **never touches the transmit keyer**: while the sidetone
  plays, `sbx_cw_busy()` and `sbx_cw_ptt()` stay 0 at every block, and the
  non-comment source of `cw_sidetone_if.rs` names no `cw_if`, `sbx_cw_tick`,
  `ptt`, `tx_guard`, `radio_tx` or `Keyer`. The test shares `cw_if`'s test
  lock so the two never drive the global keyer at once.
- C host test `crates/shackbox-ffi/c/test_cw_sidetone.c` (added to `make
  test`): `PASS sidetone: "MERRY CHRISTMAS 73" 122400 samples (10.20 s) at
  12 kHz, peak 8000, transmit keyer idle`.
- `cargo test --workspace --release`: 1072 passed, 0 failed, 26 ignored.
- `cargo clippy --workspace --all-targets --release`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c OPEN705=../../../firmware test`: all 41 C
  host tests pass (OPEN705 pointed at this repo's firmware/ tree, as there is
  no separate Open705 clone here).

## Not done (needs the laptop session, then the radio)

The firmware wiring, per the Ideas item "Christmas start-up" (2):

1. A setting SET > Display > Start-up Morse: OFF/ON plus the text (default
   "MERRY CHRISTMAS 73"), in a free settings byte (the laptop session knows
   which; older files read OFF or ON as Bruce prefers).
2. At start, after the splash and after the audio path is up, if ON and the
   speaker is not muted (AF level > 0): `sbx_cw_sidetone_start(rate, CW pitch,
   20, level from the AF setting)`, `sbx_cw_sidetone_send(text)`, then feed
   `sbx_cw_sidetone_read()` blocks into the local playback path the replay /
   voice-memory pages already use (the SHARC 0x6F playback word or
   whichever local-audio path the firmware prefers), at that path's rate.
   Run it from a task, never at the start-up critical path, so it does not
   delay start-up; stop it (`sbx_cw_sidetone_stop`) on any key press, on
   PTT and whenever transmit is requested.
3. A firmware test that tx_guard sees no request while it plays (the library
   side is covered above), and the radio checks: it sounds right, no clicks,
   start-up time unchanged.

Not measured: how the firmware's playback path, AGC or the speaker amplifier
shape these samples; the actual pitch and level setting values on the radio.

# cloud/tx-hooks: the transmit-hook list and three library transmitters

Built by a cloud session on 2026-12-18 with no radio, on `cloud/tx-hooks`
(from master 06ee5dc). It is for the Ideas item "Finish the transmit
hooks". It does not touch `firmware/`, `site/` or `CLAUDE.md`.

- **Nothing here keys anything.** Nothing ran on a radio, and nothing
  went on the air.
- It is not merged into master. Bruce's local session reviews and merges
  it.

## What was built

1. **`docs/TX_HOOKS.md`.** Every mode and page is listed with:
   - whether it transmits today, with file and function;
   - which library transmitter exists, and what it outputs: frequency
     samples for the 24 kHz path, or audio that needs SSB audio out;
   - what is missing;
   - whether it goes through `tx_guard`, and which source;
   - the bench check it needs.

   It also lists the never-transmit modes and pages, ranks the missing
   hooks by effort and value, and says what was read in the code and
   what was inferred. It was written by reading `firmware/` only.

2. **FT4 transmitter** (`crates/ft8/src/ft4.rs`: `Modulator`, `tone_q15`,
   `ms_to_cycle`, `TX_SAMPLES_PER_SYMBOL`, `TX_TOTAL_SAMPLES`).
   - It gives frequency samples for Open705's 24 kHz path, in Q15 of
     4000 Hz.
   - The shaping is Gaussian frequency pulses with the paper's BT = 1.
   - The C interface is `sbx_ft4_set_message`, `_set_offset_hz`,
     `_ms_to_cycle`, `_symbols_sent`, `_tx_pending`, `_tx_start`,
     `_tx_sample` and `_tx_stop`, in `shackbox_ft4.h`.

3. **SSTV frequency output**. `sstv::Encoder::next_freq_q15` and
   `sbx_sstv_tx_read_freq` give SSTV, every mode, as frequency samples
   (1100-2300 Hz). That makes SSTV transmit possible without SSB audio
   out.

4. **MarsChat beacon transmit** (`crates/marschat/src/tx.rs`: `encode`,
   `code_of`, `symbols`, `Beacon`).
   - The C interface is `sbx_marschat_beacon_start`, `_next` and
     `_next_seq`.
   - `sbx_wspr_set_symbols` lets the existing WSPR transmitter (`dv_wspr`)
     send the frames.
   - The encrypted flag is refused.
   - The hook must key the callsign in CW after the frames.

Each one is documented (in rustdoc and the C header) as giving samples or
symbols only, with the firmware's transmit check deciding whether they go
out.

## Tests that ran (2026-12-18, this branch)

- **`cargo test --workspace --release`**: 197 test binaries (doc tests
  included), **1084 passed, 0 failed, 26 ignored**. The ignored ones are
  the existing real-audio surveys and slow sweeps. This was run before a
  one-line clippy fix to `crates/marschat/tests/tx.rs` (`[b' ']` to
  `*b" "`). That file's 6 tests were run again after the fix: 6 passed.

  New on this branch:
  - `crates/ft8/tests/ft4_tx.rs`: 7.
  - `crates/sstv/tests/freq_tx.rs`: 3.
  - `crates/marschat/tests/tx.rs`: 6.
  - `shackbox-ffi`: 3 new unit tests (`ft4_if`
    `transmit_through_the_c_functions`, `wspr_if`
    `raw_symbols_are_sent_as_given`, `marschat_if`
    `a_beacon_through_the_c_functions_is_heard_back`). One existing test
    was extended (`sstv_if`
    `a_picture_goes_out_and_comes_back_through_the_c_interface`, now with
    the frequency output).

  The round trips go through this repo's own receivers:
  - FT4: FM-modulated to 12 kHz audio, then decoded by `ft4::Receiver`
    (text, frequency within 10.5 Hz, dt within 25 ms).
  - SSTV: M1, S1, R36 and PD90 FM-modulated, then read back by
    `sstv::Decoder` (mean error under 4 of 255, no line lost).
  - MarsChat:
    - frames go through `classify` and the `Monitor`;
    - the symbols go through `wspr::decode::decode_raw` and come back as
      the same 50 bits;
    - the document's HELLO bytes are reproduced.
- **`cargo clippy --workspace --all-targets`**: no warnings, after the
  fix above.
- **`cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`**:
  builds.
- **`make -C crates/shackbox-ffi/c test OPEN705=<repo>/firmware`**: all 41
  C host tests pass. This branch's `firmware/src/modes/modes.h` stood in
  for the Open705 clone. The tests include:
  - the new `test_ft4tx`: 120960 samples, 105 symbols, none off a tone,
    the ramp tones and the Costas arrays in place;
  - `test_wspr`, extended with a three-frame MarsChat beacon sent through
    `dv_wspr` and read back symbol for symbol;
  - `test_sstv`, extended: 2764805 frequency samples, the same count as
    the audio, 0 out of range.

  The new C test binary is added to `.gitignore`, like the others.

## Not done

- **No firmware hooks.** No page or task calls any of the new pieces, and
  FT4 is still refused on the FT8 page (`ft4_refused`). That work belongs
  to the laptop session (`firmware/`).
- **IL2P and FX.25 on air.** They need a raw-bit mode in
  `aprs::afsk::Modulator`, which stuffs and adds an FCS today. This was
  left for its own branch because it changes the APRS modem's core.
- **No new modulators** for G3RUH 9600 (needs DSP work), dPMR (no AMBE+2
  encoder), DTMF (no page would use it yet) or WEFAX's frequency output
  (low value).
- **MarsChat's two-way chat** (acknowledgements and repeats) is not
  built. Only beacons are.
- **Never checked against another program.** That includes WSJT-X or
  ft8_lib for FT4, any SSTV program, and mcHF. Nothing was checked on a
  radio or the emulator either. The FT4 cycle start of 0.5 s is still an
  assumption.
- `firmware/tools/test_tx_paths.py` and the firmware host tests were not
  run here.

## For the laptop session, then Bruce at the bench

The steps are in the order of `docs/TX_HOOKS.md` §4:

1. **WSPR hook.** `dv_wspr` exists; use `TXG_SRC_WSPR`, whose rule is
   ready.
2. **FT4 in `ft8_tx.c`.** Run it on 7.5 s cycles and lift `ft4_refused`.
3. **APRS beacon.** `dv_aprs` exists; use `TXG_SRC_BEACON`.
4. **SSTV transmit.** Wrap `sbx_sstv_tx_read_freq` as a `tx_sample` and
   add a picture picker. It also needs a source rule longer than the
   3 min TOT, because PD180 runs about 4 min.
5. **MarsChat beacon.** Do it after WSPR, and add the CW ID after the
   frames.

Each hook needs a `tx_guard` test showing it is refused while Transmit is
OFF and clamped by the ceiling.

Each is keyed for the first time only with Bruce at the bench: dummy
load, 1 %, the SDR watching deviation and spectrum.

# cloud/voicemem: voice memories (record format, IMA ADPCM, slots, WAV)

Cloud session, 2026-12-17. No radio; everything below ran on a PC.
Not merged: Bruce's local session reviews and merges. Part of the stock
parity item "voice memories". Library only: no firmware screen, no audio
path, no card code.

## What was built

- `crates/voicemem` (no_std, no allocation, no dependencies):
  - IMA ADPCM (`State::encode` / `decode`): 4 bits a sample, one
    continuous stream from predictor 0 and index 0, two samples a byte
    with the first in the high nibble (8 kHz = 4000 bytes a second, the
    same codec and rate as the firmware's instant replay).
  - A record: a 40-byte header (magic `SBVM`, version 1, codec 1, the
    radio mode number the caller gives, rate, samples, data bytes, a
    12-character name cleaned to printable ASCII, and a CRC-32 (zip's)
    over header bytes 0..35 as stored and all the data), then the data.
    `Recorder` encodes in pieces with a length limit and gives the header
    last (to write over 40 bytes of space at the file's start);
    `Player` checks the header, decodes in pieces (never more than the
    output has room for) and checks the CRC and length at the end.
  - `Slots`: 8 memories, files `VMEM1.SBV`..`VMEM8.SBV` (8.3), filled
    from each file's header (missing or bad = free), first free, length
    in ms, name.
  - `wav_header`: 44-byte 16-bit mono PCM WAV header for export.
- `crates/shackbox-ffi`: `src/voicemem_if.rs`, `include/shackbox_voicemem.h`
  (`sbx_vm_rec_*`, `sbx_vm_play_*`, `sbx_vm_slot_*`, `sbx_vm_wav_header`),
  `c/test_voicemem.c`. Integers and pointers only (abi_guard covers it);
  one recorder and one player, one task.

## Tests that ran (all pass)

- `cargo test --workspace --release` (master 4eaedcc + this branch):
  136 test binaries, 827 passed, 0 failed, 26 ignored (other crates'
  real-recording tests).
- `cargo clippy --workspace --all-targets`: no warnings.
- `cargo build --release -p shackbox-ffi --target armv7a-none-eabihf`: ok.
- `make -C crates/shackbox-ffi/c test` (Open705 clone next to the repo):
  every C test passes, `test_voicemem` included.
- `crates/voicemem` (2 unit + 9 integration tests):
  - IMA ADPCM against an independent encoder: 64 samples (a tone, a
    level step, full-scale extremes) give exactly the codes and decoded
    samples of Python's `audioop.lin2adpcm` / `adpcm2lin` (audioop-lts,
    run as a tool), and the same end state (2954, index 65).
  - CRC-32 check value ("123456789" = CBF43926), split and combined.
  - Round trips of 0, 1, 2, 3, 8001 and 40000 samples in pieces of
    1/1/2 up to 4096 samples and bytes: same output as one straight pass,
    CRC good. Speech-like audio: SNR 24.9 dB. 1 kHz at -6 dBFS: SNR
    21.7 dB, level +0.24 dB (audioop gives the same +0.242 dB: a property
    of IMA ADPCM, not of this code).
  - The length limit (4001 samples), names cleaned and cut at 12 or at a
    NUL.
  - Damage: all 12,320 single-bit flips of a 1540-byte record (header and
    data) refused; a missing last byte refused as short; magic, version,
    codec and length errors named.
  - Slots and file names; the WAV header field by field, and a whole WAV
    export read back by Python's `wave` module (1 channel, 2 bytes,
    8000 Hz, 8000 frames).
- `c/test_voicemem.c`: 2.5 s recorded in 160-sample pieces (80 bytes
  each), header written last; played back in 100-byte pieces: 20000
  samples, SNR 27.4 dB; one flipped data bit gives -5 (CRC), a cut file
  -6, a bad magic -1; slots and the WAV header.

## Not done / not tested

- Nothing on a radio: no microphone or receive audio, no card files, no
  screen (the stock-style MEMORY/VOICE page), no transmit of a memory
  (that goes through the firmware's transmit path behind the transmit
  switch, power cap, SWR trip and watchdog).
- One ADPCM stream per record: a damaged byte spoils the rest of the
  playback (the CRC says so at the end). No IMA ADPCM WAV export (PCM WAV
  only, 4 times the size).
- No real voice recordings were used (synthetic tones and speech-like
  signals only).

# Handoff: open705-modes

Started in a Claude chat on 2026-12-14 and moved here so the work can use
the real radio, toolchains and git. Read this first.

## Who and what

Bruce, W1BAW. QA lead (hardware-in-the-loop, embedded, STM32), has an
IC-705, AnyTone 878, GD-77s, an SDR and bench gear, and lives full-time in
an RV. Prefers Rust. Goal: every digital mode built into the IC-705 under
Open705, no laptop needed, with logging, POTA and APRS maps.

The master plan is the roadmap doc, "Open705 all digital modes roadmap":
https://claude.ai/artifact/8B8aNCXbikRGbrGxmFu4wJ (mode catalog, phases,
APRS maps, logging and POTA, Bluetooth keyboard, XARA, Rust plan,
licensing). It lives in Claude chat; ask Bruce to update it there when
plans change.

## Open705 facts that matter (develop branch, read 2026-12-14)

- https://github.com/va3bpf/Open705, MIT. Clone it next to this repo:
  `git clone https://github.com/va3bpf/Open705.git ../Open705`.
- ARM: Renesas RZ/A1H Cortex-A9, FreeRTOS, LVGL. SHARC DSP runs Open705's
  own program (`src/dsp`). FPGA is Icom's stock bitstream (can't change it).
- Digital modes: `struct dv_mode` in `src/modes/modes.h`. The SHARC sends
  the FM discriminator at 24 kHz (5 units a Hz), and takes back frequency at
  24 kHz, Q15 of 4000 Hz, 3 samples per 8 kHz mic sample. See
  `src/dsp/armlink.h`.
- They already have DMR, D-STAR, YSF, P25, NXDN and M17 receive and
  transmit (low power, dummy load so far). Missing: HF transmit, power
  control and ALC, CI-V, USB audio, new Bluetooth pairing.
- C build: `-mcpu=cortex-a9`, soft-float calling convention
  (`-mfloat-abi=softfp`); mode code uses NEON in the `voc` task
  (`portTASK_USES_FLOATING_POINT`).
- Bluetooth: Hosiden HRM1016 module with its own firmware, driven over
  SCIF4 with Icom's frame protocol (`src/drivers/bt.c`); no raw HCI.
- **Their contribution rules** (CONTRIBUTING.md): features agreed in an
  issue first; PRs not tested on a radio are closed; they prefer a good
  issue or a "Proposed fix" issue to an AI-generated PR; build with
  `python3 build.py` and the pinned toolchains, no new warnings; build
  changes (like adding Rust) need an issue first; never write the radio's
  flash or EEPROM; hook changes must be tested in the emulator and on a
  radio.
- Emulator: Open705 was developed partly with a QEMU IC-705 emulator; its
  SHARC tests pull a simulator from nemanjan00/ic-705 (no license; use as a
  tool only, never copy code).

## Rules for this repo

- Every mode is a `no_std`, allocation-free crate with host tests. Pure
  logic in the crate; radio glue in `open705-ffi`.
- **No float or double by value across the C interface** (the library is
  hard-float, Open705 is softfp). The `abi_guard` test enforces it.
- MIT only. No GPL code copied (Dire Wolf, fldigi, slowrx, JS8Call, WSJT-X):
  write from the specs. BI1BIF's IC-705 firmware has no open license: don't
  use it unless they relicense.
- Nothing goes on the air until it's been checked on the bench: low power,
  dummy load, deviation and spectrum.

## Where things stand

Done (phase 1 start), PC-tested only:
- `crates/aprs`: AFSK 1200 modem, HDLC, AX.25, APRS parsing (matches
  aprslib), station table. `cargo test --workspace --release` passes.
- `crates/open705-ffi`: C interface, `dv_aprs`, host C test against
  Open705's real `modes.h` (passes). Builds for `armv7a-none-eabihf`.
- `docs/OPEN705_ISSUE.md`: draft issue, not posted yet.
- `docs/INTEGRATION.md`: how to link into Open705 (not done yet).

## Next steps, in order

1. Bruce: fill in the blanks in `docs/OPEN705_ISSUE.md` and post it. Wait
   for the maintainer's answer on Rust before writing integration code.
2. Flash Open705 itself on the 705 and bench-test its existing digital
   voice at low power (needed anyway; also proves the setup).
3. Run the WA8LMF TNC test CD (track 2) through the demodulator (resample
   to 24 kHz, scale as discriminator) and compare with Dire Wolf's count.
   Improve the demod if it falls short (multiple slicers, better filter).
4. Integrate per `docs/INTEGRATION.md` on a branch of a fork; build with
   `python3 build.py`; test in the emulator, then on the radio.
5. APRS screens: station list, then the map (roadmap: APRS maps).
6. Phase 1 continued: connected-mode AX.25 (packet terminal), then the
   personal packet BBS (below).
7. Phase 2: SSB audio tap to the ARM; FT8/WSPR receive (MIT ft8_lib or a
   Rust port); logbook with ADIF and POTA.

## Packet terminal and BBS (added at the end of the chat)

- Packet terminal: AX.25 v2.0/2.2 connected mode (SABM/UA, I-frames,
  RR/RNR/REJ, T1/T3 timers, window k, retries N2), over the same AFSK
  modem and HDLC as APRS. Keyboard input from the Wi-Fi keyboard first,
  then the Bluetooth bridge.
- Personal BBS at W1BAW-1: accept connects, commands L (list), R n (read),
  S call (send), K n (kill), B (bye); messages on the SD card; "mail
  waiting" on screen; optional forwarding over Wi-Fi when online.
- FCC: a BBS answering connects unattended runs under automatic control
  (Part 97.221). Fine on 6 m and up; on HF mainly the automatic-control
  subbands listed there (with a narrow exception for replies to a
  controlled station). Read the rule, build it in as a band lock, and send
  the station ID.

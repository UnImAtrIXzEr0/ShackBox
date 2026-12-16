# SSB audio transmit on Open705: what exists, what stock does, what is missing

Written 2026-12-15 from a read of Open705's source (our worktree
`~/open705-scope`, branch `memory`, which carries upstream `develop` 4fc97be
plus our local branches), its docs (`docs/ic705/DSP.md`, `DSP_BOOT.md`,
`IO_MAP.md`), our notes, and a short read-only look at Icom's stock ARM
image. **Research only: no code was changed and the radio was not used.**
Nothing here has been tried on air.

Evidence tags, as Open705 uses them:

| Tag | Meaning |
|---|---|
| [HW] | measured on a real radio (Open705's notes, or ours where said) |
| [FW 0x...] | read in the stock E1.40 ARM main image (loaded at `0x20005000`) |
| [VM] | seen in the QEMU emulator running the stock firmware (Open705's notes) |
| [SM] | the service manual, as Open705 quotes it |
| [src] | read in Open705's source |
| [inferred] | follows from the above, not seen directly |
| [open] | not known |

## Short answer

* **Open705 already transmits SSB, but only from the microphone.** Its own
  SHARC program (`src/dsp/tx.c`) has a Weaver-method USB/LSB modulator
  (300-2700 Hz) that sends complex baseband IQ to Icom's FPGA. LSB orientation was
  fixed after a HackRF check (2026-12-12, commit 9188f11) [src]. The
  transmit audio's source is picked by a word Open705 added, `7B 00 00 ss`:
  0 the microphone, 2 and 3 the two slots of the "USB codec" ADC, which
  carries the Bluetooth headset and the PC's USB sound card [src]. The ARM
  only ever sends 0 or 2 [src: `radio.c bt_audio_words`].
* **The ARM cannot feed it audio today.** The ARM to SHARC line (DCR_PLAY)
  already carries 48 kHz sound from the ARM, but the SHARC only *plays* that
  sound, in the digital voice modes. It never transmits it [src: `main.c
  play_out`, `src_word`].
* **Many of the listed uses do not need SSB at all.** FT8, WSPR, RTTY
  (sent as true FSK), 300-baud HF packet and SSTV all have a constant
  envelope. In USB a constant-envelope tone at audio `f` is the same on air
  as a carrier at dial + `f`. Open705 already has that path:
  `radio_tx_digital` makes the SHARC use the digital modes' FM modulator in
  any mode, driven by the ARM's frequency samples (Q15 of 4000 Hz). Our
  FT8 transmitter (`app/ft8_tx.c`) already uses it in USB. It is locked and
  not bench-tested.
* **What really needs SSB audio:** VARA HF (multi-carrier, high peak to
  average), voice memories, PSK31, Feld Hell (on/off keyed), and later
  DSB/ISB.
* **Recommended:** extend Open705's own SHARC program, not the stock one
  (option A below). Steps:
  1. Add a transmit source "the ARM's sound on DCR_PLAY".
  2. Let the ARM select the PC's USB audio (source 3, which already exists).
  3. Add a digital peak limiter so the IQ stays inside the radio's linear
     range.
  4. Honour the TBW (TX bandwidth) word.

  Each change is small. The real work is the bench checks and getting the
  maintainer's agreement.
* **Biggest blocker:** HF transmit itself has never been measured on a
  radio. All of Open705's [HW] transmit results are on 145.5 and 438.5 MHz.
  The IQ orientation on HF is marked "not checked" in tx.c. Power control,
  ALC behaviour and the SWR cutoff on HF still have to be bench-tested first
  (see `docs/TX_SAFETY.md`, being written separately). For VARA from a PC,
  the PC also needs a way to key the radio. Open705 has no CI-V, no VOX, and
  nothing reads the USB serial port's RTS line.

Correction to our own notes: `docs/VARA_OPTIONS.md` says "whether the SHARC
can produce an SSB signal through Icom's stock FPGA is not known". It can.
Open705's `tx.c` does it, and the FPGA takes complex IQ (DSP.md, "Transmit
from our SHARC program"). What is missing is an audio input from the ARM or
the PC, linearity control, and HF.

---

## 1. How the stock firmware transmits SSB

### The chain

```
 mic ── IC251 codec ADC ─┐
                          ├─ SPORT3B ─┐
 PC ── USB ── TUSB2046 hub ── PCM2901 (USB sound card, analog) ── USB_MOD ─┐
 BT headset ── BT module ── BT_MOD ───────────────────────────────────────┼─ IC301 codec ADC ─ SPORT0A ─┤
                                                                           │                             │
 ARM (WLAN MOD, voice memories?) ── SSIF0 TX ── DCR_PLAY ── DAI P09 ── SPORT5B ──────────────────────────┤
                                                                                                         │
                                                         SHARC (ADSP-21478): source select, gain, COMP?,
                                                         SSB modulation, ALC?  ──  SPORT2A (DAI P03)
                                                         complex baseband IQ, 48 kHz, slot 0 I, slot 1 Q
                                                                                                         │
                                         FPGA (Icom bitstream): up-conversion ── transmit DAC (SCS_DAC)
                                                                                                         │
                       drive amp ── PA (bias from DAC 2) ── LPF relays ── antenna; drive level from DAC 1
                       ch 0 (RF POWER); analog ALC loop, read by the sub-CPU as ALCL
```

### What is known

* **Microphone:** IC251's right ADC goes to SPORT3B through stock's SRU
  routing, after 21 dB of PGA [SM, HW; DSP.md "The microphone"].
* **PC audio does not pass through the ARM.** The USB socket goes to a
  TUSB2046 hub. Port 2 is the RZ/A1H's USB0 (the ARM: serial port). Port 4
  is a PCM2901, a self-contained USB sound card with analog I/O [SM p87,
  IO_MAP.md]. Its output (USB_MOD) and the Bluetooth module's (BT_MOD) are
  the inputs of IC301's ADC, which the SHARC reads on SPORT0A [SM p81;
  `board.h`]. Which slot is which is [open]. Open705's `tx_src` comment
  guesses slot 0 Bluetooth and slot 1 PC.

  DSP.md says "the USB audio passes through the ARM, so its levels are
  probably applied there [inferred]". The hardware path above contradicts
  that. USB MOD Level is more likely applied by the SHARC or by the codec's
  gain, set by a word sent only while transmitting [inferred]. Changing it
  while receiving sent no word [VM].
* **The stock ARM streams audio to the SHARC all the time on SSIF0**
  (DCR_PLAY).
  * [FW 0x200FEF94] sets up two DMA rings:
    * SSIF0 receive (DMARS `0xE2`, from SSIFRDR `0xE820B01C`) into
      `0x20400800` / `0x20400920`;
    * SSIF0 transmit (DMARS `0xE1`, to SSIFTDR `0xE820B018`) from
      `0x20400A40` / `0x20400B60`.
  * Each half is 288 bytes: 36 frames of two 32-bit slots, 0.75 ms at
    48 kHz. SSICR is `002B0030`, the same value Open705's `play_tx.c` uses.
  * The fill routine for each transmit half (around [FW 0x200FFE7C to
    0x20100010]) does this:
    * **Slot 0:** an 8 kHz stream sent as one 16-bit sample every 6th frame,
      zeros between. It is taken from a small ring by [FW 0x200FF604].
    * **Slot 1:** depends on a state byte at `0x20380875`, set by
      [FW 0x200FFD10]. Its main caller, [FW 0x20060D3C], passes 0, 1 or 2:
      * 0: zeros;
      * 1: an 8 kHz stream, zero-stuffed the same way, multiplied by a
        gain at `0x2038087C`;
      * 2: a 48 kHz stream, 36 samples a block, multiplied by a gain picked
        from a 5-entry table by a level from [FW 0x201F6530].

  **What these streams are is [open].** The ARM must be the source of WLAN
  MOD audio (the network) and of the voice TX memories (the SD card), so
  those are the likely uses [inferred]. The net names point the same way:
  DCR_PLAY ("play") from the ARM and DCX_REC ("record") back to it. Open705's
  emulator notes saw SSIF0 switched off and on about once a second. They
  could not tell format or rate because the emulator has no real SHARC
  (DSP.md "Audio (SSIF0)").
* **The SHARC makes the modulation, and the FPGA only up-converts.**
  * Stock's SRU routes SPORT2A's data to DAI P03 [stock routing, kept by
    Open705's `board.c`].
  * Open705's program sends complex baseband IQ there through Icom's
    unmodified FPGA. It gets the same power and drain current as stock's
    program in FM (1.15 W, ID 0.62 A at RF POWER 10 %, 438.5 MHz)
    [HW, DSP.md].
  * So stock's SHARC also hands the FPGA modulated complex baseband. SSB is
    generated in the SHARC, not the FPGA [inferred, strong].
  * The transmit DAC must be powered by a SHARC SPI write (`0001` on FLAG6)
    or there is no RF at all [HW].
* **The IQ is mirrored.** A tone e^(+jωt) at +6 kHz came out 6 kHz *below*
  the carrier at 145.5 and 438.5 MHz, so Open705 sends the conjugate [HW].
  This is not checked on HF [open].
* **Linear range and ALC.** RF output follows |IQ| linearly up to about
  0.03 of full scale. Above that, the radio's ALC holds the power near the
  RF POWER setting, and the sub-CPU's ALCL reading rises [HW, 10 %, UHF].
  How RF POWER and the IQ level combine at other settings is [open].
* **The ARM words around an SSB transmission** [VM, DSP.md]:

  | Word | Meaning |
  |---|---|
  | `22 aa aa tt` | mode code: USB 00, LSB 01 |
  | low byte of `22` | TBW, three settings, defaults read as WIDE 100-2900, MID 300-2700, NAR 500-2500 Hz [inferred] |
  | `40` bits 23..20 | COMP level |
  | `58` | MIC GAIN, seen sent at PTT in FM; whether stock sends it in SSB was not recorded |
  | `00` bit 23 | TX; with the bit 10/4 steps around it |
  | `02` | group bits |

  The stock firmware also has the menu items MOD INPUT, DATA MOD,
  DATA OFF MOD, USB MOD Level, WLAN MOD Level, USB SEND/Keying, SSB TX
  Bandwidth and SSB-D TX Bandwidth (strings in the main image). How these
  reach the SHARC is [open].

### What is not known (stock)

* How stock's SHARC makes SSB: filter method, phasing or Weaver; its
  internal rate; the shape of its TX filter. Nothing in Open705's notes says,
  and I did not disassemble it.
* Where its compressor and any digital ALC sit in the chain.
* How it chooses the source (MIC, USB, BT, WLAN) and which words carry the
  DATA MOD choice.
* What it does with the DCR_PLAY slots.

**Ways to find out:**

* **Black-box (recommended):** measure stock's SSB on air with an SDR
  through an attenuator, for each TBW and with two tones from the PC. This
  also gives the baseline that Open705's SSB must match.
* **Disassemble the SHARC program.** The only SHARC disassembler and
  simulator Open705 uses is fetched from a repository with no licence
  (`tools/sharc/upstream_sim.py` fetches `nemanjan00/ic-705`). I did not use
  it. Whether to rely on it is your call. An LDR-to-raw converter of our own
  plus ADI's documented instruction set would avoid it.
* **The emulator cannot answer this.** QEMU stands in for the SHARC and only
  shows the ARM's side.

### Stock images on this machine (read-only, never to be published)

* `705E140.dat` (Icom's E1.40 update file) is in `firmware/` of every WSL
  clone, for example `/root/open705-scope/firmware/705E140.dat`.
* A decoded copy is in `/tmp/fw705/out/` in WSL. `/tmp` is volatile, and it
  is not ours to keep. It holds:
  * `main.application.bin`, the ARM main image, plus a disassembly
    `/tmp/fw705/main.s`;
  * `dsp.image.bin`, the 2 MiB DSP/FPGA flash image. The stock SHARC
    program is at `0x040008`, 144 348 bytes (DSP_BOOT.md). The FPGA
    bitstream is at `0x180008`.
* Icom's FPGA bitstream: `FPGA.BIN` on the card copies, for example
  `C:\open705\card\IC-705\FPGA.BIN`.
* The `DSPPROG.BIN` files on this machine are **Open705's own** SHARC
  builds, not stock's.

I only read the ARM image's SSIF0 code, for the facts above. Nothing was
copied, and no calibration or serial data was looked at.

---

## 2. What Open705 has today on the transmit side

### The SHARC program (`src/dsp`)

* **Main loop** (`main.c`): one 48 kHz frame at a time. While transmitting,
  it calls `tx_frame(transmitting, mode, src_word() * src_gain(), &i, &q)`
  and writes IQ to `buf_x` (SPORT2A).
* **The source** is `src_word()`:
  * `tx_src` 0: the microphone (`buf_m` slot 1);
  * 2 and 3: `buf_u` slot 0 and 1 (IC301: Bluetooth and the PC).

  `tx_src = w & 3`, so there is no room for a fourth source without
  widening the field. The level is `src_gain()`: MIC GAIN (the `58` word),
  times the `76` word's gain for sources 2 and 3.
* **`tx.c`**, after a 40 Hz DC high-pass and `MIC_GAIN` = 10, which is
  "a guess, not yet set by ear":
  * **FM, FM-N:** pre-emphasis, clipper, 3 kHz low-pass, 5 / 2.5 kHz
    deviation, level 0.25.
  * **AM:** carrier plus audio, peak 0.03.
  * **USB, LSB:** Weaver. The audio is shifted down by 1500 Hz, each of I and
    Q is low-passed at 1200 Hz (8th-order elliptic, 0.5 dB ripple, 80 dB
    from 1.31 × cut-off: `filt.h`), then shifted up by 1500 Hz. That gives
    300-2700 Hz. LSB is the conjugate. Peak level `2 * PEAK` with
    `PEAK = 0.03`.

    The opposite sideband of audio above about 40 Hz lands at least 1.57 kHz
    off the 1.5 kHz centre, so it should be about 80 dB down. That is
    computed from the filter, not measured [inferred].

    **Fixed passband** (TBW ignored). **No limiter or ALC:** audio above full
    scale drives |IQ| past 0.03 into the radio's analog ALC.
  * **CW, RTTY:** a carrier at 0.25. RTTY is the mark only, no keying.
  * **Digital voice modes, or any mode forced by `74`:** the ARM's frequency
    samples (`link_tx()`), phase-integrated, at 0.25.
  * **All modes:** 5 ms raised-cosine ramps.
  * **Test words:**
    * `7E 01 LLLL`: a tone, frequency set by `7D`;
    * `7E 02 LLLL`: two tones, 700 + 1900 Hz, the IMD test signal;
    * `7E 03 LLLL`: a tone straight into the IQ, for a passband sweep;
    * `75 00 00 01`: loopback. The transmitter's IQ goes into its own
      receiver and nothing goes to the FPGA.
    * `7C 01 0001`: streams the selected transmit source to the ARM, a
      sample a frame, for `scope dv`.
* **ARM to SHARC sound** (`main.c play_take`, `armlink.c`): DCR_PLAY words
  carry a 16-bit sample in bits 31..16 and a tag in bits 15..8:
  * tag 1: sound at 48 kHz;
  * tag 2: a transmitter frequency sample every k frames.

  Tag-1 sound is only *played* (`play_out`), and only in the digital voice
  modes. The ring is read in step with the input, about 4.8 ms round trip
  [HW]. Both ends run on the FPGA's BCLK/FRM, so the ARM's stream cannot
  drift against the SHARC's clock [DSP.md].

### The ARM side

* `drivers/play_tx.h`:
  * `play_audio_start()` and `play_audio_put(int16_t *, n)`: 48 kHz sound,
    about 20 ms ahead;
  * `play_tx_put(s, n, step)`: frequency samples.
* `drivers/radio.c`:
  * `tx_on()` handles HF (band ≤ 18: LPF relay pulses, the `40`-bit
    frame) and V/UHF.
  * `radio_tx_digital` sends `73020602` and `74000024`: the digital modes'
    rates, then M17's FM modulator forced in the current mode. That is how
    FT8 goes out in USB.
  * PTT is the microphone's (P5_5) or the headset's. A PTT transmission
    lasts at most 3 minutes, a console one at most 30 s.
  * `dsp_reload(0)` / `radio_want_dsp_flash`: boot **stock's** SHARC from
    the image flash, used as a fallback and reference. With it, Open705's
    ARM sends stock's start-up words and stock's longer waits.
* `app/ft8_tx.c`: FT8 transmit through the frequency path in USB. Locked
  until `ft8 unlock`, not bench-tested.
* `drivers/usb.c`: one CDC-ACM serial port (the console). The host's
  SET_CONTROL_LINE_STATE is stored, but RTS is not used for anything.
  There is no CI-V, and VOX is a stub (`key_vox` returns `no_transmit()`).

### So, can the ARM feed audio that goes out as SSB today?

* **With Open705's SHARC: no.** Its SSB modulator takes only microphone or
  IC301 audio, and the ARM never selects IC301 slot 3 (the PC). The PC's
  USB sound card *might* already work with a one-word change (`7B 00 00 03`,
  or `02`, depending on the slot). That is untested.
* **With stock's SHARC (`dsp_reload(0)`): not in any known way.** Stock's
  SHARC presumably reads the DCR_PLAY slots described above. But Open705's
  ARM sends its own tagged format, not stock's. The word that makes stock's
  program transmit an ARM stream (WLAN MOD or voice memory) is unknown. And
  while stock's program runs, all of Open705's SHARC features are gone
  (digital modes, scope, remote audio). Stock's SSB *from the microphone*
  should work under the stock SHARC if the ARM sends stock's SSB words. I
  found no record of that being tried.
* **Constant-envelope modes in USB: yes, already, through the frequency
  path.** This is not SSB but gives the same signal on air.

---

## 3. Options

### Option 0: constant-envelope modes on the frequency path (no SSB needed)

**What it covers:**

* FT8 (done, locked).
* WSPR on HF.
* RTTY: the `rtty` crate already outputs frequency. On air this is true
  FSK, cleaner than AFSK through SSB.
* 300-baud HF packet.
* SSTV Martin M1/M2. The picture is one tone sweeping 1100-2300 Hz, so its
  frequency can be sent directly.

**What must change:**

* ARM / Rust only. No SHARC change and no new link words.
* Each mode needs a frequency-output entry point. FT8, WSPR and RTTY have
  one. SSTV and AFSK-1200 need one: emit instantaneous frequency (Q15 of
  4000 Hz at 24 kHz, 3 per call) instead of audio samples.
* The screens key through `radio_tx_digital` as `ft8_tx.c` does.

**Limits:**

* Full scale is ±4000 Hz from the dial. That is enough for 300-2700 Hz
  offsets.
* These modes run the transmitter at a constant 0.25 level, so the ALC
  holds full RF POWER for the whole transmission: up to about 2 minutes for
  SSTV and WSPR. That needs the duty-cycle and thermal checks in
  TX_SAFETY.md.

**Effort and risk:**

* Effort: small (days per mode).
* Risk: low on the SHARC side, because the code path is the one used for
  M17 and FT8.
* HF orientation must be checked once (does +f go above the dial on HF?).
  The `74` word's bit 8 (`dv_sign`) can flip it if not.

**Testing:**

* Emulator: the ARM words (`73`, `74`, `00` TX) and timing, by tracing
  RSPI3. Host tests: the modulators in open705-modes.
* Radio: frequency accuracy, spectrum and power into a dummy load.

**Issue needed:** an issue per mode family ("HF data modes over the
frequency path"). FT8 transmit has not been offered upstream yet either.

### Option A (recommended): ARM and PC audio into Open705's own SSB modulator

**SHARC changes (`src/dsp`):**

1. **New sources in `7B`.** Widen it to `tx_src = w & 7`, with **4 = the
   ARM's sound**: `play_dbg[1]`, the tag-1 sample `play_take()` already
   keeps for the frame. Keep 0, 2 and 3 as they are. The ARM sends sound
   with `play_audio_put()`, already written for the vocoders. In SSB the
   SHARC does not play tag-1 sound (`play_out` only does in the digital
   voice modes), so nothing reaches the speaker unless a monitor is added
   on purpose.
2. **A fixed gain for data sources.** For sources 3 and 4, do not apply the
   microphone's `MIC_GAIN` × 10 guess. Use a level word instead. That could
   be a new one (`76`'s pattern: `7x 00 gg gg`) or `76` generalised. The
   ARM or the PC then sets the drive exactly: "USB MOD Level" / "data
   level".
3. **A peak limiter / digital ALC after the Weaver stage.** Measure |z|.
   With fast attack and slow release, scale so that |z| stays at or below a
   ceiling that is a parameter. Start at `PEAK` = 0.03 and set it from the
   bench (step 4.6). This keeps the signal inside the linear range rather
   than leaning on the radio's analog ALC. That matters for VARA, whose
   peak-to-average ratio is about 9 dB. Report the gain reduction in a
   debug or status word so the ARM can show an ALC meter. Cost: a few
   multiplies per frame, against the budget of 5120 cycles per frame.
4. **Honour TBW.** Set `fa = (lo + hi) / 2` and the low-pass at
   `(hi - lo) / 2` from the `22` word's low byte, as `ssb.c` already does
   for receive. Read the stock defaults (100-2900, 300-2700, 500-2500) from
   the stock menu first. The same parameter serves a separate "SSB-D"
   bandwidth.
5. **Underrun handling for source 4.** If the ARM's stream stops mid-TX
   (`play_dbg[2]` stops counting), fade to zero over the ramp rather than
   emitting zeros abruptly. The ARM should also drop PTT.

**ARM changes:**

* A small TX-audio API: `tx_audio_start(rate)`, `tx_audio_put()` and
  `tx_audio_stop()`. Rates other than 48 kHz are resampled on the ARM, so
  SSTV, PSK, Hell and voice memories can give 8, 12 or 24 kHz.
* Send `7B 00 00 04` (or `03`) at PTT for a data transmission, and `0` or
  `2` after. `bt_audio_words()` and `ptt_src` are where that choice lives
  today.
* A setting like stock's DATA MOD, deciding which source a data
  transmission uses.

**For VARA from a PC:**

* PTT from the PC. Simplest: the CDC port's RTS through
  SET_CONTROL_LINE_STATE ("USB SEND"), behind a setting and with a timeout.
  A minimal CI-V subset (TX on/off, frequency, mode) is more work but lets
  VARA and Winlink Express use their standard Icom settings.
* Selecting source 3, and a USB MOD level.

**For voice memories:** a way to record the microphone to the card. `7C`
streams the transmit source to the ARM a sample a frame, but only as a
debug word, so it needs a proper word.

**Effort:**

* SHARC: about 100-200 lines.
* ARM: about 200-400 lines plus screens and settings.
* VARA PTT / CI-V: separate, medium.
* Each SHARC piece can be its own PR, per CONTRIBUTING's "one change per
  pull request".

**Risk:** medium.

* Every SHARC change can break transmit in all modes. Keep `tx_frame` the
  same for sources 0 and 2.
* Without the limiter, ARM bugs (full-scale noise, DC, gaps) go straight to
  RF. So the limiter, the ramps and the fade on underrun come first, and
  the ARM feature second.

**Testing without RF:**

* **Host test (new):** compile `tx.c`, `filt.c` and `fmath.c` on the PC
  (they are plain C) and feed them tones. Check:
  * opposite sideband and carrier with an FFT;
  * TBW edges;
  * the limiter: overshoot at most 0.5 dB, no splatter from its gain changes;
  * the ramps.

  `src/tests` has no dsp tests today, so this would be a welcome addition
  (CONTRIBUTING: "welcome in addition, never instead").
* **Emulator (QEMU):** only the ARM side. It checks that the right words go
  out in the right order: `7B`, the level word, `00` TX. It also checks PTT
  from RTS, timeouts, and the screens (RZA1H_DEBUG=rspi trace,
  `tools/emu_test.py` scenarios). The emulator has no real SHARC, so it
  cannot test the modulator.
* **Radio, no RF:**
  * `7C` probe plus `scope dv`: does the PC's (or the ARM's) audio reach
    the chosen source, at what level, and in which IC301 slot?
  * `75` loopback: Open705's SSB receiver demodulates its own transmitter,
    with no FPGA output.

**Testing with RF:** section 4.

**Issue needed:** yes, a feature issue first. Point out that their own slot
plan (DSP.md, "Slot plan for the digital modes on the ARM") already lists
DCR_PLAY slot 0 as "transmit audio from the ARM (remote microphone, or a
digital mode's modulator output)". So this is their direction, not a new
architecture. It also gives the web page a remote microphone. The
maintainer has to agree on:

* the word numbers (`7B` values and the level word);
* the limiter ceiling;
* whether TBW belongs in the same PR.

Pull requests are only accepted after a test on a radio. DSP changes are
reviewed with their radio tests.

### Option B: stock SHARC program plus a stock-format DCR_PLAY stream

**What must change:**

* Reverse-engineer what stock's ARM puts on SSIF0: the slot formats found
  above, and *which* state or word makes stock's SHARC transmit them.
* Make Open705's `play_tx.c` produce that format while stock's program is
  loaded.
* Send stock's full SSB TX word sequence (`22`, `40`, `58`, `00`, the TBW
  byte), and probably words for the DATA MOD/WLAN source that nobody has
  decoded.

**Effort:** large and open-ended. It needs SHARC disassembly (tooling
licence issue, see section 1) or many emulator traces of stock with Wi-Fi
remote or voice-memory playback, which the emulator may not support.

**Risk:**

* While stock's SHARC runs, Open705 loses its own scope, digital modes and
  remote audio.
* Open705's direction is its own SHARC program, so the maintainer is
  unlikely to want it.
* Behaviour depends on undocumented stock internals.

**Testing:** emulator for the ARM words only; the rest on the radio.

**Use it for:** a reference only. Boot the radio without the card (stock
firmware) and measure stock's SSB as the baseline in section 4. That needs
no code at all.

### Option C: the ARM sends complex IQ, the SHARC passes it through

**What must change:**

* SHARC: a source mode where DCR_PLAY's two slots are I and Q at 48 kHz,
  copied to `buf_x`.
* Safety on the SHARC:
  * a ±3 kHz complex low-pass so nothing out of channel leaves;
  * the same limiter as option A;
  * the ramps.
* ARM: every modulator, including SSB, written on the ARM (NEON is
  available). Today's play format puts the same word in both slots, so
  `play_tx.c` would need a two-slot mode.

**What it gives:** any modulation without touching the SHARC again: PSK31,
VARA-like OFDM, DSB, ISB (the "ideas list" in CLAUDE.md).

**Effort:**

* SHARC small.
* ARM medium: Weaver on the ARM is a few dozen lines, but every mode now
  owns its own spectrum.

**Risk:** higher than A. It conflicts with the maintainer's slot plan,
which keeps slot 1 for "digital modes' symbols / control".

**Testing:** as A.

**When:** propose it later, after A is merged and measured.

### Summary

| | Needs SHARC change | Covers | Effort | Risk | Upstream fit |
|---|---|---|---|---|---|
| 0 | no | FT8, WSPR, RTTY-FSK, SSTV, HF packet | small | low | good (path exists) |
| **A** | small | VARA (PC and later on-radio), voice memories, PSK31, Hell, remote mic | medium | medium | good (their slot plan) |
| B | none (stock), big RE | as A, with stock's DSP | large | high | poor |
| C | small | anything, including DSB/ISB | medium | higher | needs discussion |

**Suggested order:**

1. HF transmit bench basics (TX_SAFETY.md).
2. Option 0 for the modes that need no SSB.
3. Option A's limiter and TBW: improves microphone SSB too, and is easy to
   justify upstream.
4. Option A's sources 3 (PC) and 4 (ARM).
5. VARA PTT / CI-V.
6. Option C, if ISB or DSB is ever wanted.

---

## 4. Bench checks before anything goes on air

Do all of this into a dummy load at low power (RF POWER 10 % or less) with
an attenuator to an SDR (Open705 used a HackRF). The SWR cutoff, power
limits and duty cycle checks from **`docs/TX_SAFETY.md`** (being written
separately) apply to every step. Record each result with the band, RF POWER,
source and level.

### Before RF

1. Host test of the modulator (option A). Single tones at 300, 1000 and
   2500 Hz:
   * opposite sideband at least 60 dB down (the filter predicts about 80);
   * no carrier (zero IQ for zero audio);
   * TBW edges where the word says;
   * limiter overshoot under 0.5 dB.
2. Loopback (`75`) and probe (`7C`) on the radio: the source, slot and
   level are right.

### On the dummy load, per band

Do at least one low, one middle and one high HF band, then 6 m, 2 m and
70 cm.

1. **HF basics first.** The right LPF is switched in (harmonics at least
   43 dB below the fundamental: the 97.307 figure, see `PART97.md`).
   Relays return to receive afterwards. FORL, REFL and IDL are plausible.
2. **Orientation.** USB with a 1 kHz tone (`7E 01`, `7D 0003E8`) must be at
   dial + 1 kHz; LSB at dial - 1 kHz. Do the same for the frequency path
   (FT8 tone at dial + offset). If HF is reversed, fix it once in
   `tx.c` / `dv_sign`.
3. **Carrier suppression.** Audio silent (source selected, PTT on), then
   the 1 kHz tone at full drive. Carrier at least 50 dB below PEP. Icom's
   published figure for the IC-705, as I recall it, is "more than 50 dB";
   check the manual. Measure stock the same way.
4. **Opposite-sideband suppression.** Tones at 300, 1000 and 2500 Hz:
   unwanted sideband at least 50 dB down (stock's spec, as recalled; check).
   Also the image around the Weaver centre (1500 Hz) and DC leaks.
5. **Passband.** `7E 03` sweep or a tone sweep. The -6 dB edges should
   match TBW, with a flat top (the elliptic filter's ripple is 0.5 dB).
6. **Two-tone IMD and the linear limit.** `7E 02` (700 + 1900 Hz).
   * Step the level from well below to above the point where ALCL starts to
     rise. Note PEP, IM3 and IM5 at each step.
   * Find the IQ level where IM3 is about -30 dBc. That sets the limiter's
     ceiling. Repeat at 10, 50 and 100 % RF POWER (the linear range was only
     measured at 10 %, UHF).
   * Compare with stock's two-tone from the PC at the same power.
7. **ALC.** With the ARM source playing speech, then a VARA-like
   high-crest signal (noise or multitone, about 9 dB peak to average):
   * the limiter's gain reduction behaves (no pumping splatter);
   * the radio's ALCL stays in its normal zone;
   * average power is sensible.
8. **Power at the dummy load.** Average and PEP against RF POWER, on a
   power meter that reads PEP, or from the SDR with a calibrated
   attenuator. Compare with stock at the same settings.
9. **Transients and failure cases:**
   * key up and down (5 ms ramps): no clicks either side;
   * ARM stream stopped mid-transmission: fade, then unkey;
   * PC audio unplugged;
   * USB RTS held (timeout ends it);
   * PTT released during a fade.
10. **Duty cycle.** SSTV about 2 minutes, WSPR about 110 s, VARA long ARQ
    sessions. Watch IDL, temperature and power droop. Check the time limits
    in TX_SAFETY.md.
11. **For VARA:** RX/TX turnaround time (PTT to RF, RF off to receive audio
    back) against VARA's needs. Receive audio not squelched (SQL 0, see
    CLAUDE.md).
12. **Then, and only then,** a short on-air test at low power on a clear
    frequency, monitored on a second receiver or WebSDR.

---

## Pointers

* SHARC transmit: `src/dsp/tx.c`, `tx.h`, `main.c` (`src_word`,
  `src_gain`, `command` words `7B`/`74`/`75`/`76`/`7C`/`7E`/`7D`,
  `play_take`, `play_out`), `armlink.h`/`.c`, `filt.h`, `ssb.c` (the
  receive Weaver, already TBW-aware), `board.h` (buffers).
* ARM: `src/drivers/radio.c` (`dsp_words`, `bt_audio_words`, `mic_word`,
  `tx_on`, `radio_tx_digital`, `dsp_reload`), `src/drivers/play_tx.h`,
  `src/drivers/usb.c`, `src/app/ft8_tx.c`.
* Open705 docs: `docs/ic705/DSP.md` ("Transmit from our SHARC program",
  "Links between the ARM and the SHARC", "Slot plan", "Audio (SSIF0)",
  "NB and NR levels, TBW, COMP"), `docs/ic705/IO_MAP.md` (USB socket),
  `CONTRIBUTING.md` (sections 1-5).
* Ours: `CLAUDE.md`, `docs/VARA_OPTIONS.md` (its "is SSB possible" line
  needs the correction above), `docs/INTEGRATION.md` (SSTV, Hell and RTTY
  rows say "needs an audio transmit path": SSTV and RTTY can use option 0
  instead), `docs/PART97.md`, `docs/TX_SAFETY.md` (when written).

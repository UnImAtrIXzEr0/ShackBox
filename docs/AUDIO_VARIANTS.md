# IC-705 audio hardware variants and Open705

Do IC-705s from different production runs use different audio codecs or
audio wiring? And does Open705 (upstream, and our `codec-ak4951` fix)
handle all of them?

Status: research only. No code was changed and no radio was touched to
write this. Evidence tags: **[code]** read in the Open705 sources, **[HW]**
seen on a radio (as recorded in commit messages and comments), **[Icom]**
published by Icom, **[inferred]** a conclusion drawn from the others and
not confirmed.

## Short answer

- There are at least **two audio-codec builds**. Each of the SHARC's two
  codecs (the speaker/microphone codec IC251 and the USB/Bluetooth codec
  IC301) is either an **AKM AK4951** at I2C address 0x12 or a
  **TLV320AIC310x-like codec** at 0x18. The stock SHARC program has a
  set-up for both and picks one per codec from the FLAG11 and FLAG12 pins
  read at start-up [code: commit 30e5343, from the stock program's
  disassembly].
- **Icom has said in public that a hardware change exists**, without naming
  it. Its firmware pages say that radios with serial numbers from
  32001001 (IC-705 #32), 33001001 (#33), 36001001 (IC-705-T #36) and
  37001001 (#37) "cannot revert to firmware version 1.24 or earlier", and
  that "if you revert to firmware version 1.24 or earlier, the audio will
  not be correctly output" [Icom: [1.32 page](https://icomamerica.com/support/firmware_driver/3343),
  [1.40 page](https://icomamerica.com/support/firmware_driver/4478)].
  Firmware 1.26 came out on 9 July 2021 [Icom: same pages], about nine
  months after the fire at AKM's Nobeoka plant (20 October 2020), which
  stopped AKM's audio converter production for months
  ([Production Expert](https://www.production-expert.com/production-expert-1/2020/10/29/akm-factory-fire-could-affect-supply-of-a-to-d-and-d-to-a-convertors-for-12-months),
  [SiliconExpert](https://www.siliconexpert.com/blogs/akm-factory-fire-delays-expected/),
  [Audioholics](https://audioholics.com/news/fire-destroys-akm-audio-chip-factory)).
- Probable mapping **[inferred, not confirmed]**: the first versions
  (serials beginning 1x, for example USA #12 and EUR #13 in the service
  manual's version table) have the **AK4951s** that the October 2020
  service manual's schematic shows. The later versions (#32, #33, #36,
  #37, serials beginning 3x) have the **0x18 codecs**, and stock firmware
  older than 1.26 had no set-up for those codecs, so audio was wrong on
  older firmware.
- **Upstream Open705 handles only the 0x18 build.** It always writes
  address 0x18 [code: upstream `src/dsp/board.c`]. On an AK4951 radio it
  gives no receive audio at all: the speaker is silent and the USB sound
  card carries digital silence [HW].
- **Our `codec-ak4951` fix (30e5343) handles both builds** for receive
  audio to the speaker and to USB, and for any mix of the two codecs. It
  has been tried only on the AK4951 build, with both codecs AK4951 [HW].
  The 0x18 path is unchanged from upstream but has not been tried again
  since the change. Several AK4951 paths have not been tried at all: the
  microphone level, Bluetooth, PC-to-radio USB audio and headphones (see
  "Gaps").
- **Top recommendation:** merge `codec-ak4951` into every branch that
  builds a DSPPROG.BIN, then send it upstream. The `memory` and scope
  trees still have upstream's 0x18-only `board.c`. After that, stop
  relying on the FLAG pins alone: also check which address answers on
  I2C, as described in "Recommended detection".

## 1. Audio hardware as Open705 sees it [code]

From upstream `src/dsp/board.c`, `board.h`, `docs/ic705/DSP.md`,
`docs/ic705/IO_MAP.md`, and our `src/dsp/main.c` and `drivers/bt.c`,
`drivers/radio.c`:

| Path | Hardware | How Open705 drives it | Variant risk |
|---|---|---|---|
| Speaker | IC251 DAC, left slot, from SHARC SPORT2B (DAI P13). The speaker amplifier is enabled by FLAG13 | `board.c` set-up table; its output configuration is stock's for "02 word bits 9..8 = 1"; `board_running()` raises FLAG13 | Codec kind (0x18 or 0x12). The other output configurations stock has for bits 9..8 are not implemented |
| Microphone (front mic and MIC jack) | IC251 ADC, right slot only, to SPORT3B (DAI P19, DAR_MIC1). MICPTT on ARM P5_5 | 0x18 set-up: 21 dB PGA (`tx.c` assumes this). AK set-up: stock's 0x1276DB values | Gain and input selection differ by codec. The AK mic level has not been measured |
| USB sound card, radio to PC | IC301 DAC, right slot, from SPORT1A (DAI P12), analog into IC1191 **PCM2901** (USB port 4 of a TUSB2046 hub) | `board.c` USB codec table | Codec kind. The PCM2901 is a self-contained USB codec with nothing to program, so a substitute there would be transparent to firmware [inferred] |
| USB sound card, PC to radio (USB MOD) | PCM2901 DAC to IC301 ADC to SPORT0A (DAI P11, DAR_MIC2) | Both slots read into `buf_u` | Codec kind. Not tried on AK4951 |
| Bluetooth audio (HRM1016, IC1131) | BT_AF from IC301's **left** slot; BT_MOD into IC301's ADC (`main.c`: "the USB codec's left slot, its BT_AF output [inferred]") | 77 word bit 1, `bt_af_gain` | Codec kind. The AK USB set-up enables stereo line out (power management 2 = 03), so this should work [inferred]. Not tried |
| Headphones (3.5 mm) | Not named in Open705. The sub-CPU has a pin named EXTSPK (PC14) [IO_MAP.md] | Nothing reads it. Phones and external speaker switching is presumably done in the jack or by the sub-CPU | Unknown for both builds |
| Codec resets | FLAG12 (IC301), FLAG11 (IC251). **These same pins, read as inputs at start-up, tell which kind each codec is** | `codec_kinds()` in our fix | Discussed below |
| Codec clocks | MCLK from the FPGA, with BCLK and FRM shared with the ARM's SSIF, the C5517 and the FPGA | Stock's SRU routing, unchanged | None seen |

Where a variant is detected, or could be:

1. **FLAG11 and FLAG12** read high mean an AK4951, read low the 0x18
   codec. The stock program reads them with SYSCTL bits 22..21 set and bit
   20 clear, after a pause, before the pins become the reset outputs. Our
   `codec_kinds()` does the same. DB000025 reports the result (bit 0: the
   USB codec is an AK4951; bit 1: the speaker codec is) [code].
2. Upstream detects nothing. It writes 0x18 to both codecs.
3. Nothing in Open705 reads a version code, a serial number or EEPROM to
   tell the builds apart. Nothing probes I2C.
4. The ARM side (`drivers/usb.c`, `bt.c`, `radio.c`) has no codec-kind
   logic and needs none: the codecs belong to the SHARC [code].

### What our fix does (30e5343)

- `codec_kinds()` runs in `board_start()` before FLAG11 and FLAG12 become
  outputs, and fills `codec_ak` [code].
- The set-up table gains `T_IF` sections, so the USB codec and the speaker
  codec each run either the 0x18 writes (unchanged) or stock's AK4951
  writes at 0x12. The AK4951 values come from the stock functions 0x127890
  (USB codec), 0x1276DB and 0x127AA8 (speaker codec plus its speaker
  outputs), run in the simulator with the pins high [code].
- Result on the AK4951 radio: DB000025 = 3, no TWI time-outs, speaker
  audio, and USB audio at -15 to -29 dBFS [HW, commit message].

## 2. Public evidence: builds, serial ranges and regions

| Build | Evidence | Codec (per codec) | Confidence |
|---|---|---|---|
| Early production, version codes #12 (USA) and #13 (EUR) per the service manual's version table; serials begin with the version code (for example 12xxxxxx) | Service manual S-15707X (October 2020) schematic: IC251 and IC301 drawn as AK4951 (upstream DSP.md, citing [SM]). Version table seen only in a garbled online copy ([manualmachine](https://manualmachine.com/icom/ic705/24279645-service-manual), which refused automated reads). An ARRL test unit was in the 12xxxxxx range ([ARRL review PDF](https://www.arrl.org/files/file/ProductReviewsForDeb/2021/0221.pdf)) | AK4951 at 0x12, FLAG pins high | Schematic: confirmed. That all 1x units have AK4951: inferred |
| Later versions #32, #33, #37 (IC-705) and #36 (IC-705-T); serials from x2001001 | Icom: these serials must not go below firmware 1.24 because the audio would not be "correctly output" ([1.32](https://icomamerica.com/support/firmware_driver/3343), [1.40](https://icomamerica.com/support/firmware_driver/4478)). Firmware 1.26, the first that allows it, dated 9 July 2021 | Probably the 0x18 codec (TLV320AIC310x-like register use: page 0 registers 0x07, 0x25, 0x2B/0x2C DAC volume, 0x33/0x3A/0x41 output levels, 0x47/0x48) | A hardware change affecting audio: confirmed by Icom. That it is the codec: strongly inferred (the stock DSP's second set-up plus the timing). Exact part number: not confirmed |
| Mixed boards (one AK4951, one 0x18) | The stock program chooses per codec | Either | Possible by design. Nobody has reported one |
| Regional versions (EUR, -T, others) | Region shows up as the version code. Nothing suggests different audio wiring by region. The IC-705E user in [upstream #14](https://github.com/va3bpf/Open705/issues/14) ran upstream Open705 v0.2.0 and reported TX results with no audio complaint, which is weak evidence of a 0x18 board (version not stated) | Follows the production run, not the region [inferred] | Unconfirmed |

Searched without result: an Icom service bulletin or a manual addendum
for the IC-705 (none found; Icom has published addenda for other models,
such as the [IC-9700](https://www.manualslib.com/manual/2960554/Icom-Ic-9700.html));
forum or groups.io posts naming the substitute part; FCC internal photos.
The FCC ID is AFJ407500, but fccid.io lists its internal photos as
[metadata only](https://fccid.io/AFJ407500/Test-Setup-Photos/Test-Setup-Photos-4845835).
SWLing mentions a [Japanese video](https://swling.com/blog/tag/icom-ic-705-internals)
of the IC-705's boards. It was not watched for codec markings. Two other
changes may also have come with the #3x versions, and nothing was found
on either: an MCU substitution, or a different USB codec than the PCM2901.

How the radio's owner can place a radio without publishing anything:
look at whether the serial on the label begins with 1 or 3 (the version
code), and compare that with what DB000025 reports. One AK4951 radio with
a 1x serial, plus one 0x18 radio with a 3x serial, would turn the
inferred mapping into a confirmed one. Keep the serial itself private.

## 3. Upstream Open705 issues

Read through the GitHub API with `gh`, which worked; GitHub did not block
it. The repository has three issues in total, and Discussions are
disabled (HTTP 410).

- [#13](https://github.com/va3bpf/Open705/issues/13): IC-705E updater
  "Illegal Data". The cause was a faulty SD card. No audio content.
- [#14](https://github.com/va3bpf/Open705/issues/14): IC-705E TX feedback
  (MICPTT `PIBC(5)`, RF POWER). The PTT fix shows that hardware can
  differ from the authors' radio in ways the emulator hides. No audio
  complaint.
- #15: an enhancement request, not about audio.

No issue mentions "no audio", a codec, the AK4951 or board variants.
Upstream's own `board.c` comment says the authors' radio reads both pins
low and that "the schematic shows AK4951s". So upstream knew about the
second set-up but had no AK4951 radio to test on. Our AK4951 report
would be the first, and the draft issue in the memory notes covers it.

## 4. Gaps and recommendations

### Variants not handled

| Case | Upstream | Our fix |
|---|---|---|
| AK4951 radio (early production, inferred) | **No RX audio** (speaker and USB) | Handled [HW] |
| 0x18 radio (later production, inferred) | Handled [HW, upstream's radio] | Handled by the unchanged path. Not tried again after the change |
| Mixed codecs | Fails on the AK4951 side | Handled by design. Not tried |
| A FLAG pin read wrong (timing, SYSCTL, pull-up tolerance) | n/a | Wrong set-up, silent audio, no error report |
| A third codec (a future substitute) | Silent | Silent. Both pins would just read high or low |
| AK4951 microphone level and input path | n/a | Untried. `tx.c`'s gain assumes the 0x18 codec's 21 dB PGA |
| AK4951 Bluetooth (left slot) and PC-to-radio USB | n/a | Untried |
| Stock's output set-ups for other 02-word bits 9..8 values (perhaps phones or external speaker) | Not implemented for either codec | Not implemented for either codec |
| Branches other than `codec-ak4951` | — | The `memory` and scope trees' `board.c` still lack `codec_kinds()`. A DSPPROG.BIN built from them brings the no-audio bug back on this radio |

### Recommended detection

Keep the FLAG-pin read, because it is what stock does, and check it on
the bus:

1. Release each codec from reset as now, then **probe both addresses**.
   Write a harmless register at 0x12 (for the AK4951, power management 1
   = 0x00, which is its reset state) and at 0x18 (for the AIC, page select
   register 0x00 = 0x00). Note which one ACKs. Only the codec that is
   fitted should ACK its address. Both codecs sit behind the same TWI,
   routed to one at a time, so probe after each routing step.
2. **Clear TWIMSTAT's sticky bits before each probe.** `board_codec()`
   clears TWIIRPTL but never TWIMSTAT. The `twi_last` value seen with
   either set-up (00700144) has TWIIRPTL bit 5 (MERR) and, if the
   ADSP-214xx layout matches Blackfin's, TWIMSTAT bit 2 (ANAK) set. That
   would explain why it was "not a sign of which is right": the error
   bits were stale, not fresh [inferred from the HRM bit layout; check it
   against the ADSP-214xx HRM].
3. Decide: if the probe and the pin agree, use them. If only one address
   ACKs, trust the ACK and flag the disagreement in DB000025 (for example
   bit 2: pin and probe disagree). If neither ACKs, report it (bit 3) and
   fall back to the pin, as stock does.
4. Optionally confirm with a read-back: write a register and read it
   back. This needs TWI receive code, which Open705 does not have yet.
   Neither part has a dedicated ID register that we know of.
5. Expose the result in the UI or the web page, for example "Codec: USB
   AK4951 / SPK AK4951", so that bug reports carry it.

### Tests on a radio, receive only (no transmission)

| Test | How | Pass |
|---|---|---|
| Detection | Send the DB000025 and DB000022 queries after boot | 0x10003 on AK4951 radios, 0x10000 on 0x18 radios; TWI time-outs 0 |
| Probe (once built) | The new DB bits; compare with the pins | Pin and probe agree; the other address NAKs |
| Speaker | Receive NOAA weather or a broadcast station, and turn AF | Audio that follows AF, with no change at 0 dB |
| USB, radio to PC | Record "USB Audio CODEC" at 48 kHz | Roughly -15 to -30 dBFS on a strong signal (as on the AK radio), not -97 dBFS |
| USB, PC to radio | Play a tone from the PC with the radio in receive. Watch `buf_u` through the scope/link tap (DB words or a debug tag), not RF | Tone level present in both slots |
| Microphone | Use Open705's receive-time MIC GAIN loopback (`radio.c`: "MIC GAIN while receiving too") and the scope link's MIC tag (`SCOPE_TAG_MIC`). Speak or whistle into the front mic, then the MIC-jack mic | Level within a few dB of the 0x18 radio's for the same MIC GAIN; DC offset small |
| Bluetooth | Pair a headset; set 77 word = 2 (headset) and 3 (both) | Audio in the headset; headset mic seen on the link tap (no PTT) |
| Headphones | Plug phones in and out while receiving | The speaker mutes with phones in, and the phones play. Compare with stock |
| Stock comparison | Boot stock 1.40 from a card with the same settings (stock reads the same pins) | Same levels |

None of these tests keys the transmitter. Keep PTT and the MIC-jack PTT
untouched, and use a dummy load anyway in case something triggers PTT.

### Priority order

1. Merge `codec-ak4951` into `memory` and the other branches that ship a
   DSPPROG.BIN, then post the upstream issue (the draft is in the memory
   notes) with the commit as a proposed fix. Ask upstream to run the
   DB000025 query and a speaker and USB check on their 0x18 radio, which
   closes the "not tried again" gap.
2. Add the I2C ACK probe and the DB000025 disagree and none bits.
3. Measure the AK4951 microphone level, and correct the gain in `tx.c`
   for that codec if needed, before any transmit test on this radio.
4. Check Bluetooth and PC-to-radio USB on the AK4951 radio.
5. Collect version-code reports (serial prefix 1x or 3x, plus the
   DB000025 result) from users to confirm the build mapping.

## Sources

- Icom America, IC-705 firmware 1.32 download page (serial ranges, the
  audio warning, the 1.26 notes):
  <https://icomamerica.com/support/firmware_driver/3343>
- Icom America, IC-705 firmware 1.40 download page:
  <https://icomamerica.com/support/firmware_driver/4478>
- Mirror of the 1.31 page with the same wording:
  <https://radio.xreflector.es/?p=2110>
- IC-705 service manual (October 2020) online copy, with the version
  table (garbled; automated fetch refused):
  <https://manualmachine.com/icom/ic705/24279645-service-manual>
- ARRL IC-705 review (an early 12xxxxxx unit):
  <https://www.arrl.org/files/file/ProductReviewsForDeb/2021/0221.pdf>
- FCC ID AFJ407500 (internal photos metadata only):
  <https://fccid.io/AFJ407500/Test-Setup-Photos/Test-Setup-Photos-4845835>
- AKM Nobeoka fire, October 2020:
  <https://www.production-expert.com/production-expert-1/2020/10/29/akm-factory-fire-could-affect-supply-of-a-to-d-and-d-to-a-convertors-for-12-months>,
  <https://www.siliconexpert.com/blogs/akm-factory-fire-delays-expected/>,
  <https://audioholics.com/news/fire-destroys-akm-audio-chip-factory>
- AK4951 data sheet (register map; fixed I2C address):
  <https://mm.digikey.com/Volume0/opasdata/d220001/medias/docus/495/AK4951_Aug2014.pdf>
- TLV320AIC3104 data sheet (the AIC310x register map the 0x18 writes
  match): <https://www.ti.com/lit/gpn/TLV320AIC3104>
- Upstream issues: <https://github.com/va3bpf/Open705/issues/13>,
  <https://github.com/va3bpf/Open705/issues/14>
- Code: upstream `src/dsp/board.c`, `docs/ic705/DSP.md`,
  `docs/ic705/IO_MAP.md` (C:\open705\Open705); ours: commit 30e5343 on
  `codec-ak4951` in /root/open705-lf.

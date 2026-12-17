# ShackBox

**Open replacement firmware for the Icom IC-705, with digital modes built in.**

<p align="center">
  <img src="docs/images/start-screen.png" width="480" alt="The ShackBox start screen">
</p>

ShackBox runs on the IC-705 in place of the stock firmware and adds digital
modes, decoders and screens, so that more can be done with the radio alone,
without a laptop. This repository holds both parts: the firmware, a fork of
[Open705](https://github.com/va3bpf/Open705), in [`firmware/`](firmware/),
and a Rust library of digital modes that the firmware links in, at the top
level.

> **ShackBox is built on Open705 by va3bpf** (MIT licence). Open705 did the
> hard work that makes ShackBox possible: the SD-card start-up, its own DSP
> program, the drivers, the main screen and the digital-voice modes. ShackBox
> keeps Open705's copyright and licence notices. Thank you, va3bpf.

> **Not affiliated with Icom.** ShackBox is an independent project. It is not
> made, supported or endorsed by Icom. "IC-705" is Icom's model name, used
> here only to say which radio this runs on. Use it at your own risk.

**Transmit warning.** No ShackBox build has been bench-checked for transmit
yet. Every transmit feature added by ShackBox is locked until it has been
tried at low power into a dummy load, with deviation and spectrum measured.
Read [Safety and the rules](#safety-and-the-rules) before you key up.

## Contents

- [How it starts](#how-it-starts)
- [Status labels](#status-labels)
- [Features](#features)
  - [Main screen](#main-screen)
  - [Menus and settings](#menus-and-settings)
  - [Digital modes](#digital-modes)
  - [Digital voice and the hotspot](#digital-voice-and-the-hotspot)
  - [Winlink: ARDOP and the VARA monitor](#winlink-ardop-and-the-vara-monitor)
  - [From Open705 v0.4.0](#from-open705-v040)
  - [Transmit safety](#transmit-safety)
  - [The library on its own](#the-library-on-its-own)
  - [Tools and testing](#tools-and-testing)
  - [Memory](#memory)
- [Roadmap](#roadmap)
- [Installing](#installing)
- [Updating](#updating)
- [Building from source](#building-from-source)
- [Testing](#testing)
- [Safety and the rules](#safety-and-the-rules)
- [Support](#support)
- [Licences and credits](#licences-and-credits)

## How it starts

ShackBox uses Open705's start-up method. Nothing about it is new to ShackBox.

1. **The hook.** You install, once, a small change (the "hook") to the
   loader in **your own copy** of Icom's official firmware package
   (`705E140.dat`). It goes in with the radio's own firmware updater. This is
   the only change made to the radio's flash memory. Installing the official
   package again removes it.
2. **A short press of POWER** starts `\IC-705\BOOT.BIN` from the SD card when
   it is there. `BOOT.BIN` then starts `\IC-705\APP.BIN`, the ShackBox radio
   program, which loads the FPGA and the DSP program from the card.
3. **Hold POWER at switch-on to start the stock firmware.** Without the card,
   the radio also starts the stock firmware as usual.
4. **Nothing else is written to the radio.** ShackBox keeps its settings and
   files on the SD card, never in the radio's flash or EEPROM. The stock
   firmware's settings and the radio's factory calibration stay as they are,
   so going back to the stock firmware changes nothing. ShackBox reads the
   radio's own calibration from the EEPROM but does not write it.

The card's `\IC-705\` folder holds:

| File | What it is |
|---|---|
| `BOOT.BIN`, `APP.BIN` | the boot stage and the ShackBox radio program |
| `DSPPROG.BIN` | Open705's own DSP (SHARC) program |
| `FPGA.BIN` | the FPGA bitstream, taken from Icom's official package on your own computer (no Icom code is in this project) |
| `FPGATEST.BIN` | optional: Open705's own FPGA design, used in place of `FPGA.BIN` when present (stock's is loaded if it fails) |
| `SETTINGS.BIN`, `SETTINGS.BAK` | the settings, written in turn so one good copy always stays; `SETBAK.BIN` is a copy you save and load yourself |
| `SPLASH.BMP` | optional: the start screen picture (480 x 272 BMP) |
| `WORLD.MAP` | the world map for the CLOCK page (from Natural Earth, public domain) |
| `WIFI.TXT` | the Wi-Fi network and switches (also set at SET > WLAN Set) |
| `MEMORY.CSV`, `MPAD.CSV`, `DTMF.CSV`, `RPT.CSV`, `HOME.CSV` | memory channels, memo pad, DTMF codes, the repeater list, home-automation codes |
| `IDS.BIN` | optional: the DMR ID database (Open705's format) |
| `CALLLOG.BIN` | the last 100 digital-voice calls |
| `BBS\`, `SSTV\`, `PICTURE\`, `REC\` | BBS mail, SSTV pictures, D-STAR pictures, audio recordings |

## Status labels

Every feature below carries one or more of these labels. They say what has
actually been done, not what is hoped.

| Label | Meaning |
|---|---|
| **ON RADIO** | Runs on a real IC-705 now (seen on the screen, or checked by the nightly test on the radio). |
| **PC-TESTED** | Tested only on a PC: host tests, synthetic signals, or recordings. Not yet seen working on the radio. |
| **RX ONLY** | Receives only. It never transmits. |
| **TX LOCKED** | Can transmit in principle, but is locked until bench-checked (low power, dummy load, deviation and spectrum). |
| **IN PROGRESS** | Being built now; not finished. |
| **PLANNED** | Not started, or only researched. |

"ON RADIO" for a receive page means the page runs on the radio. It does not
always mean its decoder has been proven on real off-air signals; where that
is not yet known, the text says so. "PC-TESTED (in the firmware)" means the
feature is in the firmware build and its logic passes the host tests, but it
has not yet been checked on the radio.

## Features

### Main screen

<p align="center">
  <img src="docs/images/main-screen-3d-scope.png" width="480" alt="Main screen with the 3D band scope">
</p>

| Feature | Status | Notes |
|---|---|---|
| 3D band scope | **ON RADIO** | The last sweeps of the scope drawn in perspective. Steady signals show as ridges; a quiet band as a solid surface. An automatic noise floor and a peak trace along the front. The receive passband is drawn as a lane, with the VFO line and a filter flag. In CENTER mode the history follows the window as you tune. |
| Scope views and the view picker | **ON RADIO** | Four views: SP+WF (spectrum and waterfall), SPEC, WF and 3D. The chip in the scope header shows the view; touch it to pick another from a popup. Holding EXPD/SET still steps to the next view. |
| FT8/FT4 calls on the band scope | **ON RADIO** | In all four views, the calls of the latest FT8 or FT4 decodes are written over their signals at their RF frequency. CQs are green, calls to you red, others cyan, in rows that keep them apart (up to 12). They show only when the radio is in USB on the FT8 page's dial frequency, and only for the slot they were heard in and the two after it. Needs GPS time. |
| REF and grid | **ON RADIO** | The scope's reference level and dB per division set with the MULTI knob. |
| Stock-style meter, fonts, step mark | **ON RADIO** | From Open705 v0.4.0: a stock-style bar meter (S scale, and a switchable Po, SWR, ALC, COMP, VD or ID scale), the frequency in Saira and text in Atkinson Hyperlegible, and a small triangle over the digit the tuning step moves. |
| WFM RDS | **ON RADIO** (needs Open705's FPGA) | From Open705 v0.4.0: the station name and radio text of WFM broadcasts. On or off at SET > Function > RDS. |
| Start screen | **ON RADIO** | Shows `\IC-705\SPLASH.BMP` for 2 s at start-up. Turn it off at SET > Display > Start screen. Any 480 x 272 PNG can be turned into one with the firmware's `tools/png2bmp.py`. |
| Receive audio on both codec builds | **ON RADIO** (AK4951 build) | IC-705s have been built with two kinds of audio codec. Upstream Open705 sets up only one, so some radios gave no receive audio. ShackBox detects the codec and sets up either, as the stock firmware does. Tried on an AK4951 radio; the other build's path is unchanged from Open705 but has not been tried again since. |

### Menus and settings

ShackBox fills in many of the menu pages that Open705 marks "not yet". Pages
marked **ON RADIO** have run on the radio, and most of them are pressed
through automatically every night by the [nightly test](#tools-and-testing).

<p align="center">
  <img src="docs/images/menu-page2.png" width="400" alt="MENU page 2">
  <img src="docs/images/time-set.png" width="400" alt="SET > Time Set">
</p>

| Page | Status | What it does |
|---|---|---|
| MENU > MEMORY | **ON RADIO** | 100 memory channels kept in `MEMORY.CSV` on the card. Write, clear, tune with MULTI push. |
| MENU > SCAN | **ON RADIO** | Program scan of the band, and memory scan. |
| MENU > MPAD | **ON RADIO** | Ten quick memos in `MPAD.CSV`. |
| MENU > METER | **ON RADIO** | Every meter the radio reads, at once. |
| MENU > SWR | **ON RADIO** | The SWR of the last transmission. The SWR sweep is **TX LOCKED**. |
| MENU > AUDIO | **ON RADIO** | An audio scope of the receive audio. |
| MENU > RECORD | **ON RADIO** | Records the receive audio to the card as WAV files. |
| MENU > DTMF | **PC-TESTED** (in the firmware) | 16 DTMF memories of up to 24 digits in `DTMF.CSV`, with an on-screen keypad. SEND is **TX LOCKED**. |
| SET > Function | **ON RADIO** | MAIN Dial Auto TS; Auto Power OFF (off, 30 to 120 min); PTT Lock; Time-Out Timer (1 to 30 min, default 3); TX Protection (shows a latched trip); RDS; FT8 in Background; REF Adjust (from Open705). |
| SET > Function > FT8 in Background | **PC-TESTED** (new, in the firmware), **RX ONLY** | Keeps FT8 (or FT4) decoding with the FT8 page closed while the radio is in USB on an FT8 dial frequency, so the band scope and the CLOCK page still get calls. Off by default. It lets the receiver go when you tune away or open WSPR. Added on 2026-12-16; not yet checked on the radio. |
| SET > Display | **ON RADIO** | LCD backlight (auto from the light sensor or fixed), screen saver, start screen on or off. |
| SET > Time Set | **ON RADIO** | UTC offset (in quarter-hour steps), the UTC date and time, local time, and GPS time sync. Daylight saving is not automatic yet: change the offset by hand (see the [roadmap](#roadmap)). |
| SET > Bluetooth Set | **ON RADIO** | The module on or off, the full list of paired devices, and connecting the headset you pick. New devices still cannot be paired (an Open705 limit: pair them under the stock firmware first). |
| SET > SD Card | **ON RADIO** | The card's size and free space; save or load a copy of the settings (`SETBAK.BIN`). |
| SET > Others | **ON RADIO** | Information lines: the DSP program's version tags, uptime, GPS state. |
| SET > Tone Control/TBW | **ON RADIO** | SSB receive high-pass and low-pass filters; the passband read back. |
| SET > Connectors | **ON RADIO** | The USB console and the AF output. |
| SET > QSO/RX Log | **ON RADIO** | The RX history of digital-voice calls. |
| SET > My Station | **ON RADIO** | Your callsign and grid locator, used by FT8, APRS, the BBS and the CLOCK page. |
| SET > DV My Station | from Open705 | Open705's digital-voice identity: callsign, D-STAR note, DMR, NXDN and P25 IDs. |
| SET > DV Modes | **PC-TESTED** (in the firmware) | Per-mode receive filters (DMR colour code, timeslot, talk group; YSF DG-ID; P25 NAC; NXDN RAN; M17 CAN) and what each mode last heard. |
| SET > WLAN Set, Battery, GPS | **ON RADIO** | From Open705. |

### Digital modes

All of these are in **MENU > DIGITAL**. Each page takes its memory when it
opens and gives it back when it closes (see [Memory](#memory)).

<p align="center">
  <img src="docs/images/digital-list.png" width="400" alt="MENU > DIGITAL list">
  <img src="docs/images/ft8.png" width="400" alt="FT8 page">
</p>

| Mode | Status | Notes |
|---|---|---|
| **FT8** | **ON RADIO**, receive; transmit **TX LOCKED** | Decodes real FT8 on the radio (tried on 40 m; it heard the same stations as a PC decoder fed from the radio's USB audio). About 7 s to decode a slot on the radio. Waterfall with the calls written over their signals (the picked call first, then calls to you, CQs, newest); touch a call on the waterfall, or a row, to pick it. Rows coloured by who they are to, with the distance to the sender's locator. Slot bar, TUNE to the band's FT8 frequency, tap the kHz scale to set your transmit offset. CQ, REPLY and the contact sequencer are built but locked. On the PC, on ft8_lib's real recordings, the decoder finds 85% of what WSJT-X finds (299 of 353) plus 21 that WSJT-X did not report. |
| **FT4** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | The FT8/FT4 key on the FT8 page switches to FT4's 7.5 s cycles. Tested only on synthesised signals; no real FT4 signal has been decoded yet. |
| **WSPR** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | Two-minute slots; spots with UTC, SNR, call, grid, power, distance and bearing; calls over the waterfall; TUNE to the band's WSPR frequency. A spot heard only once is shown grey (WSPR has no CRC, so one decode may be false). On the PC: 10 of 10 at -27 dB in 2500 Hz on synthetic audio, and 4 stations from one real band recording. Transmit (2 m first) is built in the library and **TX LOCKED**. |
| **CW decoder** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | Decoded text, speed, pitch and S/N; PITCH AUTO follows the strongest tone (200 to 1400 Hz) or LOCK holds it; waterfall to tune by. On synthetic audio about 0.4% of characters wrong at 11 dB in 250 Hz. The CW keyer is built in the library; the key-line driver is not. |
| **RTTY decoder** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | 45.45 to 100 baud, any shift, reverse, unshift-on-space; touch the mark tone on the waterfall to tune. One real 45-baud recording decoded on the PC. RTTY transmit is built in the library and **TX LOCKED**. |
| **APRS** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | Station list and a radar view (true distance and bearing around your position, range rings, fading by age), TUNE to 144.390 MHz FM. Parsing matches aprslib on the PC. Beacons, messages and the digipeater are built in the library and **TX LOCKED**. |
| **Packet BBS** | **ON RADIO** (page), **PC-TESTED** (AX.25), **TX LOCKED** | A personal mailbox (list, read, send, kill, bye) on AX.25 connected mode. Today the page monitors: frames heard and connect requests to your call. Mail is kept on the card (`\IC-705\BBS`) and shown read-only on the radio's web page at `/bbs`. Answering calls is locked; when unlocked it is band-locked (see [Safety](#safety-and-the-rules)) and sends its station ID. |
| **Feld Hell** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY** | The received picture as a strip; SLIP to straighten the letters, contrast setting. Tested on synthetic audio; a real recording showed shapes but was not read as text. |
| **SSTV (Martin M1/M2)** | **ON RADIO** (page), **PC-TESTED** (decoder), **RX ONLY**; transmit **TX LOCKED** | Waits for a VIS header, draws the picture line by line, saves it to the card (`\IC-705\SSTV`) automatically or on SAVE. The format is from the published Martin descriptions and has **not** been checked against a real SSTV signal yet. |
| **HOME (DTMF home automation)** | **ON RADIO** (page), **PC-TESTED** (logic), **RX ONLY** | The radio listens for `*PIN CODE #` sent from your handheld, looks the code up in `\IC-705\HOME.CSV`, and sends an HTTP request or an MQTT message over Wi-Fi (Home Assistant, Node-RED, Shelly, Tasmota and so on). PIN lockout after wrong tries. **DTMF is sent in the clear: never use this for locks, garage doors, alarms or anything that must be safe.** |
| **CLOCK** | **ON RADIO**, display only | A world map (Natural Earth) with the gray line and the sun's position, UTC and local time, and the stations heard: FT8, FT4, WSPR and APRS by their locator or position, digital-voice callers by their callsign prefix (hollow dots, approximate). Also the hotspot's state and the farthest station in the last hour. No solar flux or K index: the radio has no source for them. |

<p align="center">
  <img src="docs/images/cw.png" width="400" alt="CW decoder">
  <img src="docs/images/rtty.png" width="400" alt="RTTY decoder">
  <img src="docs/images/wspr.png" width="400" alt="WSPR receive">
  <img src="docs/images/aprs.png" width="400" alt="APRS station list">
  <img src="docs/images/bbs.png" width="400" alt="Packet BBS monitor">
  <img src="docs/images/hell.png" width="400" alt="Feld Hell receive">
  <img src="docs/images/sstv.png" width="400" alt="SSTV receive">
  <img src="docs/images/home.png" width="400" alt="HOME, DTMF home automation">
</p>

<p align="center">
  <img src="docs/images/clock-world-map.png" width="480" alt="CLOCK: world map with the gray line">
</p>

(The CLOCK screenshot has the locator line and the position marker removed.)

### Digital voice and the hotspot

Open705 brought digital voice to the IC-705: **D-STAR, DMR, YSF, P25, NXDN
(4800/9600) and M17**, receive and transmit, with the vocoders running on the
ARM. ShackBox keeps all of it and adds D-STAR pages and a receive-only
hotspot. Transmit on ShackBox builds has not been bench-checked (see the
warning at the top).

| Feature | Status | Notes |
|---|---|---|
| D-STAR, DMR, YSF, P25, NXDN, M17 | from Open705 | Open705 reports receive and low-power transmit (into a dummy load) working. Not re-tested on ShackBox builds. ShackBox adds per-mode receive filters (SET > DV Modes). |
| MENU > CS | **PC-TESTED** (in the firmware) | D-STAR UR, R1, R2, MY and the note, set and saved. |
| MENU > DV MEMORY | **PC-TESTED** (in the firmware) | Your repeater list from `RPT.CSV` (written on a PC); USE sets R1/R2 and tunes the receiver. Nothing transmits. |
| MENU > DV A-RPLY | **PC-TESTED** (in the firmware) | The auto-reply choice is kept, and who called you is shown. Reply transmit is not built. |
| MENU > PICTURE | **PC-TESTED** (in the firmware), **RX ONLY** | D-STAR pictures: calls carrying fast data are kept raw on the card, with a JPEG viewer. |
| SET > DV Set, DV Repeater Monitor Set | **PC-TESTED** (in the firmware), **RX ONLY** | Digital squelch, RX history options; listening to the repeater input. |
| MENU > DV GW (HOTSPOT) | **PC-TESTED** (in the firmware), **RX ONLY** | A receive-only DExtra link to a D-STAR reflector over Wi-Fi; the voice plays through the radio's D-STAR receive path. A read-only dashboard at `/hotspot` on the radio's web page. Transmit to the reflector is **TX LOCKED**. |

### Winlink: ARDOP and the VARA monitor

| Feature | Status | Notes |
|---|---|---|
| ARDOP modem and ARQ | **PC-TESTED**, **TX LOCKED** | A `no_std` Rust ARDOP v1 modem and ARQ session (4FSK, 4PSK, 8PSK, 16QAM; 200 to 2000 Hz), written from the public ARDOP specification with ardopcf (MIT) as a reference. Tested on the PC against ardopcf 1.0.4.1.3: byte-identical frames for all 55 frame types tried, every data mode decoded both ways, and 12 live ARQ sessions (200 to 2000 Hz, clean and noisy) delivered every byte both ways. Not yet tried against ARDOP_Win, Winlink/Pat, real radio audio or a station on the air. Not in the firmware yet, and transmit needs an SSB audio transmit path the firmware does not have. |
| VARA HF monitor | **PC-TESTED**, **RX ONLY** | Listens to VARA HF and decodes what it can: bursts, the callsign frame, and the 500 Hz tone-shift levels 1 to 3. It learns VARA's two seeds from the signal. On real recordings from vara-by-ear it learned the seeds and decoded all six tone-shift frames with valid checksums. It never transmits or connects; VARA itself is closed software and ShackBox does not implement it. Not on the radio yet. See [docs/VARA_RX.md](docs/VARA_RX.md). |

### From Open705 v0.4.0

ShackBox is merged with Open705 v0.4.0. Its main additions, all Open705's work:

- **Open705's own FPGA design, opt-in.** Put it on the card as `FPGATEST.BIN`
  to use it; if it fails to load, stock's `FPGA.BIN` is loaded, so the radio
  always starts. It does HF receive, WFM, the wide band scope and transmit.
- **Band scope up to 0–32 MHz wide** (with Open705's FPGA): all of HF on one
  screen.
- **Transmit on 28 and 50 MHz.**
- **PA protection:** reflected power over 1 W folds the drive back (halved at
  once over 2 W); PA current over 2.6 A folds back and over 3.2 A ends the
  transmission.
- The stock-style meter, the new fonts, raised keys and the tuning step mark,
  WFM RDS, 200–400 MHz receive.

See [Open705's README](https://github.com/va3bpf/Open705) for its full feature
list and its own limits (no CI-V or USB audio yet, no new Bluetooth pairing,
CW and RTTY transmit send only a carrier).

### Transmit safety

ShackBox adds a transmit guard (`tx_guard` in the firmware) that every keying
path goes through: the microphone PTT, a Bluetooth headset's PTT, the console
and FT8. It is built and covered by host tests, but **it has not yet been
checked on the bench**, and its SWR readings come from the radio's own
bridge, which needs checking against a wattmeter.

| Guard | What it does |
|---|---|
| Band-plan allow-list | Transmit is refused unless the whole emission lies inside a US amateur allocation the IC-705 can use (a programmer's reading of 47 CFR 97.301/97.303; 70 cm starts at 430 MHz unless you are known to be south of Line A). On HF, SSB and digital emissions must fit on both sides of the carrier until the HF sideband has been checked. Other countries need their own plan. |
| 10% power ceiling | Drive is held at or under the radio's own calibrated 10% point (about 1 W), whatever RF POWER says. It is raised one point at a time, as bench tests pass. Drive moves one step at a time, as stock's does. |
| SWR fold-back and latch | Over 3:1 the drive folds back to minimum for the rest of the transmission; over 5:1 the transmitter goes off and stays off until the PTT is released and the trip is cleared on the screen. |
| Time-out timer | 3 minutes by default (1 to 30 at SET > Function). Console transmit stops after 30 s and FT8 after 14 s. |
| Heartbeat | If the radio task stops while keyed, the watchdog interrupt turns the transmitter off within about 0.4 s and latches a fault. |
| PTT Lock at power-up | PTT Lock is on at every power-up and never saved: the microphone and Bluetooth PTT key nothing until you turn it off at SET > Function. |
| Locked features | FT8 transmit, the SWR sweep, DTMF SEND, the BBS, the hotspot's transmit, AUTO TUNE, XFC and VOX are locked. FT8 can be unlocked only by a deliberate console command, for the bench. |
| PA temperature | A hook for stock's two-step protection is in place, but the temperature reading has not been found yet, so it does not act. |

### The library on its own

This repository is a Rust workspace. Each mode is a `no_std` crate with no
heap, tested with `cargo test`. One crate, `shackbox-ffi`, puts a C interface
over all of them (`sbx_*` functions, `shackbox_*.h` headers) and builds a
static library for the radio's Cortex-A9.

| Crate | What it holds | Status |
|---|---|---|
| `ft8` | FT8 and FT4: packing, CRC, LDPC, receiver, modulator, contact sequencer | receive **ON RADIO** (FT8); FT4 **PC-TESTED**; transmit **TX LOCKED** |
| `wspr` | WSPR encoder and receiver (Fano decoder) | **PC-TESTED**; transmit **TX LOCKED** |
| `cw` | Morse keyer (WPM, Farnsworth, weight, PTT hold) and adaptive decoder | **PC-TESTED** |
| `rtty` | ITA2 Baudot, FSK decoder and modulator | **PC-TESTED** |
| `navtex` | NAVTEX receive (SITOR-B: CCIR 476 FEC, 100 baud, 170 Hz shift): demodulator with AFC, DX/RX time-diversity repair, phasing sync, ZCZC/NNNN messages, repeat list, station/kind filter | **PC-TESTED** on synthetic audio only, **RX ONLY** |
| `acars` | ACARS receive (VHF airband, 2400 bit/s MSK on AM): demodulator, block fields, parity, BCS (confirmed on a real recording), multi-block joining, positions (scaling unconfirmed); see [ACARS receive](#acars-receive-library-only) | **PC-TESTED** on one real recording and synthetic audio, **RX ONLY** |
| `aprs` | AFSK 1200 modem, HDLC, AX.25, APRS parsing, station table, SmartBeaconing, digipeater, radar and map geometry, web-map JSON | **PC-TESTED** |
| `ax25link`, `bbs` | AX.25 connected mode (several links at once, modulo 128 optional) and the personal mailbox | **PC-TESTED** |
| `hell` | Feld Hell, FM Hell (FSK), full-resolution Hell receive | **PC-TESTED** |
| `sstv` | Martin M1/M2 encoder and decoder | **PC-TESTED** (format not yet checked against real signals) |
| `vara` | VARA HF receive-only monitor | **PC-TESTED** on real recordings, **RX ONLY** |
| `detect` | Guesses the mode of a signal from 6 s of audio (CW, RTTY, AFSK, Hell, FT8, PSK31, WSPR, SSTV). It only suggests; it never switches mode or transmits. | **PC-TESTED** |
| `audio` | One receive-audio feed fanned out to several decoders at their own rates | **ON RADIO** (FT8 receive takes its 12 kHz through it) |
| `logbook` | QSO records, ADIF 3 export and import, dupe check, POTA activation count | **PC-TESTED** (no logbook screen yet) |
| `antenna` | SWR sweep logic with the radio's own bridge | **PC-TESTED**, **TX LOCKED** (refuses everything until ranges are added); see [docs/ANTENNA_ANALYZER.md](docs/ANTENNA_ANALYZER.md) |
| `mapfile`, `tools/mapbake` | Street maps baked from OpenStreetMap for the SD card, and their reader | **PC-TESTED**; see [docs/MAP_FORMAT.md](docs/MAP_FORMAT.md) |
| `web/` | A Wi-Fi map page (radar and baked map) | **PC-TESTED** in a headless browser with mock data |


### ACARS receive (library only)

`crates/acars` decodes plain-old VHF ACARS, the short text messages aircraft
and ground stations exchange on the airband (131.550 MHz worldwide, 131.725
Europe, 130.025 / 129.125 / 130.450 / 131.125 US and others): 2400 bit/s MSK
on AM, so it works from the radio's AM receive audio (12 kHz). **Receive
only**: nothing here transmits. C interface: `shackbox_acars.h`
(`sbx_acars_*`). There is no radio page yet.

What it does: MSK demodulator (our own: 1800 Hz mixer, one-bit differential
detector, clock loop, a sync search on all five sample phases, either
polarity), the block fields (mode, registration, ack, label, block id,
text), odd-parity check per character, the block check (BCS), joining of
multi-block (ETB) messages when the block ids follow, drop of resent blocks,
flight id and message number of downlinks, and positions in labels H1 and 20.

- **The BCS is confirmed** on a real recording (Wikimedia Commons
  `Acars_sample.ogg`, public domain): CRC-16 with the reflected polynomial
  0x8408, start 0 (CRC-16/KERMIT), over Mode..ETX with the parity bits, low
  byte first. That recording decodes to B-18722, flight CI5118, label B9,
  with a good BCS and no parity errors. A message that fails the BCS is given
  marked failed, never as good.
- **Positions are unconfirmed**: `POSN43312W123174` is read as thousandths
  of a degree (43.312, -123.174) as the public notes do; it could be degrees
  and tenths of minutes. The raw text is kept next to it.
- **Tested** (PC, `cargo test -p acars`): the one real recording (an
  `#[ignore]`d test, file not in the repository), and synthetic audio from a
  test-only transmitter: clean, tones off by up to 50 Hz, bit clock off by
  0.5%, through an AM carrier and envelope detector, two messages back to
  back, a bad parity character, a bad BCS, multi-block messages, noise alone
  (no messages), and fuzzed bits and audio. With white noise, every block of
  a 20-block run decodes at 11 dB SNR in 3 kHz, 16 of 20 at 10 dB, 9 of 20
  at 9 dB, none at 6 dB.
- **Not tested**: on the radio, the firmware hook, real airband reception
  (only the one recording), real multi-block messages (the block id order
  is our assumption), uplinks.

**The law.** Listening to ACARS is allowed in the US (18 U.S.C.
2511(2)(g)(ii)(IV)), but in the UK it is an offence under the Wireless
Telegraphy Act 2006 s.48, in Germany receiving addressed traffic is not
permitted (TDDDG s.5), and in Japan divulging or using what is heard is
forbidden (Radio Act art. 59). Other countries have their own rules. Check
yours before using this; it is not legal advice.
[docs/FEATURES.md](docs/FEATURES.md) lists features asked for and their state.

### Tools and testing

| Tool | Status | Notes |
|---|---|---|
| Nightly UI test on the radio | **ON RADIO** | Every night a script presses the screen controls through the USB console (touches, keys, dials) and checks the result from the console or the screen's pixels: MEMORY, SCAN, Bluetooth, FT8, Display, SD Card, Others, METER, SWR, CW, RTTY, APRS, MPAD, RECORD, Time Set, Tone Control and more. It never presses CQ or REPLY, and runs nothing unless FT8 transmit is locked. Screenshots and a report are kept for each day. On 2026-12-16: 76 passed, 0 failed, 1 skipped. |
| PC screen simulator | **IN PROGRESS** | The 480 x 272 screen drawn on a PC with the same pixels, for quick UI work and screenshots. Today the firmware has `tools/worldpreview.py`, a PC picture of the CLOCK page. |
| Bluetooth multimeter | **IN PROGRESS** | Showing a BLE multimeter's readings (OWON and similar) on the radio. The radio's Bluetooth module cannot act as a BLE central, so the plan is a small ESP32 bridge that reads the meter over BLE and serves the reading over Wi-Fi. |
| Emulator | from Open705 | Open705's QEMU-based IC-705 emulator runs the firmware for start-up and update tests. |

### Memory

Useful to know when a page says "Not enough memory":

- Receive pages take their memory when they open and give it back when they
  close. The BBS and HOME keep running once opened (so they can answer and
  act), and keep their memory.
- FT8, FT4 and WSPR share one large work area, so only one of them decodes at
  a time. FT8 in Background gives way when you open WSPR.
- If a page cannot open, close another receive page (or turn off FT8 in
  Background) and try again.

## Roadmap

All of this is **PLANNED**: researched or wanted, not built. Transmit sides,
when written, stay locked until bench-checked.

**Satellites** (the IC-705 is half duplex, so you cannot hear your own
downlink while transmitting):

1. Receive-only pass list and Doppler-tracked tuning: orbit prediction (SGP4)
   from elements on the SD card, GPS time and position, a pass list and sky
   plot, FM and SSB downlinks kept centred through a pass.
2. Satellite digital receive: APRS via the ISS and other digipeaters, SSTV
   for ISS events, 1200 BPSK telemetry, and 9600 baud once the DSP can give a
   wide FM discriminator.
3. Transmit, after the bench check: FM uplinks with split, tone and Doppler,
   linear transponders, APRS via the ISS.

**More modes**, in the order the research ranked them (use for a portable
operator against effort; MIT-compatible specifications only):

1. More SSTV modes: PD120/PD90/PD180 (used for ISS events), Scottie S1/S2/DX,
   Robot 36/72.
2. PSK31/63/125.
3. NAVTEX (SITOR-B): the receiver is in the library (`crates/navtex`, PC-tested on
   synthetic audio); the radio's page is on the firmware's navtex branch.
4. POCSAG paging (for example DAPNET on 439.9875 MHz).
5. IL2P and FX.25 error correction on the packet and APRS stack.
6. A CW skimmer: every CW signal in the passband at once.
7. Olivia.
8. WEFAX (HF radiofax).
9. MSK144 and JT65/JT9.
10. A 9600 baud path (then AIS and 9600 satellite telemetry), which needs
    DSP-side work first.

Not planned, for licence or hardware reasons: JS8 (no specification outside
GPL code), VARA transmit (closed), PACTOR II-IV, LoRa/Meshtastic, Meteor
LRPT.

**Other plans:**

- Automatic time zone and daylight saving from the GPS position, so local
  time follows you across zones and DST changes.
- DSB and ISB (independent sideband) transmit, and ISB receive in stereo
  (lower sideband in one ear, upper in the other), after SSB transmit, power
  control and the SWR cut-off are bench-checked.
- An FT8 A-B test: the stock firmware with WSJT-X over USB against
  ShackBox's own decoder, same band and time, counting decodes.
- The bench checks themselves: low power, dummy load, deviation and spectrum,
  band by band, then raising the power ceiling step by step.
- Screens for the logbook (ADIF, POTA) and the APRS map with baked street
  maps.
- A ready SD-card file set for release, with no Icom code in it.

## Installing

**Step by step, from a release zip:** [docs/INSTALL.md](docs/INSTALL.md).
Its `shackbox-setup` tool makes `FPGA.BIN` and the hook package from your
own copy of Icom's `705E140.dat` and lays out the SD card for you. It is
beta: a card made by it has not been tried on a radio yet, and the release
blockers are listed there and in [docs/RELEASE_CHECKLIST.md](docs/RELEASE_CHECKLIST.md).

ShackBox installs exactly the way Open705 does. **Follow Open705's
installation guide**:
[docs/install.md in Open705](https://github.com/va3bpf/Open705/blob/develop/docs/install.md).
In short:

1. **Back up the radio first**: its main flash and its two EEPROMs, which
   hold this radio's calibration. The guide says how.
2. **Install the hook** with the radio's own firmware updater, from a patched
   package that the build makes from **your own copy** of Icom's official
   package (`705E140.dat`). A power cut during this update can leave a radio
   that only a flash programmer and your backup can bring back.
3. **Copy the card files** to `\IC-705\` on the SD card (see
   [How it starts](#how-it-starts)): `BOOT.BIN`, `APP.BIN`, `DSPPROG.BIN`,
   `FPGA.BIN` (made from your own Icom package), and optionally `WORLD.MAP`,
   `SPLASH.BMP` and `WIFI.TXT`.
4. **Switch on with a short press of POWER.**

**To use the stock firmware**, hold POWER at switch-on, or take the card out.
To remove the hook completely, install Icom's official package again with the
radio's firmware updater.

## Updating

Once the hook is in, new versions go to the card without taking it out,
using Open705's `tools/ic705_update.py` (needs `pyserial`):

- **Over USB.** Start the tool, then switch the radio on with the USB cable
  in. For example `python3 tools/ic705_update.py APP.BIN --run` sends a new
  `APP.BIN` and starts it. The same tool takes screenshots (`--shot`) and
  runs console commands (`--cmd`).
- **Over Wi-Fi.** With the radio on your network, the same tool talks to the
  radio's command line on TCP port 7050:
  `python3 tools/ic705_update.py --host <radio address> APP.BIN --restart`.
  Set `CONSOLE_PASSWORD=` in `WIFI.TXT` if others share the network.

A file reaches the card only if its CRC is right, and `BOOT.BIN` and
`APP.BIN` only with a valid header.

## Building from source

### The library (top level)

The Rust toolchain is pinned in `rust-toolchain.toml` (Rust 1.97.0 with the
`armv7a-none-eabihf` target); `rustup` picks it up.

```sh
cargo test --workspace --release                                   # all host tests
cargo clippy --workspace --all-targets --release -- -D warnings    # lints
cargo build --release -p shackbox-ffi --target armv7a-none-eabihf  # the radio library
```

The static library is then at
`target/armv7a-none-eabihf/release/libshackbox_modes.a`, and its C headers in
`crates/shackbox-ffi/include/` (`shackbox_*.h`). How the firmware links it,
and the float-ABI rule (no float or double by value across the C interface;
the `abi_guard` test enforces it), are in
[docs/INTEGRATION.md](docs/INTEGRATION.md).

### The firmware

The firmware is in [`firmware/`](firmware/) and builds with Open705's `build.py`, which fetches and checks its
pinned toolchains on the first run (Arm GNU toolchain 9-2020-q2, FreeRTOS,
LVGL and va3bpf's SHARC toolchain). On Windows it runs inside WSL:

```sh
cd firmware
python3 build.py           # results in build/card/IC-705/
python3 build.py --test    # also runs the host tests
```

The firmware's Makefile links the modes library from the path in
`O705_MODES_LIB`. Note: the firmware branch today still links the library
under its old name (`libopen705_modes.a`, `o705_` symbols); moving it to the
renamed `libshackbox_modes.a` and `sbx_` symbols is pending.
[docs/RENAME.md](docs/RENAME.md) maps the old names to the new.

## Testing

- **Library:** `cargo test --workspace --release`. Slower or data-dependent
  tests (noise sweeps, real recordings used in place, never copied into the
  repository) are `#[ignore]`d; the crate docs give their commands. The C
  interface is tested against Open705's real `modes.h` with
  `make -C crates/shackbox-ffi/c test OPEN705=/path/to/firmware`, and the map
  page's reader with `node web/test/o7map.test.js`.
- **Firmware:** `python3 build.py --test` (or `make -C src test`) runs the
  host tests: the same C files built for the PC with the hardware replaced by
  stubs. Open705's emulator test runner (`tools/emu_test.py`) runs the built
  programs on an emulated radio.
- **On the radio:** the nightly UI test described under
  [Tools and testing](#tools-and-testing).
- **Transmit:** not yet. The bench checks come first.

## Safety and the rules

- **Transmit only after the bench checks.** Nothing ShackBox adds has been
  checked on the bench for transmit. Before any transmit test: low power,
  a dummy load, and deviation and spectrum measured on test equipment.
- **You are the control operator.** The licence, the band, the power and
  what goes out on the air are your responsibility, under your country's
  rules. The transmit guard's band plan is a programmer's reading of the US
  rules, not legal advice, and it knows nothing of your licence class or of
  the sub-bands by emission type.
- **Automatic control (US Part 97).** A BBS or digipeater that answers
  unattended runs under automatic control (47 CFR 97.221). That is allowed
  for data on 6 m and shorter bands and only in certain HF segments. The
  BBS and digipeater are band-locked to 50.1–54, 144.1–148, 222–225, 430–450
  and 902–928 MHz by default; the HF automatic-control segments are off
  until you load them on purpose. They send station ID. See
  [docs/PART97.md](docs/PART97.md) (a reading of the rule text, not legal
  advice).
- **ACARS (airband) receive** is not legal everywhere: allowed in the US, an
  offence in the UK (WTA 2006 s.48), not permitted in Germany, and in Japan
  what is heard may not be divulged or used. See
  [ACARS receive](#acars-receive-library-only).
- **DTMF home automation** receives only, but your handheld sends the digits
  in the clear; identify as your licence requires and never use it for
  anything that must be secure.
- **Use at your own risk.** This is experimental firmware for a radio you
  own. Back up the radio before installing.

## Support

ShackBox is free and stays free. If it is useful to you, a donation on
[Buy Me a Coffee](https://buymeacoffee.com/bwattendorf) helps pay for the
next radio to bring ShackBox to and for the test gear on the bench.
Donations do not unlock features or priority support.

## Licences and credits

- **ShackBox** (this library and ShackBox's changes to the firmware): MIT.
  See [LICENSE](LICENSE).
- **Open705** by va3bpf: MIT. ShackBox's firmware is a fork of Open705 and
  keeps its copyright, `LICENSE` and `NOTICE.md`. Some of the digital-voice
  code Open705 carries (ported from OpenDMR, and vocoder parts based on
  mbelib and DSD) has its own licence in each file's header; check those
  headers before any commercial use, as at least one of them restricts it.
- **Fonts:** Atkinson Hyperlegible (Braille Institute of America) and Saira
  (The Saira Project Authors), both SIL Open Font License 1.1, as used by
  Open705.
- **World map:** made with Natural Earth (public domain).
- **FT8 LDPC tables:** generated from kgoba's ft8_lib (MIT).
- **ARDOP:** written from the public ARDOP specification, with ardopcf (MIT)
  as a reference; its notice is kept with the crate.
- **VARA monitor:** a Rust port of the method in whatthebaud's vara-by-ear
  (MIT).
- **Maps** baked from OpenStreetMap data are ODbL and must be shown with
  "(c) OpenStreetMap contributors". No OpenStreetMap data is in this
  repository.
- **No GPL code** is used or copied: the modes are written from published
  specifications, not from Dire Wolf, fldigi, WSJT-X, JS8Call, slowrx or other
  GPL programs. **No Icom code** is included.
- Every outside fixture, constant and data source is listed with its source
  and licence in [docs/PROVENANCE.md](docs/PROVENANCE.md). The firmware's
  licence inventory is [firmware/docs/LICENSES.md](firmware/docs/LICENSES.md).

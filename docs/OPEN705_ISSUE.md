# Draft issue for va3bpf/Open705

Post this as a new issue at https://github.com/va3bpf/Open705/issues. Their
CONTRIBUTING.md asks for features to be agreed in an issue first, and for
"what you want to do on the radio, not only how it should be built". Edit
anything you like before posting; it's written in your voice.

**Status: draft, NOT posted.** Posting is Bruce's step. Facts checked
2026-12-17 against ShackBox master and Open705 develop adfb8e0 (read
2026-12-16); check Open705's develop again before posting, it moves fast.
Open705 news since the first draft, taken into account below: its own
FPGA design (opt-in, `FPGATEST.BIN`), transmit from 25 MHz up with RF
POWER setting the power, and PA protection (PR #28).
Still to fill in: the radio version (E/J) and the test gear.

---

**Title:** Feature proposal: APRS (and later packet), offered as tested Rust modules

**What I want to do on the radio**

Run APRS on the 705 with no phone or laptop: hear stations on 144.390, see
them in a list and on a simple map around the GPS position, beacon my own
position from the built-in GPS, and send and receive APRS messages. Later,
connected-mode packet (a terminal and a small personal mailbox) on the same
modem.

**Why it fits Open705 as it is**

APRS at 1200 baud is AFSK on FM. Receive needs no change to the SHARC
program at all: in my fork it decodes from the receive-audio feed you
already have for the web page (in FM that is the discriminator,
de-emphasized; the modem's per-tone AGC takes the twist). Transmit would
use the path the digital voice modes already use (the ARM gives back
frequency for the FM modulator) and fill one `struct dv_mode`. The AX.25
CRC is already in `src/modes/crc.h`.

**What I have**

A working implementation. Off the radio:

- AFSK 1200 demodulator and modulator at `LINK_RATE` (24 kHz, 20 samples a
  bit) on the discriminator scale `LINK_DISC_PER_HZ`, output Q15 of
  `LINK_DEV_FULL`, `LINK_TX_PER` samples per mic sample.
- HDLC, AX.25 UI frames, and APRS parsing (plain, compressed and Mic-E
  positions, objects, messages, status), checked against aprslib.
- A station table for a list or map screen.
- Host tests: loopback through noise, ±4.5 dB FM twist, ±2000 ppm clock
  error and ±600 Hz carrier offset; a C test that drives it through the
  real `struct dv_mode` from `src/modes/modes.h`.

On the radio: my fork of Open705 (ShackBox, MIT, your notices kept) runs it
as a receive-only page, a station list and a radar view, on my IC-705 (the
page runs; the comparison against a reference TNC on a live channel is
still to do). In the same fork FT8 receive decodes real signals on the
radio. Transmit is
locked in my fork until I have bench-checked it.

It's written in Rust as a `no_std` static library with a C interface, which
I know is a build question for you, so I'm asking before anything else:

1. Would you accept Rust modules linked as a static library (pinned Rust
   toolchain, no change to the existing C build beyond linking one more
   `.a`)? The C interface passes no floats by value, so Open705's softfp
   convention and the library's hard-float build agree.
2. If not, would you take the same thing ported to C? I can do that.
3. Or would you rather APRS stayed out of tree?

**Testing I can do**

I'm a QA engineer (hardware-in-the-loop, embedded) with an IC-705 (E/J
version: fill in), an SDR, a service monitor (fill in what you have) and other
APRS radios. Before any pull request I'd run it on my radio: receive against a
live 144.390 channel and a recorded test set, transmit at low power into a
dummy load with deviation and spectrum checked, then on-air decode by
aprs.fi and another radio. I'll post the results here either way.

**Later items (not asked for now)**

- An APRS radar view (own position in the centre, stations by bearing and distance, range rings, fading with age), then a small street map baked ahead of time for one area and kept on the SD card, then a map on the Wi-Fi page. The logic is in the crate and tested off the radio; the LVGL drawing and the web endpoint would be Open705 code, so they would need agreement here first.

**Not asking for now**

HF data modes that transmit, which need finished HF transmit (I see you now
transmit from 25 MHz up, with RF POWER and the new PA protection). Receive
is already there:
Open705's remote-audio feed (`7F 00 00 kk` in `armlink.h`,
`scope_audio_sample` in `scope_rx.c`) carries the demodulated audio, and in
my fork one small change shares it: `scope_audio_sample` points at a
function that hands each 16 kHz sample to the web page and to each decoder
in turn, and each user sets a bit (`radio_audio_use(RADIO_AUDIO_FT8, 1)`
and so on) so the feed runs while anyone needs it and stops when the last
one lets go. The web page keeps working as before. Decoders that want
12 kHz convert in their own task, not in the sample path. FT8 receive
runs this way on my radio (tried on 40 m against a PC decoder on the same
radio's USB audio). If that shape suits you, it could be a small PR of its
own. I'd like to help with transmit too, starting with bench measurements
of HF transmit and ALC, if that's useful.

One more data point, in case it helps your install guide: Icom now offers
1.41 (`705E141.dat`). I checked on a computer that its bootstrap is the
stock one your hook expects and that its FPGA, DSP and WLAN parts are the
same as 1.40's (only Icom's main program differs). I have not installed it
with the hook on a radio, so I treat it as untested.

73, Bruce W1BAW


---
---

# Second draft issue: antenna SWR sweep (separate issue, post after the first is agreed)

Their rules say a transmit change needs agreement before code, so this is
its own issue, not part of the APRS one.

**Title:** Feature proposal: antenna SWR sweep using the radio's own SWR bridge

**What I want to do on the radio**

Check an antenna in the field with no analyzer: pick a band, press sweep,
see SWR against frequency on the scope, with the lowest-SWR frequency and
the 2:1 and 1.5:1 bandwidth. The radio steps a very short, very low power
carrier across the band and reads the SWR meter you already have
(`radio_tx_swr_x10()`) at each step. SWR only: no R+jX or phase (a full
analyzer would be a separate, receive-only feature using an external
NanoVNA).

**Why it's contained**

- It only sweeps inside the amateur band ranges the operator has set, and
  refuses anything else.
- At most 101 points and 10 seconds of carrier in all.
- Three SWR readings in a row at the trip level (10:1 by default, meaning
  no antenna or a short) stop it at once and unkey.
- It always unkeys at the end, and abort unkeys once.
- V/UHF first (and 28/50 MHz), where Open705 transmits today. The rest of
  HF waits for HF transmit and power control.
- No change to the SHARC program, only the ARM side and a scope trace.

It would sit on top of your PA protection (PR #28: fold-back on reflected
power and PA current), not beside it: the sweep stops on its own SWR limit
first, and your fold-back still applies.

**What I have**

A `no_std` Rust crate with the sweep plan, state machine and analysis,
tested off the radio. Same question as the APRS issue about Rust modules;
a C port is possible.

**Testing I can do**

Bench first: dummy load at the lowest power, a known mismatch (a 100 ohm
load or an attenuator and an open), compare with a NanoVNA, check the
spectrum of the stepped carrier and that the carrier is off between sweeps.
Then a real antenna. Results posted here either way.

**Questions**

1. Is a low-power stepped carrier acceptable to you at all, and how low can
   the transmit power go at 144 to 146 MHz today?
2. How accurate is the SWR bridge at very low power? Is there a better
   quantity to read than `radio_tx_swr_x10()`?
3. Rust crate, C port, or leave it out of tree?

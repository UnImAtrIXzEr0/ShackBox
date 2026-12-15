# Draft issue for va3bpf/Open705

Post this as a new issue at https://github.com/va3bpf/Open705/issues. Their
CONTRIBUTING.md asks for features to be agreed in an issue first, and for
"what you want to do on the radio, not only how it should be built". Edit
anything you like before posting; it's written in your voice.

---

**Title:** Feature proposal: APRS (and later packet), offered as tested Rust modules behind the dv_mode interface

**What I want to do on the radio**

Run APRS on the 705 with no phone or laptop: hear stations on 144.390, see
them in a list and on a simple map around the GPS position, beacon my own
position from the built-in GPS, and send and receive APRS messages. Later,
connected-mode packet (a terminal and a small personal mailbox) on the same
modem.

**Why it fits Open705 as it is**

APRS at 1200 baud is AFSK on FM, so it uses the path the digital voice modes
already use: the SHARC sends the FM discriminator to the ARM (rx_link), and
the ARM gives back frequency for the FM modulator. It needs no change to the
SHARC program beyond a receive code for the mode (an `RX_APRS` next to
`RX_DSTAR .. RX_NXDN96`), and it fills one `struct dv_mode`. The AX.25 CRC
is already in `src/modes/crc.h`.

**What I have**

A working implementation, tested off the radio:

- AFSK 1200 demodulator and modulator at `LINK_RATE` (24 kHz, 20 samples a
  bit) on the discriminator scale `LINK_DISC_PER_HZ`, output Q15 of
  `LINK_DEV_FULL`, `LINK_TX_PER` samples per mic sample.
- HDLC, AX.25 UI frames, and APRS parsing (plain, compressed and Mic-E
  positions, objects, messages, status), checked against aprslib.
- A station table for a list or map screen.
- Host tests: loopback through noise, ±4.5 dB FM twist, ±2000 ppm clock
  error and ±600 Hz carrier offset; a C test that drives it through the
  real `struct dv_mode` from `src/modes/modes.h`.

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

**Not asking for now**

HF data modes, which need the SSB audio path and finished HF transmit. I'd
like to help with those too, starting with bench measurements of HF
transmit and ALC, if that's useful.

73, Bruce W1BAW

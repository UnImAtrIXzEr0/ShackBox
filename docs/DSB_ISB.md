# DSB and ISB receive

ShackBox receives two more kinds of suppressed-carrier AM besides USB and
LSB. **Receive only**: nothing transmits in them, and every keying is refused while either is chosen.

- **DSB**, double sideband, suppressed carrier: the same audio on both
  sides of a carrier that is not sent. Heard on an SSB receiver it is
  half the signal (one side) or, tuned to the middle, a warble as the
  two sides beat. ShackBox demodulates both sides together, coherently,
  so the whole signal is used and nothing fades.
- **ISB**, independent sidebands: two different programmes, one in the
  upper sideband and one in the lower, on one suppressed carrier (used
  by some broadcast and utility stations). ShackBox separates them, the
  other side some 80 dB down.

## How to choose them

DSB and ISB are not modes of their own on the MODE screen: they are a
choice inside SSB, on the **QUICK MENU** in LSB or USB (the QUICK key):

| Row | Values (a touch steps them) |
|---|---|
| SSB RX | SSB (as before), DSB, ISB |
| ISB Listen | Both, USB, LSB: what ISB plays (see "Stereo") |

The mode chip then shows DSB, ISB (both sides), ISB-U or ISB-L in place
of USB/LSB. LSB and USB behave the same in DSB and ISB (the sideband no
longer matters). Tune DSB and ISB to the suppressed carrier, as AM: the
dial sets where 0 Hz is.

Why a choice inside SSB and not two new modes: DSB and ISB use SSB's
front end, AGC, band plan and tuning steps; nothing outside the receiver
has a code for them (CI-V's mode codes, memories, CHIRP, the band
stacking register, the mode detector), so new modes would have touched
all of those, and their files, for a receive-only feature. As a choice
inside SSB, a memory or a PC program still sees USB or LSB.

Not saved: every start is SSB. Not taken while transmitting. Needs
ShackBox's SHARC program (`DSPPROG.BIN` from the card): with stock's the
rows are greyed and a touch says "DSB/ISB: needs ShackBox's DSP
program (DSPPROG.BIN)".

In DSB and ISB the passbands are fixed: DSB +-3 kHz about the carrier,
ISB 300 .. 3000 Hz on each side. The FILTER key and PBT do nothing there
(the FILTER chip shows the fixed passband; SET > Tone Control's SSB RX
HPF/LPF do not apply). The SHAPE setting (SET > Function > SSB Filter
Shape) does: SHARP or SOFT, as in SSB.

## Transmit: not offered

While DSB or ISB is chosen, **every** keying in LSB and USB is refused,
whoever keys (microphone PTT, Bluetooth PTT, the console's `tx on`, FT8
and every automatic source), with the note "mode is receive only
(DSB/ISB)" (tx_guard's `TXG_RX_ONLY`, `drivers/tx_guard.h`). A
transmission under way is cut if it is chosen meanwhile (it cannot be:
the QUICK rows refuse while keyed; the cut is the second line). The other
modes transmit as before. Back to SSB, transmit is allowed again as far
as every other safeguard allows (Transmit, the band plan, the power
ceiling ...). The SHARC's transmitter makes nothing in the DSB and ISB
mode codes either (`src/dsp/tx.c`, its `default:` case).

DSB or ISB transmit would need its own modulator and a bench test
(occupied bandwidth twice SSB's, carrier suppression, spurs on a
spectrum analyser) before the refusal is lifted. Tested by
`src/tests/test_tx_guard.c` and `src/tests/test_ssb_rx.c` (every source
refused, the other modes not; each fails without the refusal) and
`tools/test_tx_paths.py` (the refusal is in `tx_guard_may_key()`, the
choice sets it first, the radio task cuts a transmission).

## How it works

The SHARC (our `DSPPROG.BIN`) demodulates; the ARM only sends the words.
radio.c sends, in LSB or USB with DSB or ISB chosen, our own mode codes
in the 22 word (`src/dsp/rx.h`; stock's program does not have them):

| 22 word code | What | 20 word (passband) |
|---|---|---|
| `30` | DSB | `20019078`: -3000 .. +3000 Hz |
| `31` | ISB, both sides mixed (each at half) | `20829878`: 300 .. 3000 Hz |
| `32` | ISB, the upper side alone | the same |
| `33` | ISB, the lower side alone | the same |

- **DSB** (`src/dsp/dsb.c`): the IQ low-passed to 3 kHz (both sides), then
  turned by a Costas loop's phase (second order, 12 Hz, holding tuning
  errors to +-60 Hz) so the in-phase part is the audio; a DC blocker and
  the AGC, as AM's. The loop's error is divided by the signal's power,
  held through pauses (up in 10 ms, down by e in 1 s), so a pause in
  the speech moves it little.
- **ISB** (`src/dsp/isb.c`): SSB's Weaver demodulator twice, one for each
  side, sharing one oscillator. The AGC follows the side heard (or the
  louder of the two).

## Stereo

ISB is made for stereo (one programme in each ear), but **the audio to
the headphone/speaker jack is one channel** as far as this firmware
knows:

- the SHARC writes the same sample to both slots of the speaker codec
  (`src/dsp/main.c`, "both slots the same (mono)"; the comment there
  notes that the speaker codec plays the left slot);
- the speaker codec (IC251: an AK4951, or on later radios a codec at I2C
  0x18) is set up as stock sets it (`src/dsp/board.c`): on the AK4951 the
  line output; where its two outputs go after it (the AF amplifier, the
  internal speaker, the SP jack's tip and ring) is in the service
  manual's audio pages, which nobody has read for this yet;
- the USB codec's two slots are the Bluetooth headset (left) and the
  PC (right), not a stereo pair; USB audio to the PC is 16 kHz mono
  (docs/USB_AUDIO.md); broadcast WFM is mono too (the FPGA's output has
  no stereo difference signal, docs/ic705/DSP.md).

So ISB offers **ISB Listen**: Both (mixed, each at half level), USB alone,
or LSB alone.

What stereo would need, exactly:

1. The schematic: whether the speaker codec's left and right outputs
   reach the SP jack's tip and ring through two amplifier channels (and
   not one mono or bridged amplifier). If not, stereo is not possible
   without hardware changes and the rest does not apply.
2. If they do: which slot is which side of the jack (a test tone in one
   slot, headphones on), and whether the internal speaker takes one of
   them (it should then get the mix while it is on).
3. In `src/dsp/main.c`, a different sample to each of `buf_s[wr]` and
   `buf_s[wr + 1]` in ISB stereo: the receive machine giving two samples
   (`isb_side()` already has both sides), each side with its own AGC;
   squelch, instant replay and the remote audio fed the mix.
4. A fourth ISB Listen value, Stereo, and its 22 word code (`34`).
5. A bench test with headphones and a two-programme ISB signal (two
   tones from a signal generator's ISB, or a recording).

## What is tested, and what is not

Tested on the PC (`make test`):

- `src/tests/test_dsb_isb.c`, the SHARC's own C in float32: DSB of a
  synthetic DSB-SC tone at any transmitter phase and up to 20 Hz of
  tuning error comes out at its own frequency within 1 dB of the
  coherent level, steady (within 1 dB over 0.5 s with the AGC on), with
  no carrier (DC and the tuning error 40 dB and more down); speech-like
  audio with pauses in noise 10 dB under the signal comes out with a
  correlation of 0.97 (a perfect demodulator: 0.976); the passband: 300
  .. 2500 Hz within 1 dB, 4.5 kHz and up 70 dB down. ISB: a tone on one
  side, 400 .. 2800 Hz, is 70 dB and more down in the other (the
  requirement: 30); 3.6 kHz and up 70 dB down; two programmes at once
  each in its own side; Both at half each.
- `src/tests/test_ssb_rx.c`: when the choice is taken, the words, the
  names, the refusal for every source.
- `tools/test_tx_paths.py`: the refusal's place in the transmit path.

Not tested, needs the radio:

- Any of it on the air or with a signal generator: a real DSB station
  (some amateurs, some military and utility transmissions) or ISB
  (broadcast feeders, some utilities); the Costas loop with real speech,
  fading and a drifting transmitter.
- The SHARC's time: ISB runs four low-pass filters a sample (SSB two),
  DSB two and a sine and cosine. `dsp st` (DB000021, the most cycles a
  machine took a frame, of 5120) should be read in both.
- The S-meter in DSB/ISB (the whole passband's power, as AM's).
- How loud each is against SSB.

Card: this changes `DSPPROG.BIN` (the new receive machines: 53916 to
56704 bytes) and `APP.BIN`; both go on the card together (the ARM sends
the new codes only with our program loaded).

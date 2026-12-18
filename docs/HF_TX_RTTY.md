# HF transmit: RTTY (FSK) from the RTTY page

Status: built and tested on the PC only. Nothing here has been on the air.
It is a new way to transmit, so every check below has to be done at the
dummy load before it goes near an antenna.

## How it works

```
 RTTY page: TX -> a line (A-Z 0-9 space / ? , . -, 63 at most) -> OK
 app/rtty_tx.c rtty_tx_send (gui task)
   SET > Function > Transmit OFF?            -> refused (TXG_TX_OFF), nothing queued
   not USB or LSB / not HF (< 30 MHz)        -> refused
   empty, too long, any transmission on      -> refused
   the library's transmitter loaded: the line, CR LF, with the
   page's mark, shift, baud and REV (sbx_rtty_tx_config/send)
   radio_tx_digital = 1, radio_tx_ask(30, TXG_SRC_RTTY)
 radio.c tx_poll (radio task): tx_guard as for every source: the band
   plan, the latches, RTTY's rules, the power ceiling on the drive, the
   SWR trip and fold-back, the TOT, the watchdog. Keyed with the digital
   modes' FM modulator (the 74 word), as FT8 is.
 app/voc_cmd.c (voc task): mode_of gives dv_rtty while keyed for RTTY:
   sbx_rtty_tx_start, tx_sample (3 frequency samples a microphone sample,
   24 kHz), negated in LSB; holds radio_tx_hold until the text is out.
 rtty_tx_poll (gui task, the page's update): the hold dropped -> stop.
```

- **Tones.** The carrier is at the dial plus the transmitter's frequency.
  In USB, mark and space are the page's audio tones above the dial
  (2125 and 2295 Hz by default). In LSB the frequencies are negated, so
  they sit below the dial as an LSB transmitter would put them. With the
  page's defaults in LSB the mark is the higher RF frequency (the
  amateur custom), and the receive page decodes the same signal. REV
  flips them, as it does for receive.
- **Speed.** The page's BAUD: 45.45, 50, 75 or 100.
- **Ending.** A transmission ends when:
  - the text is out (the voc task drops `radio_tx_hold`);
  - 31 s have passed (radio.c gives a request 30 s at most, and
    tx_guard's RTTY limit is 31 s);
  - Transmit is turned OFF;
  - the page closes (`rtty_tx_stop`).
  A refused request is given up after 0.5 s, and the modulator is handed
  back (`radio_tx_digital` 0).
- **tx_guard rules for TXG_SRC_RTTY** (docs/TX_WATCHDOG.md):
  - key-down at most 31 s;
  - 5 lines without an operator touch;
  - 30 lines an hour;
  - at least 3 s from one key-up to the next.
- **Screen.**
  - The page's sixth key is TX. The six keys are now 28 high, 31 apart,
    so they fit above the return key.
  - The status line shows "TX" while keyed.
  - A refusal shows tx_guard's reason as a note.
  - The new words have Japanese (`ja.txt`): 送信, and RTTY送信 for the
    line's prompt.
- **Host tests.** tests/test_rtty_tx.c covers:
  - every refusal, with Transmit OFF checked first;
  - one ask, from RTTY's own source;
  - with the real library: mark and space within 3 Hz of the page's
    tones, at least 95 % of the samples on one of them, below the dial
    in LSB, and REV;
  - a line's length in time;
  - every way it ends.

  tools/test_tx_paths.py checks the path statically.

## Bench checklist (with Bruce)

Setup:

- the radio into a 50-ohm dummy load;
- SET > Function > Transmit ON, Max TX Power **1 %**;
- an SDR on the dummy load's sampler through **50 dB of attenuation**;
- the USB console open (`log`).

Checks:

- [ ] 14.080 MHz USB, RTTY page defaults (45.45 Bd, 170 Hz, mark 2125):
      TX, "RYRYRY TEST", OK. The log shows the request granted (source
      RTTY). The SDR shows two lines **170 Hz apart**, at dial + 2125 and
      dial + 2295, and nothing else. The transmitter drops by itself
      after about 4 s.
- [ ] Measure each tone's **frequency** against the dial on the SDR (the
      74-word modulator's scale was set for the FM digital modes; check it
      holds on HF to within a few Hz).
- [ ] **Bandwidth and keying.** The occupied bandwidth is about 250 Hz at
      -26 dB. Look for clicks: sidebands more than about 500 Hz from the
      pair would mean the shift is not smooth. (Whether the library shapes
      the shift has to be seen here; the host test only checks the
      frequencies.)
- [ ] **Spurs.** Nothing above the dummy load's floor across ±10 kHz,
      and no carrier at the dial.
- [ ] 7.080 MHz **LSB**: the pair lands **below** the dial (dial - 2125
      and dial - 2295), mark the higher RF frequency. A second receiver
      (or the SDR's RTTY decoder) in LSB decodes the text.
- [ ] REV in USB: mark and space swap places.
- [ ] 75 and 100 Bd: the text still decodes on the SDR.
- [ ] **Transmit OFF** while sending: the carrier drops at once. TX with
      Transmit OFF: a note "transmit is off", nothing on the SDR.
- [ ] Close the page while sending: the carrier drops at once.
- [ ] Power: Po at 1 % is the same as FT8's at 1 % (the ceiling).
- [ ] A 63-character line at 45.45 Bd takes about 11 s and ends on its
      own.

## Left out, and why

- **No typing ahead or live keyboard.** A line is sent whole and the
  transmitter drops after it, so each line is a fresh transmission
  checked by tx_guard. Live typing would need a keep-open mode
  (`sbx_rtty_tx_keep_open`) with its own end rules.
- **No AFSK through the microphone path, and no FSK keying line.** The
  FM-modulator path is the one FT8 already uses.
- **No macros (CQ, call, 599).** They need the station's call (the FT8
  setting) and more screen text. They can come after the bench check.
- **Not above 30 MHz.** On HF, tx_guard checks the emission on both
  sidebands. Above 30 MHz it assumes a digital emission is above the dial,
  which is wrong in LSB.

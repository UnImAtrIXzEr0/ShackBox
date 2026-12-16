# Features wanted

Asked for by the radio's owner, in the order asked. "Receive only" ones need
no bench check; anything that transmits waits for it (low power, dummy load,
deviation and spectrum).

| Feature | Kind | State |
|---|---|---|
| FT8 transmit (CQ, reply) | transmit | built, locked until the bench check |
| Inrico Bluetooth mic (PTT and audio) | receive/transmit | waits for it to be paired in stock firmware |
| Independent sideband in stereo: LSB in the left ear, USB in the right | receive only | wanted, not started |

## Independent sideband in stereo

Both sidebands of the tuned frequency at once: what is below the carrier
(LSB) to the left headphone, what is above it (USB) to the right. Two
stations either side of one frequency, or a whole band edge, heard apart.

To find out first:
- whether the PHONES jack is wired stereo on the board (the AK4951 codec is
  stereo; stock sends the same audio to both sides);
- whether the DSP program can run a second demodulator in the time it has
  (the phasing method gives both sidebands from one I/Q pair: I+jQ and its
  mirror);
- what the speaker gets (mono: the sum, or one side).

# Features wanted

Asked for by the radio's owner, in the order asked. "Receive only" ones need
no bench check; anything that transmits waits for it (low power, dummy load,
deviation and spectrum).

This is the owner's early wish list. The full list of features and their
real status (on a radio, PC-tested, planned) is the feature tables in the
[README](../README.md#features); where the two differ, the README is newer.

| Feature | Kind | State |
|---|---|---|
| FT8 transmit (CQ, reply) | transmit | built, locked until the bench check |
| Inrico Bluetooth mic (PTT and audio) | receive/transmit | waits for it to be paired in stock firmware |
| Independent sideband in stereo: LSB in the left ear, USB in the right | receive only | wanted, not started |
| FT4 receive | receive only | built (crates/ft8/src/ft4.rs, shackbox_ft4.h) and in the firmware (FT8 page, FT8/FT4 key; the page runs on the radio); decoder tested on synthesised signals only, never a real FT4 signal; decode time on the ARM not measured |
| FT8, FT4 and WSPR receive sharing one work area, so WSPR receive fits | receive only | built (shackbox_rxmode.h): one 911 kB area, claimed by one mode at a time; WSPR page in MENU > DIGITAL, runs on the radio |
| MarsChat receive (M0NKA mcHF text chat sent as WSPR) | receive only | built (crates/marschat, shackbox_marschat.h, docs/MARSCHAT.md, branch marschat); the WSPR receiver keeps MarsChat frames apart from spots; messages put together across slots per station. PC-tested on synthetic audio only (all frames down to -27 dB, 17 of 20 at -28 dB); never heard from a real mcHF. Punctuation, the phrase list and four Cyrillic letters not decoded (shown as placeholders: the document only lists them). On the WSPR page (MARS key) in the beta.2 test build, not yet run on a radio |
| VARA HF monitor (receive only, never connects) | receive only | built on the PC (crates/vara, shackbox_vara_rx.h, docs/VARA_RX.md), not on the radio: detects VARA bursts, learns the two seeds from the signal (vara-by-ear's method) and decodes 500 Hz tone-shift levels 1-3 and the callsign frame after a CQ. On vara-by-ear's real recordings: seeds learned, 3 of 3 level-2 beacons and 3 of 3 level-1 frames decoded with valid checksums. Not done: PSK/OFDM levels (most connection data), wider tone shift, control frames, compressed text, beacon unpacking. ARM time not measured (seed search guessed at minutes, once, then saved to the SD card); 235 kB in the shared work area |
| ARDOP modem and ARQ (as used for Winlink) | receive/transmit | built on the PC (crates/ardop, shackbox_ardop.h, branch ardop): all ARDOP v1 frame types but the 600 baud FM ones, ARQ connect/data/turnover/disconnect; tested with our own stations against each other over simulated noisy, lossy audio and against ardopcf 1.0.4.1.3 on a PC (every frame type both ways through audio files, encoding byte for byte, live ARQ sessions both ways through pipes at 200 to 2000 Hz, clean and noisy); never tried against ARDOP_Win, Winlink or a station on the air; not in the firmware (see the README's Winlink table); transmit locked and needs the SSB audio transmit path and PTT |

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

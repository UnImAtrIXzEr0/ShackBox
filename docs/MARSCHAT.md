# MarsChat receive

MarsChat is a slow, weak-signal text chat from M0NKA's mcHF transceiver
(v9). On the air it is a normal WSPR transmission (four tones 1.46 Hz
apart, 162 symbols, two-minute slots, the same convolutional code and sync);
only the 50 message bits are read differently. ShackBox receives it with
its own WSPR receiver (`crates/wspr`) and reads the bits in
`crates/marschat`. Receive only: nothing here transmits.

Source of the format: "MarsChat - On-Air Protocol Specification", version
1.0, 30 August 2026, by Krassi Atanassov, M0NKA, published under GPLv3 in
the mcHF repository (see docs/PROVENANCE.md for the exact file and commit).
Only that document was read; no mcHF source code. Nothing from it is copied
here: this page and the code describe the format in our own words, and the
tables in the code are worked out from rules (see below for what could not
be).

## The frame, in short

The 50 bits, in the order sent:

1. a marker bit, always 1;
2. two bits of frame type: beacon (text to anyone), data (text in a chat,
   repeated until acknowledged), ACK (a keep-alive with a signal report) or
   control;
3. three bits of sequence number (0 to 7, then round again);
4. three bits: the other side's sequence number last received;
5. three flags: encrypted (never on amateur bands), more fragments follow,
   show in Cyrillic;
6. thirty bits of payload: five 6-bit character codes, or a signal report
   (SNR, time offset, drift), or a control opcode and a 24-bit argument;
7. an 8-bit CRC (CRC-8/AUTOSAR) of everything before it.

Character codes: 0 ends the fragment's text, 1-26 are A-Z, 27-36 are 0-9,
37 is a space, 38-59 are punctuation, 62 says the next code picks a whole
phrase from a fixed list of sixteen, and the rest are reserved. A message
longer than five characters is sent as numbered fragments over several
slots; the last one has "more fragments" clear.

There is no callsign in a frame: the sender keys its call in CW in the
eight seconds after the WSPR transmission. In a chat the station that
called sends in even two-minute slots (counting from midnight UTC) and the
other in odd ones; everyone transmits centred on 1500 Hz audio.

## Telling MarsChat from WSPR

A decode is MarsChat when its first bit is 1 and the CRC matches; anything
else is tried as a WSPR message. The document puts the chance of a WSPR
spot passing this at about 0.2%. Measured here on 200,000 random valid WSPR
messages: 74% have the first bit set (every call with the digit second,
like K1ABC, starts with a padding space, which packs high), and 0.285% pass
the CRC, about one in 350. Those spots are lost to WSPR and shown as
MarsChat (the document's rule). The other way round, a plain WSPR receiver
shows about 46% of MarsChat frames as WSPR spots with nonsense calls; ours
checks for MarsChat first, so it does not.

A WSPR decode has no CRC of its own; with only the marker and CRC-8 as the
check, a false MarsChat frame from noise is about 1 in 512 of the decodes
that the Fano search lets through. Noise alone gave no MarsChat frames in
the tests.

## What is decoded and what is not

Decoded: the frame fields, the CRC, letters, digits and space, the phrase
escape (as a placeholder, below), Cyrillic letters A-Z (the letter on the
same key of the traditional Bulgarian phonetic keyboard, the rule the
document names), signal reports, control frames (PING, TIME SYNC, OTP SYNC,
SCRIPT NEXT), a later protocol version (first code 63 in a clear text
frame: dropped), encrypted frames (shown as such, not decoded).

**Not decoded, waiting for a decision.** Three lists in the document follow
no rule we could derive them from, and our rule for GPL specifications
(CLAUDE.md) forbids copying a table verbatim:

- which punctuation mark each of codes 38 to 59 is (shown as `{38}`...);
- the sixteen phrases behind the escape code (shown as `{P0}`...`{P15}`);
- which four Cyrillic letters codes 52 to 55 become (shown as `{52}`...).

These are interoperability facts (which code means which character); they
could be filled in from a source we may copy (the author's permission, a
non-GPL statement of the same lists), or by Bruce deciding that the
character assignments are facts we may use. Until then the text shows the
placeholders: nothing is guessed.

## Putting messages together

`marschat::Monitor` (C: `shackbox_marschat.h`) keeps 8 stations and the 16
newest messages. A station is a signal within 5 Hz of one frequency, in
one half of the slots (beacons may use both: a beacon frame that carries on
a beacon station's numbering joins it). Frames are joined in sequence order
until one has "more fragments" clear. A frame repeated with identical bits
(a chat repeats a frame until acknowledged) is shown once. A gap in the
numbering is a lost frame, shown as `_____`. A station unheard for 20
minutes (five of the other side's slots, the document's session loss) is no
longer active, and its unfinished message stays unfinished.

Choices the document leaves open, made here: an escape code as the last of
a frame's five codes is dropped (the document does not say it carries into
the next frame); reserved codes 60, 61 and 63 (not first) show nothing; the
drift field of a signal report is passed on as sent less 32 (the document
calls it both "drift + 32" and "Hz x 10"); ACK and control frames are taken
to share the sequence numbering with text frames, so they do not count as
gaps.

## Problems found in the document

- Its CRC test vectors (one byte 0x00 gives 0x12, 0xFF gives 0xC2) do not
  follow its own algorithm, which gives 0xBD and 0xFF; no CRC-8 with its
  polynomial gives 0x12 and 0xC2. We follow the algorithm; it matches the
  CRC catalogue's check value for CRC-8/AUTOSAR (0xDF for "123456789").
  The 6-byte all-zero vector is left "implementation-defined". Whether the
  mcHF itself matches its document is unknown until one is heard.
- The worked example (section 15) leaves the CRC "to compute": it checks
  the field packing only (our test does), not the CRC.
- The byte-layout listing first gives byte 4 wrongly, then corrects itself.
- Cross-references point to sections that are not there (the CRC is "4.3",
  then section 6; type-specific payloads "section 6", then section 8).
- No addressing: frames do not say who they are from or to.
- It does not say whether ACK and control frames use the sequence numbers,
  nor how a receiver knows a message's first fragment.

## Tests (PC only)

`cargo test -p marschat`: field packing against the document's worked
example ("HELLO"), the CRC against a slow long-division version and the
catalogue check value, every single-bit error rejected (and all 1225
two-bit errors in a sample frame), random WSPR messages against the check,
text and Cyrillic, multi-slot messages, lost slots, repeats, two sides of a
chat on one frequency, a beacon in every slot, session loss, midnight,
reports and control frames; through WSPR's encoder, a 4-FSK modulator, white
noise and our WSPR receiver, a five-slot message beside a WSPR spot.

Sensitivity (`cargo test --release -p marschat -- --ignored --nocapture
sensitivity`, 20 frames each, white noise, 2500 Hz reference): -20 to -27
dB 20 of 20, -28 dB 17 of 20, -29 dB 5 of 20, -30 dB 0 of 20; no wrong
frames. The document claims copy at -28 dB or better. Our receiver does not
follow drift during the two minutes, and none of this is real audio.

## Not done

- Anything on a radio or against an mcHF. The first on-air check: an mcHF
  (or a frame made by hand and sent as WSPR at low power into a dummy load,
  only when transmit is cleared) heard by ShackBox, compared with what the
  mcHF shows; and the CRC vectors settled.
- Reading the CW ID after the frame, which would give the station's call.
- Transmit, ARQ, time sync, encryption (not allowed on amateur bands).
- The punctuation, phrases and four Cyrillic letters (above).

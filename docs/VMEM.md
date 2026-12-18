# Voice memories (MENU 2 > DIGITAL > VOICE MEM)

Eight short clips of what you hear, kept on the card and played again
through the speaker: a net's opening, a contest exchange heard, a beacon.

## The page

- Eight rows, one a memory: its number, its length (m:ss) and the
  frequency and mode it was recorded on, or "(empty)". Touch a row, or
  turn MULTI, to pick one.
- **REC** records the receive audio into the memory picked (a memory in
  use is recorded over). **STOP** ends it; it ends by itself at 20 s, and
  when the radio transmits (what came before is kept). It is written to
  the card once, when it ends.
- **PLAY** plays it through the speaker (or the headset, as the receive
  audio goes), in place of the receive audio, at the AF gain, as instant
  replay does; **STOP** ends it. Refused while transmitting, in the
  digital voice modes and while instant replay plays; it stops if the
  radio transmits.
- **DELETE**, touched twice within 3 s, removes the memory's file.
- **SEND** is locked (dimmed). Sending a clip on the air needs the ARM's
  transmit audio (`radio.h` `radio_tx_audio_source`), which is off at
  compile time (`TX_AUDIO_ARM_ENABLED 0`) until `src/dsp/TX_AUDIO.md`'s
  bench checks pass. When it is turned on, SEND must key through the
  transmit guard (Transmit OFF blocks it, the power cap, SWR trip and the
  watchdog apply) and be added to `tools/test_tx_paths.py`; until then
  these files name no keying entry point (checked there).
- Recording from the microphone is not offered: the DSP sends the ARM the
  receive audio only.

## The files

`VMEM1.SBV` .. `VMEM8.SBV` where recordings go (`\SHACKBOX\RECORD`, or
`\IC-705\REC` on a card without it: `sd_paths.h` `SDP_RECORD`). The record
format is the library's (shackbox-modes `crates/voicemem`,
`shackbox_voicemem.h`): a 40-byte header (the length, the name, a CRC-32),
then IMA ADPCM at 8 kHz, 4000 bytes a second; 20 s is about 80 KB. A file
whose check fails plays what it holds and the page says it is damaged;
one that is not a voice memory is refused. RECORD is private:
`tools/release.py` and `shackbox_setup.py` already leave it out.

## Memory and tasks

While the page is open it borrows about 81 KB from the heap (one clip's
room, the slots' headers, a few buffers); none while closed. Closing the
page stops a recording (not saved) or a playback, and the radio task gives
the memory back once the card is done with it.

- The radio task (`main.c` `dsp_task`): `vmem_sample` takes the 16 kHz
  receive audio down to 8 kHz with instant replay's filter
  (`replay_dec_put`) and codes it (the library); `vmem_poll` every 10 ms
  plays (the library's decoding, `replay_up6` to 48 kHz, `play_audio_put`,
  `radio_replay_audio`). It is the only task that calls the library.
- The remote task (`vmem_card_poll`): the slots' headers when the page
  opens, then a whole clip read or written when asked.
- The GUI task (`vmem_ui.c`): the page.

## Tests

`src/tests/test_vmem.c` (a FAT16 image in RAM; the library stood in for):
memory lent and given back (also closed mid-recording, mid-playback and
with a card job pending), the slots read at open, a clip recorded and
saved once at its end, played in place of the receive audio and the
receive audio back, the refusals, recording and playback ended by the
radio keying, the 20 s limit, delete, a damaged file, a file that is no
voice memory, no card, no heap. `tools/test_tx_paths.py`: no keying entry
point in `app/vmem*`.

## Not yet tried on a radio

All of it has run on the PC only. To check: the page opens and closes
with the heap back where it was; REC then PLAY sounds right (level, speed,
no clicks at the ends); PLAY and instant replay do not fight over the
sound line; the radio keyed during REC or PLAY stops it; a clip survives
a restart; the files appear in the RECORD folder and the RECORD page still
lists only its own recordings.

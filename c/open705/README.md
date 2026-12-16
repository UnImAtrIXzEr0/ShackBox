# Open705 / ShackBox C drop-ins

## eebackup.c: EEPROM backup to the SD card at start

At start, if `\IC-705` on the card has no backup yet, ShackBox copies the
radio's two settings/calibration EEPROMs there: `EEPR705.BIN` and
`EEPR706.BIN` (128 KB each, each chip's own bytes in chip address order:
what a programmer writes back) and `EEPROM.TXT` (sizes and CRC-32s).
Read only, through Open705's `eeprom_read()`. Each chip is read twice and
saved only when both reads match. Files already on the card are never
replaced, so the first copy is kept; a missing one is made again.

Weekly copies: once a boot, when the GPS has the date, each chip is
compared (CRC-32) with its newest copy; if it changed and that chip's
newest dated copy is at least 7 days old (or there is none yet), a dated
copy is added: `A<YYMMDD>.BIN` for IC705, `B<YYMMDD>.BIN` for IC706 (e.g.
`A261216.BIN`), with the GPS date on the file. The first copy is never
touched and dated copies are never deleted (128 KB each; at most two a
week). No GPS date: no weekly copy that boot.

Wiring it in (in the ShackBox fork of Open705):

1. Copy `eebackup.c` and `eebackup.h` to `src/app/`, add `app/eebackup.c`
   to the app's sources in `src/Makefile`.
2. Call `eebackup_poll()` from the app's card poll, the function given to
   `remote_task_poll()` (it runs on the remote task, which owns the card).
   It does its work on the first call with the card open, once a boot.
3. Host test: copy `test_eebackup.c` to `src/tests/`, add `eebackup` to
   `TESTS` in `src/Makefile` (and `-Iapp` if needed), run `make test`.

Tested (2026-12-16) against Open705 develop with its host harness (FAT16
card image from mkfs.vfat, the host EEPROM stand-in, random contents):
66 checks pass: no card, EEPROM not answering (no files), a fresh card
(both chips compared byte for byte with the eeprom.c mapping written out
independently), once a boot, an existing copy kept after the EEPROM
changed, one lost file made again; weekly: no GPS date (nothing), a changed
chip saved dated (byte for byte) while the unchanged one is not, a change
within 7 days skipped, after 7 days saved, unchanged not saved, across the
year end, once a boot. Six mutants killed (mapping, skip of an existing
file, the 7-day rule, the unchanged check, the chip letter, once a boot). NOT tested: the two-reads-differ path (the host stand-in
cannot change between reads), the ARM build, a real radio. Writing the
files back to the chips still needs a programmer.

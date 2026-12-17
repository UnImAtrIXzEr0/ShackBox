# CHIRP CSV: MENU > MEMORY > CHIRP

ShackBox reads and writes CHIRP's generic CSV file on the SD card, so a
channel list made in CHIRP (or any spreadsheet that writes CHIRP's columns)
is copied to the card and imported, and the radio's channels can be taken
back to CHIRP. The file is `\SHACKBOX\CONFIG\CHIRP.CSV`
(on a card from before, `\IC-705\CHIRP.CSV`: the radio moves it there once, at the first start, and leaves the old one as `CHIRP.OLD`; `docs/SD_LAYOUT.md`).

CHIRP itself does not support the IC-705 (its new-model request #8431 is
blocked), so this goes through CHIRP's generic CSV file: in CHIRP, File >
Export to CSV from any radio's image, and File > Import of our file.

Not tested yet: files exported by a real CHIRP (our fixtures are written by
hand from CHIRP's documentation), CHIRP opening our export, and the radio
itself (the simulator and the host tests only).

## On the radio

MENU > MEMORY has a CHIRP key. It opens a panel over the page:

- **IMPORT** reads `\SHACKBOX\CONFIG\CHIRP.CSV` and changes nothing yet. The panel
  says how many rows there were, how many channels would be written and
  which (`1-12, 100`), how many of those hold a channel now (they are
  replaced), the first rows skipped and why (`line 15 mode "Auto"`), and
  what the channels cannot keep (`offset 4, tone 9, ...`). IMPORT again
  writes them; CANCEL leaves every channel as it was. Only the channels the
  file names are written: the others stay. The channels go to
  `MEMORY.CSV` a few seconds later, as any change on the page does.
- **EXPORT** writes every channel to `\SHACKBOX\CONFIG\CHIRP.CSV`. If the file is
  there already, it asks first (REPLACE or CANCEL).
- BACK, or EXIT, closes the panel; a staged import is let go.

Importing never touches transmit: not SET > Function > Transmit, not the
power cap, not the band limits, and it never tunes the radio. A channel
outside the band plan is stored like any other; whether it may transmit is
decided by tx_guard when the PTT is pressed, as for every frequency
(`tools/test_tx_paths.py` checks this in the code).

## The format

From CHIRP's public user documentation only (the CSV HowTo and
"Understanding CHIRP's columns" pages on chirpmyradio.com); CHIRP's source
code is GPL and was not read.

- The first line is the header. **Location must be its first column**;
  the other columns are found by name, in any order (case and blanks
  around the names are let by). Unknown columns are ignored. A file whose
  first line is not such a header (no Location first, or no Frequency
  column) is refused as a whole: "not a CHIRP CSV".
- Values with commas, quotes or line ends may be in double quotes; `""` in
  quotes is a quote. Line ends CRLF, LF or CR; a UTF-8 byte order mark at
  the start is skipped. Blank lines are skipped. A field keeps its first
  24 bytes (longer: a name is cut, anything else is a bad value).
- The file is read a sector at a time, never whole; up to 256 KB.

### Columns read

| Column | Becomes | Notes |
|---|---|---|
| Location | the channel, 1..100 | 0, past 100, or not a number: the row is skipped ("location") |
| Frequency | the frequency | MHz, up to 6 decimals ("146.52", "146.520000", "146"); empty or not a number: skipped ("frequency"); outside what the receiver covers (radio_can_tune): skipped ("out of range") |
| Mode | the mode | FM, WFM, AM, USB, LSB, CW, DV as they are; NFM as FM (said: "narrow"); DN as YSF; also the radio's own names (RTTY, DMR, P25, M17, NXDN-N, NXDN), which our export writes for modes CHIRP has no name for. Missing or empty: FM. Anything else (Auto, CW-R, ...): skipped ("mode") |
| Name | the name | printable ASCII only, a comma as a space (MEMORY.CSV has no quoting), trimmed, cut to 16; any change is said ("name") |
| Duplex | not kept | `+`, `-`, `split`: the channel keeps the receive frequency, without the offset (said: "offset"); `off`: transmit-off is not kept (said: "TX off"); blank: nothing; anything else: skipped ("duplex") |
| Offset | not kept | the channel has no offset |
| Tone | not kept | `Tone`, `TSQL`, `DTCS`, `Cross`: the channel has no tone squelch (said: "tone"); blank: nothing; anything else: skipped ("tone mode") |
| rToneFreq, cToneFreq, DtcsCode, DtcsPolarity, RxDtcsCode, CrossMode | not kept | read only through Tone |
| Skip | not kept | `S`, `P`: no scan skip or priority yet (said: "skip"); blank: nothing; anything else: skipped ("skip") |
| URCALL, RPT1CALL, RPT2CALL, DVCODE | not kept | any call, or a DV code not 0: said ("D-STAR calls"); a memory channel has no place for them (DV MEMORY's repeater list is separate) |
| Power, TStep, Comment | ignored | nothing in an import touches transmit power |

A Location given twice: the first row counts, the second is skipped
("location again").

### Columns written (EXPORT)

All 21 columns of CHIRP's current header, in its order:

    Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,RxDtcsCode,CrossMode,Mode,TStep,Skip,Power,Comment,URCALL,RPT1CALL,RPT2CALL,DVCODE

Each channel: its number, name (in quotes if it has a quote or blanks at
its ends), frequency in MHz with 6 decimals, and mode (YSF as `DN`). The
rest are values CHIRP documents that mean nothing with Duplex and Tone
blank: Offset `0.000000`, rToneFreq and cToneFreq `88.5`, DtcsCode and
RxDtcsCode `023`, DtcsPolarity `NN`, CrossMode `Tone->Tone`, TStep `5.00`;
Skip, Power, Comment and the D-STAR columns empty. CRLF line ends.
Channels in RTTY, DMR, P25, M17, NXDN-N or NXDN are written with those
names; CHIRP may refuse those rows (not checked). Empty channels are not
written. Exported and imported back, the channels are the same (host test).

## Not done

- The stock IC-705's own memory CSV (what CS-705 and the stock radio's SD
  card import/export write): its columns are not published; they will be
  taken from a file exported on the bench radio, never guessed.
- Tones, offsets, skip and D-STAR calls in a memory channel (the channel
  holds frequency, mode and name only; Open705 has no CTCSS yet).
- The scanner's channel lists, and a live CI-V port for CHIRP, RT Systems
  and the like (CLAUDE.md, "Programming software").

## Code and tests

- `src/app/chirp_csv.c`: the reader (streaming, a byte at a time) and the
  writer; no card, no radio.
- `src/app/chirp_file.c`: the card jobs in the remote task, the staged
  import, applying it with `memory_put`; the one place for the file's
  folder and name (`chirp_file_dir`, `chirp_file_path`).
- `src/app/memory_ui.c`: the CHIRP key and panel.
- `src/tests/test_chirp_csv.c`: every documented spelling, reordered and
  missing columns, quoting, line ends, chunked reads, bad rows, limits (100
  channels, 16-character names), fuzzed input, round trip, and the card
  jobs on a FAT16 image (import, cancel, export without and with replace,
  no card, no heap, a file too big). Fixtures in `src/tests/data/chirp/`
  (docs/PROVENANCE.md).
- `sim/scripts/chirp.txt`: the panel in the simulator, with
  `sim/card/IC-705/CHIRP.CSV`.

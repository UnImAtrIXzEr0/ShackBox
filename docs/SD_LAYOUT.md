# The SD card's layout

ShackBox keeps what you see, swap or keep in one folder tree on the card,
`\SHACKBOX\`, one folder a kind, so a map, a picture or (later) a pack is
just dropped in. The programs, the settings and what the tools put on the
card stay in `\IC-705\`, where they always were. This is phase 1: the
tree, the reading and writing rules, and the pack manifest's format and
parser. Phase 2 adds what loads packs (below).

All names come from one place, `src/fs/sd_paths.h`; where each kind lives
is decided in `src/fs/sd_paths.c`. No other source spells a card name
(`tools/test_sd_paths.py`, run with the host tests, checks it).

## The tree

```
\IC-705\                    kept as it is (below)
\SHACKBOX\
    MAPS\                   WORLD.MAP (the world map page); street maps later
    SPLASH\                 SPLASH.BMP (the start screen)
    SSTV\                   SSTV's saved pictures, SSTV0001.BMP ..
    RECORD\                 RECORD's recordings, REC00001.WAV ..
    PICTURE\                PICTURE's D-STAR captures: RAW00001.BIN and its .TXT, .JPG
    NAVTEX\                 NAVTEX messages, OA01.TXT ..
    BBS\                    the BBS's mail, MSG00001.TXT ..
    ACARS\                  ACARS messages heard: ACARS.TXT, ACARS1.TXT the older part
    LOGS\                   logs: the contest log CONTEST.TXT, older ones CONT0001.TXT ..,
                            its exports FD260627.LOG (Cabrillo) and FD260627.ADI (ADIF)
```

FAT here has 8.3 names only (`src/fs/fat.c` reads and writes no long
names), so every folder and file name is at most 8 characters, a dot and
3, in capitals. A folder `fat_mkdir` makes is one cluster: on a card
formatted with 32 KB clusters that is 1024 entries, with 4 KB clusters
128. The folders in `\IC-705` have always had the same limit.

## When the folders are made

At every start, once the card is open (`main.c` `card_ready`, after the
DSP's files are read and before the start screen): `\SHACKBOX` and each
folder above, where missing. A card that has them is only read, so a
write-protected card set up once works.

If one cannot be made (the card full, write-protected, a card error, a
file with the folder's name), the start goes on: one W line in the log
(`card: \SHACKBOX\SSTV not made: card full; it and the folders after it
stay in \IC-705`), no further folder is tried (a failing card costs one
time-out, not one per folder), and the kinds without their folder keep
using their old place, as before. Nothing waits on it and nothing stops.
Writes keep the time-outs they had.

## Reading and writing

| Kind | New folder | Old place | Read | New files |
|---|---|---|---|---|
| world map | `\SHACKBOX\MAPS` | `\IC-705` | new, then old | none: the tools put it in `\IC-705` |
| start screen | `\SHACKBOX\SPLASH` | `\IC-705` | new, then old | none: you put it there |
| SSTV pictures | `\SHACKBOX\SSTV` | `\IC-705\SSTV` | both listed | new folder |
| recordings | `\SHACKBOX\RECORD` | `\IC-705\REC` | both listed | new folder |
| D-STAR pictures | `\SHACKBOX\PICTURE` | `\IC-705\PICTURE` | both listed | new folder |
| NAVTEX messages | `\SHACKBOX\NAVTEX` | `\IC-705\NAVTEX` | (only written) | new folder; a name either folder has is not used again |
| BBS mail | `\SHACKBOX\BBS` | `\IC-705\BBS` | both read | new folder; a message is rewritten where it is |
| ACARS messages | `\SHACKBOX\ACARS` | `\IC-705\ACARS` | (only written) | new folder: appended to ACARS.TXT; past 256 KB it becomes ACARS1.TXT (docs/ACARS.md) |
| logs | `\SHACKBOX\LOGS` | `\IC-705\LOGS` | new, then old | the contest log is appended where it was found, else in the new folder; NEW renames it CONTnnnn.TXT there; exports written beside it (docs/CONTEST.md) |

- **Read:** a file is looked for in the new folder first, then in the old
  place. A list (SSTV's and RECORD's pages, PICTURE's viewer, the BBS's
  mail) shows both folders, the new one first; numbers go on from the
  highest in either, so no new name repeats an old one. A BBS message
  number in both folders (copied by hand) is read once, the new one's.
- **New files** go to the new folder when it is there; if it could not be
  made, to the old place, made if missing, exactly as before. The pages
  name the folder new files go to.
- **Nothing is moved or renamed.** Files already in `\IC-705` stay there
  and are still found; delete or copy them yourself if you want them in
  the new tree. A file deleted from a page is deleted where it is (a BBS
  message from both folders, so an old copy does not come back).
- The folders are made once a start. A card put in after the start (or
  one whose folders failed) uses the old places until the next start.
- `tools/release.py` and `shackbox_setup.py` know the new folders' files
  as private, as the old ones (`RECORD` is the one new name).

### Kept where they are

These stay in `\IC-705`, read and written as before:

- `BOOT.BIN`, `APP.BIN`, `DSPPROG.BIN`, `FPGA.BIN`, `FPGATEST.BIN` and
  `\IC-705\Firmware\` with Icom's `.dat` packages: the hook in the radio's
  flash loads `\IC-705\BOOT.BIN`, the stock updater and
  `tools/ic705_update.py`, `release.py`, `shackbox_setup.py` put them
  there;
- `SETTINGS.BIN`, `SETTINGS.BAK`, `SETBAK.BIN`; `EEPR705.BIN`,
  `EEPR706.BIN`, the dated `A`/`B<YYMMDD>.BIN`, `EEPROM.TXT`,
  `EECHECK.TXT` (`docs/card.md`, *The EEPROM backup*); `WIFI.TXT`;
- `LOG.TXT` and `LOG1.TXT` .. `LOG3.TXT`: `BOOT.BIN` writes the log too
  (what a crash left in RAM), and it is updated on its own; a log split
  between two places by a new `APP.BIN` with an older `BOOT.BIN` is the
  last thing wanted when something went wrong. Phase 2 can move it, with
  `BOOT.BIN`;
- the files you edit on a PC: `MEMORY.CSV`, `MPAD.CSV`, `DTMF.CSV`,
  `HOME.CSV`, `RPT.CSV`, `DMM.TXT`, `LAYOUT.JSN`, `LANG.TXT`
  (`docs/LANGUAGES.md`), `CHIRP.CSV` (`docs/CHIRP.md`), `SCANNER.CSV` and the heard log `SCANLOG.CSV`, `SCANLOG1.CSV` (`docs/SCANNER.md`), `SAT\TLE.TXT` and `SATS.TXT` (`docs/SAT.md`), and `CALLLOG.BIN`,
  `IDS.BIN`. `MEMORY.CSV`, `MPAD.CSV`,
  `DTMF.CSV` and `CALLLOG.BIN` are also written by the radio: read new,
  write new would leave the old copy on the card, stale, for you to edit
  on a PC and see ignored. They move in phase 2 to `\SHACKBOX\CONFIG`
  with a migration that copies once and says so;
- `\IC-705\DMM\`, the meter's day logs (`docs/DMM.md`): they belong in a
  `LOGS` folder with the ADIF logs, but no host test covers `dmm.c`'s
  writes yet; they move in phase 2 with one.

The console's `ls`, `put` and `rm` (and `tools/ic705_update.py`) still
work on `\IC-705` only.

## Pack manifests

A pack is a folder of something swappable: a language, fonts, icons, a
theme. Each carries `PACK.TXT`, read before anything in the folder is
used (`src/fs/pack.h`, `pack.c`):

```
# a comment
NAME=Wires look
VERSION=1.0
AUTHOR=N0CALL
LICENCE=CC-BY-4.0
KIND=icons
```

- One `KEY=VALUE` a line; `NAME`, `VERSION`, `AUTHOR`, `LICENCE` (or
  `LICENSE`) and `KIND` each exactly once; `KIND` one of `lang`, `fonts`,
  `icons`, `themes`. Keys in any case, spaces around keys and values
  dropped, CRLF or LF, a UTF-8 byte order mark skipped, blank and `#`
  lines skipped; other keys skipped (a later version may add some).
- Values: printable ASCII or whole UTF-8 characters (a name in Japanese is
  fine), no tabs; `NAME` and `AUTHOR` up to 31 bytes, `VERSION` 15,
  `LICENCE` 23. A line up to 128 bytes, the file up to 2048.
- Anything else (a key missing or twice, a value empty or too long, a
  control byte, broken UTF-8, binary junk, a cut-off file, the wrong
  `KIND`) and the pack is not used: the built-in default stays, with the
  reason for the log (`pack_error`). The parser never reads past the
  file, allocates nothing and is tested on cut-off files, random bytes and
  random changes to a good file (`src/tests/test_pack.c`).

Phase 1 has the parser only: nothing loads a pack yet.

## Phase 2

- `\SHACKBOX\LANG\`: one text file a language (en, ja, fr ..), every UI
  string from it, none hard-coded;
- `\SHACKBOX\FONTS\`: fonts loaded from the card, not flash (Japanese needs
  a large CJK font);
- `\SHACKBOX\ICONS\<pack>\`: the default pack and the user's, picked in a
  setting (our own drawings: no Icom or Yaesu artwork);
- `\SHACKBOX\THEMES\`: themes from the UI editor, checked on load (sizes
  on screen, the controls a screen must have) and the default if bad;
- `\SHACKBOX\CONFIG\` and `\SHACKBOX\LOGS\` with a one-time copy of the
  files listed above, and the ADIF log;
- the Wi-Fi page's file browser: list, download, edit and upload these
  files (the logs above all) without taking the card out;
- the console's `ls`/`put`/`rm` on any folder of the tree.

Each pack folder is checked with its `PACK.TXT` first; a bad or missing
pack falls back to the built-in default.

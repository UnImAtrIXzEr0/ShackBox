# Scanner: SCAN > SCANNER (receive only)

A conventional scanner for listening to public safety, weather and other
channels: your own channel list, in groups (police, fire, EMS, weather,
any name you like), scanned with a priority channel, hold, lockout, skip
of a carrier that stays on too long, and a log of what was heard.

**Receive only.** The scanner never transmits. Its code names no transmit
entry point, changes no setting and touches neither SET > Function >
Transmit nor the power cap; it only tunes the receiver
(`tools/test_tx_paths.py` checks this in the code).

**The law.** Scanner laws vary. Listening is legal in most of the US, but
some states restrict scanners in vehicles (often with an exemption for
licensed amateurs), some forbid using what you hear for a crime, and some
countries forbid listening to public safety radio at all, or passing on
what you hear. Check the law where you are before you use it. You are
responsible for how you use it.

**No frequency list is shipped.** ShackBox comes with no frequencies: you
write your own list (from your own sources; RadioReference's data may not
be redistributed, so it is not included and there is no import from it).

The IC-705 receives about 30-200 MHz and 400-470 MHz, so VHF-high
(150-174 MHz) and UHF (450-470 MHz) systems are in reach; 700/800 MHz
systems are not.

Not tested yet on a radio: the host tests and the simulator only
(`sim/scripts/scanner.txt`).

## On the radio

MENU > SCAN (or the SCAN key) has a **SCANNER** key under PROGRAM SCAN and
MEMORY SCAN. It opens the scanner's page and starts the scan:

- It reads `\IC-705\SCANNER.CSV` (below). With no such file it scans the
  memory channels (MENU > MEMORY) that are in FM, AM or a digital mode, as
  one group, MEMORY.
- The top line says what it is doing: SCANNING, RECEIVING, PRIORITY (a
  signal on the priority channel), HOLD, ENCRYPTED: skipped, ALL GROUPS OFF.
  Under it the channel's name, frequency, mode and group (PRI on the
  priority channel), and for a digital call the IDs the decoder gives:
  `TG 100 from 1234567`.
- One key per group: touch it to turn the group off (grey) or on again.
- The last three receptions, newest first, and where the list came from.
- **STOP** / **START**, **HOLD** (stay on the channel now), **SKIP** (leave
  it for a minute), **LOCKOUT** (never stop on it again while the scanner
  runs), **UNLOCK n** (clear every lockout, the file's included).

Leaving the page leaves the scanner running: a chip at the top of the main
screen says SCANNER, or the channel's name on a signal. A touch on the chip,
or any key on the main screen, stops it. When it stops, groups turned off
and lockouts made on the radio are forgotten (the file is not changed), and
its memory is given back.

The squelch decides what is a signal: turn SQL up until the noise is quiet
first (as for SCAN).

### How it scans

| | |
|---|---|
| each channel | tuned, 100 ms to settle, 150 ms listening |
| a signal | received while the squelch is open; 2 s after it shuts, on (the resume delay) |
| priority | the first channel flagged PRIORITY (in a group that is on, not locked out) is looked at every 2 s, also while another channel is being received or held; a signal there takes over |
| hold | stays on the channel; the priority channel is still looked at |
| busy carrier | a carrier open 60 s without a break (not held) is left and skipped for 60 s |
| lockout | never stopped on |
| encrypted | a digital call the decoder flags encrypted is never decoded: ENCRYPTED: skipped is shown, logged, and the channel is skipped for 60 s |

Only P25's decoder flags encryption today; DMR, NXDN, D-STAR and YSF calls
are not checked (nothing marks them).

The IDs come from the radio's own decoders (the same as the call display):
DMR, NXDN and P25 give the unit (from) and talkgroup or unit (to) IDs.
Trunked systems are not followed (phase 2).

## SCANNER.CSV

A text file, one channel a line, written in any text editor or
spreadsheet (saved as CSV), at `\IC-705\SCANNER.CSV`:

    # comments start with #; blank lines are skipped
    FREQUENCY,MODE,NAME,GROUP,PRIORITY,LOCKOUT
    155.100000,FM,County Fire Disp,FIRE,1,0
    155.200000,FM,Fire Tac 2,FIRE
    460.100000,P25,Police North,POLICE,0,0
    460.300000,DMR,Police Tac,POLICE,0,1
    162.550000,FM,Weather,WX
    151.100000,AM,"Ops, Yard",OTHER

(the frequencies above are made up.)

| column | |
|---|---|
| FREQUENCY | MHz, up to 6 decimals (`155.475`); or Hz without a point (`155475000`). Must be one the receiver covers |
| MODE | `FM` (also `NFM`), `AM`, `P25`, `DMR`, `NXDN` (9600), `NXDN-N` (4800, also `NXDN48`), `DV` (also `D-STAR`, `DSTAR`), `YSF`; any capitals |
| NAME | up to 16 characters (more are cut); in double quotes if it has a comma, `""` for a quote |
| GROUP | up to 10 characters, kept in capitals; empty is OTHER; at most 8 groups |
| PRIORITY | `1`, `Y`, `YES`: the priority channel (the first such one is used); `0`, `N`, `NO` or empty: not |
| LOCKOUT | `1`, `Y`, `YES`: locked out (not scanned until UNLOCK); `0`, `N`, `NO` or empty: not |

PRIORITY and LOCKOUT may be left off the line. The header line (it starts
with FREQUENCY) is optional and skipped. At most 200 channels and 64 KB;
a line longer than 160 characters is skipped. A line that is not right
(a bad frequency, a mode not listed, a ninth group, a bad flag) is skipped
and counted: the page says how many (`8 ch, 5 groups, 1 bad`), and the
radio's log names the first ones.

## The heard log

Each reception is a line in `\IC-705\SCANLOG.CSV`, written a few seconds
later. Past 64 KB the file becomes `SCANLOG1.CSV` (an older one deleted)
and a new SCANLOG.CSV begins, so the log never takes more than about
128 KB.

    utc,uptime_s,frequency_mhz,mode,group,name,seconds,unit_id,to_id,to_group,encrypted
    2026-12-16T14:47:04Z,129,460.100000,P25,POLICE,"Police North",1,1234567,100,1,0

`utc` is empty without the GPS's time; `uptime_s` is the radio's seconds
since it started; `unit_id`, `to_id`, `to_group` (1: a talkgroup) are
empty when the decoder gave none; `encrypted` is 1 for a call the decoder
flagged encrypted (never decoded). The log may hold what you heard: treat
it as private (release and setup tools never pack or overwrite
SCANNER.CSV or the logs).

## Memory

The scanner's list, its state and the log's buffer (about 7 KB) come from
the heap while it runs and are given back when it stops; a few hundred
bytes stay in RAM (the page's labels and the reception being logged).

## The code

| file | |
|---|---|
| `src/app/scanner.c` | the list file, the scan, the log line (no card, no radio: host tests `src/tests/test_scanner.c`) |
| `src/app/scanner_log.c` | the log appended and turned over (tested on a FAT16 image) |
| `src/app/scanner_file.c` | the remote task: SCANNER.CSV read, the log written, the heap block |
| `src/app/scanner_ui.c` | the page, the chip, the scan driven from the GUI task |

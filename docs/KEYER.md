# CW keyer memories (MENU > DIGITAL > KEYER)

Eight CW messages, M1..M8, with contest fields filled in from the
contact, for a contest or Field Day run. PC-tested only: nothing here has
run on a radio yet, and **nothing here transmits yet** (see Transmit).

## The page

    > M1  CQ TEST N0CALL TEST
      M2  K1ABC 599 001
      ...
    [CALL K1ABC] [NR 001] [RST 599] [CUT off] [SEND]  [LOAD] [SAVE]
    TX: Transmit OFF (SET > Function > Transmit)
    KEYER.TXT: 8 memories read, 0 lines skipped

Each row is the memory as it would be sent now; one that cannot be made
says why (an empty field, a character CW cannot send). A touch or MULTI
picks a memory. CALL (their call) and NR (the serial number) are typed;
RST steps 599, 579, 559, 339; CUT steps off, `0=T 9=N`, all (1..9, 0 as
A U V 4 E 6 B D N T). MYCALL is SET > My Station's FT8 call (or the
D-STAR call), GRID its grid; EXCH, NAME, CLASS and SECT are not on the
page yet, so a memory with them says "a field it needs is empty".

## The file: `\SHACKBOX\CONFIG\KEYER.TXT`

One memory a line, written on a PC:

    # my contest memories
    1=CQ TEST {MYCALL} TEST
    2={CALL} {RST} {NR}
    3=TU {MYCALL}

`N=` (1..8) then the text, up to 63 characters, with the fields
`{MYCALL} {CALL} {RST} {NR} {EXCH} {NAME} {CLASS} {SECT} {GRID}`. `#`
lines and blank lines are skipped; a memory not in the file keeps the
library's contest default. Read when the page opens and by LOAD; SAVE
writes all eight out (a start for your own file). The text is checked by
the library (shackbox-modes `sbx_kmem_set`): a line it refuses is counted
as skipped.

## Transmit

This firmware has **no CW keying path yet**: in CW the transmitter puts
out a steady carrier for as long as it is on (`src/dsp/tx.c`), and
nothing turns it on and off per element (the KEY jack's driver or a DSP
gate is bench work still to do). So SEND makes the message and asks
tx_guard: with Transmit OFF the answer is Transmit OFF; with it ON, "TX
locked" (`tx_guard_feature`). It never keys.

`kmem_send()` (`src/app/kmem.c`) is the only way a memory can go out.
When the keying path exists it will ask by `radio_tx_ask(seconds,
TXG_SRC_CW)` and nothing else, so the Transmit switch, the Max TX Power
ceiling, the SWR trip, the time-out timer, CW's key-down limit and the
automatic-transmit watchdog all hold. `tools/test_tx_paths.py` checks
it: the keyer's files name no transmit entry point outside
`kmem_send()`, Transmit OFF refuses there first, only `TXG_SRC_CW` may be
asked, and nothing else calls `kmem_send()`. `tests/test_kmem.c` checks
the file's lines and that SEND is refused with Transmit OFF and ON.

## Not done

- The CW keying path itself (element timing to the transmitter), and
  with it SEND: a radio change, to be built and bench-checked first.
- Editing a memory on the radio (the on-screen keyboard has no braces
  and takes 16 characters): edit KEYER.TXT on a PC.
- EXCH, NAME, CLASS, SECT on the page; NR counting up after a QSO (with
  the contest page's log).

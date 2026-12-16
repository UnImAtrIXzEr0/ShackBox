# The simulator's SD card

What is in this folder goes onto the simulator's card each time it starts
(docs/SIMULATOR.md), as the radio's card has it: `IC-705/` here is
`\IC-705\` there. Put in what a page reads (`MEMORY.CSV`, `MPAD.CSV`,
`DTMF.CSV`, `HOME.CSV`, `LAYOUT.JSN`, `SETTINGS.BIN`, `SPLASH.BMP` ...). The
repository's `card/WORLD.MAP` goes in too unless `IC-705/` has its own.

The card is made fresh in memory at every start: what the simulator writes
(settings, memories) does not come back to this folder.

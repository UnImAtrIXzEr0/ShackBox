/* Is this IC-705 an export (E) or a Japanese (J) radio? (radio_region.c)
 *
 * Read at start, never written: nothing here writes the EEPROM or the
 * flash. Two records, from the observed behaviour of the stock radio:
 *   - the sub-CPU's program version, in the block it reports at start
 *     (drivers/sublink.c): "120E00101E00" on an E radio, its region letter
 *     at 0x06 and again at 0x0C; a J radio's is expected to say 'J' there
 *     (inferred, not yet seen on a J radio). The primary record.
 *   - the tag the stock firmware keeps in the EEPROM at 0x3FCC0..0x3FCCF,
 *     "SX4075 V4.51-E00" ("-J00" on a J radio), its letter at 0x3FCCD. The
 *     second record. A stock reset can leave "Partial" or "VFO Rst" there
 *     until the next stock start: then it has no letter.
 *   - for the log only: the radio's destination code, the sub-CPU's
 *     0x00..0x02 and the stock firmware's copy at EEPROM 0x3FC81..0x3FC84.
 * The radio's serial number (EEPROM 0x3FF50..) is never read.
 *
 * What is done (radio_region_decide):
 *   sub-CPU \ tag    E           J              none
 *   E                E           held, JP       E
 *   J                held, JP    JP             JP
 *   other letter     held        JP             held
 *   no report        held        held, JP       held
 * JP: tx_guard_set_radio_jp(), Japan's band plan until power-off. Held:
 * tx_guard_hold(TXG_HOLD_STUCK), every keying refused until power-off.
 * Any J seen locks Japan's plan as well (it only ever narrows). E: nothing
 * changes. Until then (from radio_region_begin) transmit is held too. */
#ifndef RADIO_REGION_H
#define RADIO_REGION_H

#include <stdint.h>

#define RADIO_REGION_JP   1             /* Japan's plan, locked */
#define RADIO_REGION_HOLD 2             /* every keying refused until power-off */

/* the sub-CPU's report: no whole block in this long after the start, and
 * the region is taken as not known */
#define RADIO_REGION_WAIT_MS 15000

/* EEPROM addresses (the stock firmware's linear ones, drivers/eeprom.h) */
#define RADIO_REGION_EE_TAG  0x3FCC0    /* 16 bytes */
#define RADIO_REGION_EE_CODE 0x3FC81    /* 4 bytes */

/* the sub-CPU's region letter from its block @regs: 'E' or 'J'; '?' for
 * anything else (no version there, or its two letters disagree) */
int radio_region_sub_letter(const uint8_t *regs);
/* the EEPROM tag's letter: 'E' or 'J' for "SX4075 Vd.dd-E.."/"-J..";
 * 0 for anything else ("Partial", "VFO Rst", blank, garbage) */
int radio_region_tag_letter(const uint8_t *tag);
/* @sub: radio_region_sub_letter's, or 0 for no report; @tag: as
 * radio_region_tag_letter's (0 also for an EEPROM not read). RADIO_REGION_*
 * bits: 0 for an E radio. */
int radio_region_decide(int sub, int tag);

/* what was read and decided, for the console and the screen */
struct radio_region {
    int state;                          /* 0 waiting, 1 decided, 2 decided, no report in time */
    int sub;                            /* the sub-CPU's letter ('E' 'J' '?'), 0 no report */
    char sub_ver[13];                   /* its version, 0x03..0x0E, '.' for unprintable */
    uint8_t sub_code[3];                /* its 0x00..0x02 */
    int ee_tag;                         /* 0 the EEPROM tag read, -1 not */
    char tag[17];                       /* the EEPROM tag, '.' for unprintable */
    int tag_letter;                     /* radio_region_tag_letter's */
    int ee_code_ok;                     /* 1 the code below read */
    uint8_t ee_code[4];                 /* EEPROM 0x3FC81..0x3FC84 */
    int verdict;                        /* RADIO_REGION_* */
};
const struct radio_region *radio_region_get(void);

/* the app at start, before any task can key: transmit held until known */
void radio_region_begin(void);
/* the gui task, every 100 ms: @ms since the start. Reads and decides once
 * the sub-CPU has reported (or RADIO_REGION_WAIT_MS passed); then nothing. */
void radio_region_poll(uint32_t ms);

/* "E (export)", "J (Japan)", "not known: transmit off", "checking" */
void radio_region_line(char *out, int size);
/* the console's "region": its lines, each ending "\n" */
void radio_region_report(char *out, int size);

#endif

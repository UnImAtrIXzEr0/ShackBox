/* The DSP's files from the SD card (dsp_files.c): \IC-705\FPGA.BIN, the
 * FPGA's bitstream, as it is in the image flash after its 8-byte tag
 * (tools/dsp_split.py cuts it from a flash dump); \IC-705\DSPPROG.BIN, a
 * whole SHARC program behind its boot kernel: ours (src/dsp,
 * tools/sharc/build_dsp.py), or stock's. A file that is not there: from
 * the flash. */
#ifndef DSP_FILES_H
#define DSP_FILES_H

#include "dsp.h"

/* remote task, card open (and the settings read): @want_ours 1, SET >
 * Function > FPGA says Open705 (test), reads FPGATEST.BIN if it is there
 * instead of FPGA.BIN; 0 leaves it (only looks whether it is there) */
void dsp_files_load(int want_ours);
/* dsp task: waits (at most @ms) until dsp_files_load() is done, then the
 * files it found, 0 for one it did not */
void dsp_files_wait(uint32_t ms, const struct dsp_image **fpga, const struct dsp_image **prog);
/* remote task: \IC-705\@name (an FPGA image on trial, "fpga try") read
 * into FPGA.BIN's buffer, which is not needed once the FPGA is configured
 * at start-up; 0 if it is not there or too big */
const struct dsp_image *dsp_files_fpga(const char *name);
/* Open705's FPGA design, \IC-705\FPGATEST.BIN, read at start with the
 * others when asked (dsp_files_load @want_ours), into FPGA.BIN's buffer:
 * the radio starts on it then (app/main.c, app/fpga_choice.h), and
 * FPGA.BIN is not read (dsp_files_wait gives no FPGA image: stock's comes
 * from the flash); 0 if not read */
const struct dsp_image *dsp_files_ours(void);
/* 1: FPGATEST.BIN was on the card at start, read or not */
int dsp_files_ours_present(void);

#endif

/* Every name on the SD card in one place (docs/SD_LAYOUT.md). No other
 * source spells a card file or folder name: it uses these
 * (tools/test_sd_paths.py checks). FAT here is 8.3 only (fat.c): a name
 * is at most 8 characters, a dot and 3. Names a module makes up (a
 * picture's SSTV0001.BMP, a message's MSG00042.TXT) are made by that
 * module's name function in the folder named here. */
#ifndef SD_PATHS_H
#define SD_PATHS_H

#define SDP_OLD_HOME "IC-705"           /* \IC-705: the programs, the settings, what tools put there */

/* "\IC-705" and "\IC-705\NAME", for the screen and the log */
#define SDP_OLD_PATH     "\\" SDP_OLD_HOME
#define SDP_IN_OLD(name) SDP_OLD_PATH "\\" name

/* ---- in \IC-705, kept there: BOOT.BIN's hook, the stock firmware and
 * the tools (tools/ic705_update.py, release.py, shackbox_setup.py) look
 * for them there */
#define SDP_BOOT        "BOOT.BIN"      /* the boot stage, loaded by the hook */
#define SDP_APP         "APP.BIN"       /* the radio program */
#define SDP_DSPPROG     "DSPPROG.BIN"   /* the SHARC's program (dsp_files.c) */
#define SDP_FPGA        "FPGA.BIN"      /* the FPGA's design, cut from the radio's flash */
#define SDP_FPGATEST    "FPGATEST.BIN"  /* Open705's FPGA design, on trial */
#define SDP_SETTINGS    "SETTINGS.BIN"  /* settings.c: written in turn with SETTINGS.BAK */
#define SDP_SETTINGS_B  "SETTINGS.BAK"
#define SETTINGS_COPY   "SETBAK.BIN"    /* SET > SD Card's copy */
#define SDP_EEPR705     "EEPR705.BIN"   /* eebackup.c: the two EEPROMs, and their notes */
#define SDP_EEPR706     "EEPR706.BIN"
#define SDP_EEPROM_TXT  "EEPROM.TXT"
#define SDP_EECHECK     "EECHECK.TXT"
#define WIFI_FILE       "WIFI.TXT"      /* wifi.c */
#define SDP_LOG0        "LOG.TXT"       /* log_card.c: the log, LOG1..3 the older parts */
#define SDP_LOG1        "LOG1.TXT"
#define SDP_LOG2        "LOG2.TXT"
#define SDP_LOG3        "LOG3.TXT"
#define MEM_FILE        "MEMORY.CSV"    /* memory.c */
#define MPAD_FILE       "MPAD.CSV"      /* mpad.c */
#define DTMF_FILE       "DTMF.CSV"      /* dtmf.c */
#define HOME_FILE       "HOME.CSV"      /* home.c */
#define RPT_FILE        "RPT.CSV"       /* rpt_file.c, read only */
#define DMM_FILE        "DMM.TXT"       /* dmm.c: HOST= and PORT=, read only */
#define CALL_LOG_FILE   "CALLLOG.BIN"   /* call_log.c: the RX HISTORY */
#define IDS_FILE        "IDS.BIN"       /* ids.c: the DMR ID database, read only */
#define LAYOUT_FILE     "LAYOUT.JSN"    /* ui_cmd.c: the main screen's layout, read only */
#define SDP_SAT_DIR     "SAT"           /* sat_trk.c, read only: */
#define SDP_SAT_TLE     "TLE.TXT"
#define SDP_SAT_SATS    "SATS.TXT"

/* ---- what is seen, swapped or kept: \IC-705 has them on an older card */
#define SPLASH_NAME     "SPLASH.BMP"    /* splash.c: the start screen */
#define WMAP_FILE       "WORLD.MAP"     /* world_file.c: the world map page */
#define SSTV_DIR        "SSTV"          /* sstv_rx.c: pictures received */
#define REC_DIR         "REC"           /* rec.c: recordings */
#define PIC_DIR         "PICTURE"       /* pic.c: D-STAR pictures and data */
#define NAVTEX_DIR      "NAVTEX"        /* navtex_rx.c: messages */
#define BBS_DIR         "BBS"           /* bbs_card.c: the BBS's mail */
#define DMM_DIR         "DMM"           /* dmm.c: the meter's logs, a file a day */
#define SDP_DMM_NOTIME  "NOTIME.CSV"    /* dmm_stat.c: a day's log with no clock */

#endif

/* Every name on the SD card in one place (docs/SD_LAYOUT.md). No other
 * source spells a card file or folder name: it uses these
 * (tools/test_sd_paths.py checks). FAT here is 8.3 only (fat.c): a name
 * is at most 8 characters, a dot and 3. Names a module makes up (a
 * picture's SSTV0001.BMP, a message's MSG00042.TXT) are made by that
 * module's name function in the folder named here. */
#ifndef SD_PATHS_H
#define SD_PATHS_H

#include <stdint.h>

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
#define CHIRP_FILE      "CHIRP.CSV"     /* chirp_file.c: MENU > MEMORY's CHIRP import and export, private */
#define SCAN_FILE       "SCANNER.CSV"   /* scanner_file.c: SCAN > SCANNER's channel list, read only, private */
#define SCAN_LOG        "SCANLOG.CSV"   /* scanner_log.c: what the scanner heard, private */
#define SCAN_LOG_OLD    "SCANLOG1.CSV"  /* ... its older part */
#define EMG_NETS_FILE   "EMNETS.CSV"    /* emg_card.c: MENU > DIGITAL > EMERGENCY's nets, the operator's; read only, private */
#define EMG_BATT_FILE   "EMBATT.CSV"    /* emg_card.c: ... the battery's voltage table, the operator's; read only */
#define EMG_LOG_FILE    "EMLOG.TXT"     /* emg_card.c: ... the net log, a line an entry, appended; private */
#define EMG_ADIF_FILE   "EMLOG.ADI"     /* emg_card.c: ... the same entries as ADIF, appended; private */
#define MPAD_FILE       "MPAD.CSV"      /* mpad.c */
#define DTMF_FILE       "DTMF.CSV"      /* dtmf.c */
#define HOME_FILE       "HOME.CSV"      /* home.c */
#define RPT_FILE        "RPT.CSV"       /* rpt_file.c, read only */
#define DMM_FILE        "DMM.TXT"       /* dmm.c: HOST= and PORT=, read only */
#define CALL_LOG_FILE   "CALLLOG.BIN"   /* call_log.c: the RX HISTORY */
#define IDS_FILE        "IDS.BIN"       /* ids.c: the DMR ID database, read only */
#define LAYOUT_FILE     "LAYOUT.JSN"    /* ui_cmd.c: the main screen's layout, read only */
#define LANG_CARD_NAME  "LANG.TXT"      /* lang_card.c: the screen's words in another language, read only */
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
#define POTA_DIR        "POTA"          /* pota_card.c: POTA/SOTA's logs, A/H<yymmdd>.ADI (pota.h), private */
#define POTA_QUEUE_FILE "SPOTQ.TXT"     /* pota_card.c: the self-spot queue */
#define SDP_POTASPOT    "POTASPOT.JSN"  /* pota_card.c: the spot lists, read only */
#define SDP_SOTASPOT    "SOTASPOT.JSN"
#define FOX_DIR         "FOX"           /* fox_card.c: fox hunts' tracks, FOXnnnn.CSV, private */
#define ACARS_DIR       "ACARS"         /* acars_rx.c: aircraft messages heard, private (SDP_ACARS) */
#define ACARS_FILE      "ACARS.TXT"     /* acars_rx.c: the messages, appended; ACARS1.TXT the older part */
#define ACARS_FILE_OLD  "ACARS1.TXT"

/* ---- \SHACKBOX: what is seen, swapped or kept, one folder a kind
 * (sd_paths.c). The folders are made at start (sdp_start); a kind is read
 * from its new folder first, then from its old place (an older card's, or
 * one written when the new folder could not be made); new files go to the
 * new folder when it is there, else to the old place as before. Nothing
 * on the card is moved or renamed. Only the task that owns the card (the
 * remote task) calls these, but for sdp_ready and sdp_path. */
#define SDP_NEW_HOME    "SHACKBOX"
#define SDP_NEW_PATH    "\\" SDP_NEW_HOME
#define SDP_D_MAPS      "MAPS"          /* WORLD.MAP; street maps later */
#define SDP_D_SPLASH    "SPLASH"        /* SPLASH.BMP */
#define SDP_D_SSTV      "SSTV"
#define SDP_D_RECORD    "RECORD"
#define SDP_D_PICTURE   "PICTURE"
#define SDP_D_NAVTEX    "NAVTEX"
#define SDP_D_BBS       "BBS"
#define SDP_D_ACARS     "ACARS"
#define SDP_PACK        "PACK.TXT"      /* a pack's manifest (pack.h) */

enum sdp_kind {                         /* each a folder in \SHACKBOX; its old place */
    SDP_MAPS,                           /* old place: \IC-705 itself */
    SDP_SPLASH,                         /* old place: \IC-705 itself */
    SDP_SSTV,                           /* \IC-705\SSTV */
    SDP_RECORD,                         /* \IC-705\REC */
    SDP_PICTURE,                        /* \IC-705\PICTURE */
    SDP_NAVTEX,                         /* \IC-705\NAVTEX */
    SDP_BBS,                            /* \IC-705\BBS */
    SDP_ACARS,                          /* \IC-705\ACARS */
    SDP_KINDS
};

enum { SDP_AT_NEW, SDP_AT_OLD, SDP_AT_WRITE };

/* At start, once the card is open (main.c card_ready): \SHACKBOX and each
 * kind's folder made where missing; a card that has them is not written.
 * 0, or the first failure's E_ code: one W line in the log, that folder
 * and those after it not made (their kinds stay in the old places), the
 * rest not tried, so a failing card costs one time-out at most. */
int sdp_start(void);
/* kind @k's new folder was there after sdp_start (any task) */
int sdp_ready(int k);
/* kind @k's new folder, its old one (\IC-705 itself for MAPS and SPLASH):
 * 0 and *@dir, E_NOFILE if not there, E_NOCARD with no card */
int sdp_new_dir(int k, uint32_t *dir);
int sdp_old_dir(int k, uint32_t *dir);
/* the folder a new file of kind @k goes to: the new one if it is there,
 * else the old one, made (@date, @time) if missing, as before \SHACKBOX */
int sdp_write_dir(int k, uint16_t date, uint16_t time, uint32_t *dir);
/* file @name of kind @k: in the new folder, else the old: its folder,
 * first cluster and size; E_NOFILE in neither */
int sdp_find(int k, const char *name, uint32_t *dir, uint32_t *cluster, uint32_t *size);
/* @fn for each entry of kind @k's new folder, then its old one: 0 if one
 * was listed, E_NOFILE if neither is there. A name in both comes twice. */
int sdp_each(int k, void (*fn)(const char *name, uint32_t size, int is_dir, void *ctx), void *ctx);
/* "\SHACKBOX\RECORD" (SDP_AT_NEW), "\IC-705\REC" (SDP_AT_OLD), or where
 * new files go as sdp_start left it (SDP_AT_WRITE), into @out; any task */
int sdp_path(int k, int at, char *out, int size);

#endif

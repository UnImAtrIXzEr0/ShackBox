/* The MENU pages and the way back from each: see menu_nav.h */
#include "dials.h"
#include "input.h"
#include "keys.h"
#include "menu_nav.h"

const char *const menu_set_groups[MENU_SET_N] = {
    "Tone Control/TBW", "Function", "My Station", "DV Set", "DV Repeater Monitor Set",
    "QSO/RX Log", "Connectors", "Display", "Time Set", "Bluetooth Set", "WLAN Set", "SD Card", "Others",
    "Battery",                          /* not stock's: charging while on, what the charger measures */
    "DV Modes",                         /* not stock's: DMR, YSF, P25, NXDN, M17 (P_DVM) */
    /* not stock's: upstream's "My Station" (the DV modes' call sign and
     * IDs, P_MYST); stock's "My Station" above is ours (P_STATION) */
    "DV My Station",
};

const struct menu_digi menu_digi_modes[MENU_DIGI_N] = {
    { "FT8", "receive; send locked", P_FT8 },
    { "CW", "decoder", P_CW },
    { "RTTY", "decoder", P_RTTY },
    { "PSK", "PSK31/PSK63 receive", P_PSK },
    { "WSPR", "receive, 2 min slots", P_WSPR },
    { "APRS", "receive, 144.390", P_APRS },
    { "BBS", "monitor, mail; TX locked", P_BBS },
    { "HELL", "Feld Hell receive", P_HELL },
    { "SSTV", "Martin receive; send locked", P_SSTV },
    { "HOME", "DTMF to Wi-Fi; receive only", P_HOME },
    { "CLOCK", "world map, gray line, heard", P_WORLD },
    { "DMM", "multimeter via Wi-Fi bridge", P_DMM },
    { "NAVTEX", "518 / 490 / 4209.5 kHz receive", P_NAVTEX },
    { "SAT", "passes, sky plot, Doppler; RX only", P_SAT },
    { "SCOUT", "FT8 band watch on the map; RX only", P_SCOUT },
};

/* SET's groups and what each opens */
static const enum page set_opens[MENU_SET_N] = {
    [SET_TONE] = P_TONE, [SET_FUNC] = P_FUNC, [SET_STATION] = P_STATION, [SET_DVSET] = P_DVSET,
    [SET_DVRPT] = P_DVRPT, [SET_LOG] = P_LOG, [SET_CONN] = P_CONN, [SET_DISP] = P_DISP,
    [SET_TIME] = P_TIME, [SET_BT] = P_BT, [SET_WLAN] = P_WLAN, [SET_SD] = P_SD, [SET_OTHERS] = P_OTHERS,
    [SET_BATT] = P_BATT, [SET_DVM] = P_DVM, [SET_MYST] = P_MYST,
};

enum page menu_nav_set_page(int group)
{
    return group >= 0 && group < MENU_SET_N ? set_opens[group] : P_NONE;
}

/* the SET group opening @p, -1 none */
static int set_group_of(enum page p)
{
    for (int i = 0; i < MENU_SET_N; i++)
        if (p != P_NONE && set_opens[i] == p)
            return i;
    return -1;
}

static int digi_row_of(enum page p)
{
    for (int i = 0; i < MENU_DIGI_N; i++)
        if (p != P_NONE && menu_digi_modes[i].page == p)
            return i;
    return -1;
}

enum page menu_nav_back(enum page p)
{
    if (p == P_WORLD)                   /* the world map: straight back to the radio */
        return P_NONE;
    if (set_group_of(p) >= 0)
        return P_SET;
    if (digi_row_of(p) >= 0)
        return P_DIGI;
    switch (p) {
    case P_SET:
    case P_MEM: case P_SCAN: case P_METER: case P_SWR: case P_MPAD: case P_AUDIO: case P_REC:
        return P_MENU1;
    case P_DIGI:
    case P_GPS: case P_CS: case P_DVMEM: case P_REPLY: case P_DTMF: case P_PIC: case P_HOTSPOT:
        return P_MENU2;
    case P_REF:
        return P_FUNC;
    case P_DVMODE:
        return P_DVM;
    default:                            /* MENU's two pages, QUICK MENU: closed */
        return P_NONE;
    }
}

int menu_nav_back_row(enum page p)
{
    enum page to = menu_nav_back(p);

    if (to == P_SET)
        return set_group_of(p);
    if (to == P_DIGI)
        return digi_row_of(p);
    return -1;                          /* MENU's tiles, the radio, or as it was (P_REF, P_DVMODE) */
}

int menu_nav_region(int jp, int j_radio, int may_us, const char **value, int *touch, const char **note)
{
    *note = 0;
    if (j_radio) {
        *value = "Japan (locked)";
        *touch = MENU_REGION_NOTE;
        *note = "TX Band Plan: locked\na J radio keeps Japan's";
        return 1;
    }
    if (!jp) {
        *value = "US";
        *touch = MENU_REGION_TO_JP;     /* narrowing: from anywhere */
        return 0;
    }
    *value = "Japan";
    if (may_us) {
        *touch = MENU_REGION_TO_US;
        return 0;
    }
    *touch = MENU_REGION_NOTE;          /* widening: as tx_guard says */
    *note = "US: from the USB console\nonly: tx region us";
    return 0;
}

const char *menu_nav_name(enum page p)
{
    static const char *const names[P_N] = {
        [P_NONE] = "none", [P_MENU1] = "MENU 1", [P_MENU2] = "MENU 2", [P_SET] = "SET",
        [P_QUICK] = "QUICK MENU", [P_GPS] = "GPS", [P_TIME] = "TIME SET", [P_FUNC] = "FUNCTION",
        [P_REF] = "REF ADJUST", [P_WLAN] = "WLAN SET", [P_BATT] = "BATTERY", [P_MEM] = "MEMORY",
        [P_SCAN] = "SCAN", [P_FT8] = "FT8", [P_BT] = "BLUETOOTH SET", [P_OTHERS] = "OTHERS",
        [P_DISP] = "DISPLAY", [P_METER] = "METER", [P_SWR] = "SWR", [P_SD] = "SD CARD",
        [P_DIGI] = "DIGITAL", [P_CW] = "CW", [P_RTTY] = "RTTY", [P_APRS] = "APRS", [P_MPAD] = "MPAD",
        [P_LOG] = "QSO/RX LOG", [P_STATION] = "MY STATION", [P_TONE] = "TONE CONTROL/TBW",
        [P_CONN] = "CONNECTORS", [P_AUDIO] = "AUDIO", [P_REC] = "RECORD", [P_DVM] = "DV MODES",
        [P_DVMODE] = "DV MODE", [P_CS] = "CS", [P_DVMEM] = "DV MEMORY", [P_DVSET] = "DV SET",
        [P_DVRPT] = "DV REPEATER MONITOR", [P_REPLY] = "DV AUTO REPLY", [P_DTMF] = "DTMF",
        [P_PIC] = "PICTURE", [P_HOTSPOT] = "HOTSPOT", [P_BBS] = "BBS", [P_HELL] = "HELL",
        [P_SSTV] = "SSTV", [P_HOME] = "HOME", [P_WSPR] = "WSPR", [P_MYST] = "DV MY STATION",
        [P_WORLD] = "CLOCK", [P_DMM] = "DMM", [P_PSK] = "PSK", [P_NAVTEX] = "NAVTEX", [P_SAT] = "SAT", [P_SCOUT] = "SCOUT",
    };

    return (unsigned)p < P_N && names[p] ? names[p] : "?";
}

int menu_nav_radios(int type, int id)
{
    return (type == INPUT_DIAL && id == DIAL_AF) || (type == INPUT_KEY && id == KEY_AF_PUSH);
}

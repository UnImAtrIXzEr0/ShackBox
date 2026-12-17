/* The screen's words' ids (lang.h): made by tools/lang.py gen from
 * ui/lang/en.txt. Do not edit; change en.txt and run it again. */
#ifndef STR_ID_H
#define STR_ID_H

/* STR_NONE: no string (""), for a table's gaps; not in a language file */
enum str_id {
    STR_NONE,
    STR_LANG_NAME,
    STR_BANDPOP_BAND,
    STR_ENTRY_DEL,
    STR_ENTRY_ENT,
    STR_ENTRY_SPACE,
    STR_FUNCPOP_FUNCTION,
    STR_MODEPOP_SOFT,
    STR_MODEPOP_SHARP,
    STR_MODEPOP_MODE,
    STR_MODEPOP_SHAPE,
    STR_SCOPE_FIX,
    STR_SCOPE_CENTER,
    STR_SCOPE_CENTER_2,
    STR_SCOPE_CENTER_3,
    STR_SCOPE_REF_DB,
    STR_SCOPE_GRID_DB,
    STR_SCOPE_DB_REF,
    STR_SCOPE_GRID_DB_2,
    STR_SCOPE_AUTO,
    STR_SCOPE_PEAK,
    STR_SCOPE_SPECTRUM_SCOPE,
    STR_SCOPE_NO_SCOPE_DATA,
    STR_SVIEW_SP_WF,
    STR_SVIEW_SPEC,
    STR_SVIEW_WF,
    STR_SVIEW_3D,
    STR_SPAN_WIDTH_MULTI_FINE,
    STR_SPAN_WIDTH_MULTI_1_2,
    STR_SPAN_SPAN,
    STR_SPAN_CENTER,
    STR_SPAN_FIX,
    STR_SPAN_STOP,
    STR_SPAN_START,
    STR_SPAN_FULL,
    STR_SPAN_DEL,
    STR_SPAN_ENT,
    STR_STATUS_TX,
    STR_STATUS_TEST_FPGA,
    STR_VIEWPOP_SCOPE_VIEW,
    STR_N
};

/* the English, for gcc's format checks (tr() in lang.h); not stored */
#define STR_NONE_EN ""
#define STR_LANG_NAME_EN "English"
#define STR_BANDPOP_BAND_EN "BAND"
#define STR_ENTRY_DEL_EN "DEL"
#define STR_ENTRY_ENT_EN "ENT"
#define STR_ENTRY_SPACE_EN "SPACE"
#define STR_FUNCPOP_FUNCTION_EN "FUNCTION"
#define STR_MODEPOP_SOFT_EN "SOFT"
#define STR_MODEPOP_SHARP_EN "SHARP"
#define STR_MODEPOP_MODE_EN "MODE"
#define STR_MODEPOP_SHAPE_EN "SHAPE"
#define STR_SCOPE_FIX_EN "FIX"
#define STR_SCOPE_CENTER_EN "CENTER"
#define STR_SCOPE_CENTER_2_EN "<CENTER"
#define STR_SCOPE_CENTER_3_EN "CENTER>"
#define STR_SCOPE_REF_DB_EN "REF %s%ddB"
#define STR_SCOPE_GRID_DB_EN "Grid %s/%ddB"
#define STR_SCOPE_DB_REF_EN "%s/%ddB REF%s%d"
#define STR_SCOPE_GRID_DB_2_EN "Grid  %s/%ddB"
#define STR_SCOPE_AUTO_EN "AUTO"
#define STR_SCOPE_PEAK_EN "PEAK"
#define STR_SCOPE_SPECTRUM_SCOPE_EN "SPECTRUM SCOPE"
#define STR_SCOPE_NO_SCOPE_DATA_EN "NO SCOPE DATA"
#define STR_SVIEW_SP_WF_EN "SP+WF"
#define STR_SVIEW_SPEC_EN "SPEC"
#define STR_SVIEW_WF_EN "WF"
#define STR_SVIEW_3D_EN "3D"
#define STR_SPAN_WIDTH_MULTI_FINE_EN "WIDTH (MULTI)  FINE"
#define STR_SPAN_WIDTH_MULTI_1_2_EN "WIDTH (MULTI)  1-2-5"
#define STR_SPAN_SPAN_EN "SPAN"
#define STR_SPAN_CENTER_EN "CENTER"
#define STR_SPAN_FIX_EN "FIX"
#define STR_SPAN_STOP_EN "STOP"
#define STR_SPAN_START_EN "START"
#define STR_SPAN_FULL_EN "FULL"
#define STR_SPAN_DEL_EN "DEL"
#define STR_SPAN_ENT_EN "ENT"
#define STR_STATUS_TX_EN "TX"
#define STR_STATUS_TEST_FPGA_EN "TEST FPGA"
#define STR_VIEWPOP_SCOPE_VIEW_EN "SCOPE VIEW"

/* the keys' names, for the host tests only (not in the firmware) */
#ifdef LANG_KEY_NAMES
static const char *const lang_key_names[STR_N] = {
    "",
    "LANG_NAME",
    "BANDPOP_BAND",
    "ENTRY_DEL",
    "ENTRY_ENT",
    "ENTRY_SPACE",
    "FUNCPOP_FUNCTION",
    "MODEPOP_SOFT",
    "MODEPOP_SHARP",
    "MODEPOP_MODE",
    "MODEPOP_SHAPE",
    "SCOPE_FIX",
    "SCOPE_CENTER",
    "SCOPE_CENTER_2",
    "SCOPE_CENTER_3",
    "SCOPE_REF_DB",
    "SCOPE_GRID_DB",
    "SCOPE_DB_REF",
    "SCOPE_GRID_DB_2",
    "SCOPE_AUTO",
    "SCOPE_PEAK",
    "SCOPE_SPECTRUM_SCOPE",
    "SCOPE_NO_SCOPE_DATA",
    "SVIEW_SP_WF",
    "SVIEW_SPEC",
    "SVIEW_WF",
    "SVIEW_3D",
    "SPAN_WIDTH_MULTI_FINE",
    "SPAN_WIDTH_MULTI_1_2",
    "SPAN_SPAN",
    "SPAN_CENTER",
    "SPAN_FIX",
    "SPAN_STOP",
    "SPAN_START",
    "SPAN_FULL",
    "SPAN_DEL",
    "SPAN_ENT",
    "STATUS_TX",
    "STATUS_TEST_FPGA",
    "VIEWPOP_SCOPE_VIEW",
};
#endif

#endif

/* theme_set.c: Classic is the look before themes, colour for colour;
 * every built-in theme keeps the text readable and transmit unmistakable
 * (WCAG 2's contrast, worked out here in floating point, apart from the
 * firmware's integers); a .THM file read (comments, CRLF, a BOM, unknown
 * roles, bad lines and their numbers, roles left out) and written back;
 * a card theme that fails the contrast gets Classic's roles for it; cut
 * at every length, random bytes and random changes to a good file never
 * read past the end nor give a theme that fails the contrast */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "lib.h"
#include "../ui/theme_set.c"

/* theme.h, theme.c's tile table and the pages' literals as they were
 * before themes: Classic must be these */
static const uint32_t before[UI_ROLES] = {
    [UIR_BG0] = 0x06090E, [UIR_BG1] = 0x101620, [UIR_PANEL] = 0x111721, [UIR_PANEL_HI] = 0x1B2230,
    [UIR_KEY] = 0x161E2A, [UIR_KEY_HI] = 0x222C3C, [UIR_EDGE] = 0x2C3A4C, [UIR_EDGE_DIM] = 0x1E2632,
    [UIR_FG] = 0xECF0F5, [UIR_DIM] = 0x788494, [UIR_FAINT] = 0x404A5A, [UIR_CYAN] = 0x40CEEC,
    [UIR_AMBER] = 0xFFB840, [UIR_GREEN] = 0x60DC8C, [UIR_RED] = 0xF45048, [UIR_VIOLET] = 0x9678FF,
    [UIR_SELECT] = 0x0E6A80, [UIR_UNSEL] = 0x1C2533, [UIR_PRESSED] = 0x34445C,
    [UIR_POPUP] = 0x121824, [UIR_POPUP_HI] = 0x1E2838,
    [UIR_TILE + UIT_TOP] = 0x4A566C, [UIR_TILE + UIT_BOTTOM] = 0x161C26, [UIR_TILE + UIT_LIGHT] = 0x7C8AA2,
    [UIR_TILE + UIT_EDGE] = 0x020408, [UIR_TILE + UIT_PRESSED] = 0x5C6A84,
    [UIR_TILE_ON + UIT_TOP] = 0x4CA8F0, [UIR_TILE_ON + UIT_BOTTOM] = 0x144C9C,
    [UIR_TILE_ON + UIT_LIGHT] = 0xA8D8FF, [UIR_TILE_ON + UIT_EDGE] = 0x04183C,
    [UIR_TILE_ON + UIT_PRESSED] = 0x70BCF8,
    [UIR_TILE_ADJ + UIT_TOP] = 0xC88A28, [UIR_TILE_ADJ + UIT_BOTTOM] = 0x5C3C08,
    [UIR_TILE_ADJ + UIT_LIGHT] = 0xFFD890, [UIR_TILE_ADJ + UIT_EDGE] = 0x2C1C04,
    [UIR_TILE_ADJ + UIT_PRESSED] = 0xDCA040,
    [UIR_TILE_OFF + UIT_TOP] = 0x262E3A, [UIR_TILE_OFF + UIT_BOTTOM] = 0x12161E,
    [UIR_TILE_OFF + UIT_LIGHT] = 0x343C4A, [UIR_TILE_OFF + UIT_EDGE] = 0x020408,
    [UIR_TILE_OFF + UIT_PRESSED] = 0x262E3A,
    [UIR_METER] = 0x3C78DC, [UIR_METER_DARK] = 0x283240,
    [UIR_SCOPE_BG] = 0x000000, [UIR_SCOPE_FRAME] = 0x4A5058, [UIR_SCOPE_GRID] = 0x404040,
    [UIR_SCOPE_TRACE] = 0xCDCDDE, [UIR_SCOPE_TOP] = 0xF4F4FF, [UIR_SCOPE_PEAK] = 0xFF7028,
};

static double flin(int c)
{
    double v = c / 255.0;

    return v <= 0.04045 ? v / 12.92 : pow((v + 0.055) / 1.055, 2.4);
}

static double flum(uint32_t c)
{
    return 0.2126 * flin(c >> 16 & 0xFF) + 0.7152 * flin(c >> 8 & 0xFF) + 0.0722 * flin(c & 0xFF);
}

static double fcontrast(uint32_t a, uint32_t b)
{
    double x = flum(a) + 0.05, y = flum(b) + 0.05;

    return x > y ? x / y : y / x;
}

static void classic_is_before(void)
{
    int n;
    const struct ui_wf_stop *s = ui_wf_stops(UI_WF_BLUE, &n);
    static const struct ui_wf_stop old[] = {    /* scope.c's make_lut, before */
        { 0, 0x0C1490 }, { 60, 0x1A2CC8 }, { 110, 0x2A56EC }, { 160, 0x40B4F8 }, { 210, 0xB4F4FF }, { 255, 0xFFFFFF },
    };

    for (int i = 0; i < UI_ROLES; i++) {
        CHECK_EQ(ui_themes[UI_THEME_CLASSIC].c[i], before[i]);
        CHECK_EQ(ui_th[i], before[i]);          /* the colours in use before ui_theme_use */
    }
    CHECK_EQ(ui_themes[UI_THEME_CLASSIC].wf, UI_WF_BLUE);
    CHECK_EQ(ui_th_wf, UI_WF_BLUE);
    /* the tiles' shape before themes had one: theme.h's radius 7, raised
     * tiles, the lists' rows ruled off; every built-in theme keeps it */
    for (int t = 0; t < UI_THEMES_BUILT_IN; t++) {
        CHECK_EQ(ui_themes[t].radius, 7);
        CHECK_EQ(ui_themes[t].shape, UI_SHAPE_RAISED);
        CHECK_EQ(ui_themes[t].list, UI_LIST_LINES);
    }
    CHECK_EQ(ui_th_radius, 7);
    CHECK_EQ(ui_th_shape, UI_SHAPE_RAISED);
    CHECK_EQ(ui_th_list, UI_LIST_LINES);
    CHECK_EQ(n, 6);
    for (int i = 0; i < 6; i++) {
        CHECK_EQ(s[i].at, old[i].at);
        CHECK_EQ(s[i].c, old[i].c);
    }
    for (int w = 0; w < UI_WF_N; w++) {   /* each palette from 0 to 255, rising */
        s = ui_wf_stops(w, &n);
        CHECK_EQ(s[0].at, 0);
        CHECK_EQ(s[n - 1].at, 255);
        for (int i = 1; i < n; i++)
            CHECK(s[i].at > s[i - 1].at);
    }
}

/* the backgrounds text is drawn on, and the TX tag */
static const int text_bg[] = { UIR_BG0, UIR_BG1, UIR_PANEL, UIR_PANEL_HI, UIR_KEY, UIR_KEY_HI, UIR_POPUP,
                               UIR_POPUP_HI };
static const int tx_bg[] = { UIR_BG0, UIR_BG1, UIR_PANEL, UIR_PANEL_HI };

/* @t's text and transmit pass, by the floating-point formula */
static int passes(const struct ui_theme *t)
{
    int ok = 1, d = 0;

    for (unsigned i = 0; i < sizeof text_bg / sizeof text_bg[0]; i++)
        ok &= fcontrast(t->c[UIR_FG], t->c[text_bg[i]]) >= 4.5 - 0.02;
    for (unsigned i = 0; i < sizeof tx_bg / sizeof tx_bg[0]; i++)
        ok &= fcontrast(t->c[UIR_RED], t->c[tx_bg[i]]) >= 4.5 - 0.02;
    for (int sh = 0; sh <= 16; sh += 8)
        d += abs((int)(t->c[UIR_RED] >> sh & 0xFF) - (int)(t->c[UIR_FG] >> sh & 0xFF));
    return ok && d >= UI_MIN_TX_APART;
}

static void built_in_contrast(void)
{
    for (int n = 0; n < UI_THEMES_BUILT_IN; n++) {
        struct ui_theme t = ui_themes[n];

        CHECK(passes(&t));
        CHECK_EQ(ui_theme_check(&t), 0);        /* nothing to mend */
        CHECK(!memcmp(&t, &ui_themes[n], sizeof t));
        for (unsigned i = 0; i < sizeof text_bg / sizeof text_bg[0]; i++) {
            if (fcontrast(t.c[UIR_FG], t.c[text_bg[i]]) < 4.5)
                printf("theme %s: text on %s %.2f\n", ui_theme_key(n), ui_role_name(text_bg[i]),
                       fcontrast(t.c[UIR_FG], t.c[text_bg[i]]));
            CHECK(ui_contrast(t.c[UIR_FG], t.c[text_bg[i]]) >= UI_MIN_TEXT_CONTRAST);
        }
        for (unsigned i = 0; i < sizeof tx_bg / sizeof tx_bg[0]; i++)
            CHECK(ui_contrast(t.c[UIR_RED], t.c[tx_bg[i]]) >= UI_MIN_TX_CONTRAST);
        CHECK(t.wf < UI_WF_N);
        CHECK(strcmp(ui_theme_key(n), "card"));
    }
    CHECK_STR(ui_theme_key(UI_THEME_NIGHT), "night");
    CHECK_STR(ui_theme_key(UI_THEME_CARD), "card");
    CHECK_STR(ui_theme_key(-1), "card");
}

/* the integer ratio within 1 % of the floating-point one, over many pairs */
static void integer_contrast(void)
{
    uint32_t x = 12345;

    CHECK_EQ(ui_luminance(0), 0);
    CHECK_EQ(ui_luminance(0xFFFFFF), 65535);
    CHECK_EQ(ui_contrast(0, 0xFFFFFF), 2100);
    CHECK_EQ(ui_contrast(0xFFFFFF, 0), 2100);
    CHECK_EQ(ui_contrast(0x808080, 0x808080), 100);
    for (int i = 0; i < 20000; i++) {
        uint32_t a, b;
        double f;
        int k;

        x = x * 1103515245u + 12345u;
        a = x >> 8;
        x = x * 1103515245u + 12345u;
        b = x >> 8;
        f = fcontrast(a, b) * 100;
        k = ui_contrast(a, b);
        if (fabs(k - f) > f * 0.01 + 1)
            CHECK_EQ(k, (int)f);
    }
}

static struct ui_theme th;
static struct ui_thm_result res;

static int parse(const char *s)
{
    return ui_thm_parse(s, (int)strlen(s), &th, &res);
}

static void good_files(void)
{
    static const char file[] =
        "\xEF\xBB\xBF# a theme\r\n"
        "\r\n"
        "  Text = #FFFFFF  \r\n"
        "background=#000000 # black\r\n"
        "accent=#00ff80\r\n"
        "waterfall = amber\r\n"
        "sparkle=#123456\r\n"            /* a role this version does not have */
        "tile_off_pressed=#010203";      /* no line end */

    CHECK_EQ(parse(file), 0);
    CHECK_EQ(res.set, 5);
    CHECK_EQ(res.unknown, 1);
    CHECK_EQ(res.bad, 0);
    CHECK_EQ(res.first_bad, 0);
    CHECK_EQ(res.fixed, 0);
    CHECK_EQ(th.c[UIR_FG], 0xFFFFFF);
    CHECK_EQ(th.c[UIR_BG0], 0x000000);
    CHECK_EQ(th.c[UIR_CYAN], 0x00FF80);
    CHECK_EQ(th.c[UIR_TILE_OFF + UIT_PRESSED], 0x010203);
    CHECK_EQ(th.wf, UI_WF_AMBER);
    CHECK_EQ(th.c[UIR_RED], before[UIR_RED]);       /* not named: Classic's */
    CHECK_EQ(th.c[UIR_SCOPE_PEAK], before[UIR_SCOPE_PEAK]);

    /* LF only, bad lines counted, the first's number kept, the rest used */
    CHECK_EQ(parse("panel=#111111\nno equals here\ntext=#GGGGGG\ndata=#123\n=#123456\n"
                   "edge=\nwaterfall=pink\ngood=#00FF00 junk\ntext_dim=#808080\n"), 0);
    CHECK_EQ(res.set, 2);
    CHECK_EQ(res.bad, 7);
    CHECK_EQ(res.first_bad, 2);
    CHECK_EQ(th.c[UIR_PANEL], 0x111111);
    CHECK_EQ(th.c[UIR_DIM], 0x808080);
    CHECK_EQ(th.c[UIR_FG], before[UIR_FG]);
    CHECK_EQ(th.wf, UI_WF_BLUE);

    /* a line too long is bad */
    {
        char t[300];

        memset(t, ' ', sizeof t);
        memcpy(t, "text=#FFFFFF\n", 13);
        memcpy(t + 13, "data=#", 6);
        memset(t + 19, 'A', 200);
        t[219] = '\n';
        memcpy(t + 220, "good=#00FF00\n", 14);
        CHECK_EQ(parse(t), 0);
        CHECK_EQ(res.bad, 1);
        CHECK_EQ(res.first_bad, 2);
        CHECK_EQ(res.set, 2);
    }
}

/* the tile style: good values used; a bad value is a bad line and leaves
 * Classic's (the rest of the file still used); old firmware's way of
 * skipping them (an unknown name) is checked by the "sparkle" lines */
static void tile_style(void)
{
    CHECK_EQ(parse("text=#FFFFFF\nTile_Radius = 12 # rounder\ntile_shape=FLAT\nlist_style=tiles\n"), 0);
    CHECK_EQ(res.set, 4);
    CHECK_EQ(res.bad + res.unknown, 0);
    CHECK_EQ(th.radius, 12);
    CHECK_EQ(th.shape, UI_SHAPE_FLAT);
    CHECK_EQ(th.list, UI_LIST_TILES);
    CHECK_EQ(parse("tile_radius=0\ntile_shape=raised\nlist_style=lines\n"), 0);
    CHECK_EQ(th.radius, 0);                       /* square corners are a choice */
    CHECK_EQ(parse("tile_radius=16\n"), 0);
    CHECK_EQ(th.radius, UI_TILE_RADIUS_MAX);

    /* bad values: each line bad, each style Classic's, the colour used */
    CHECK_EQ(parse("tile_radius=17\ntile_radius=-1\ntile_radius=99\ntile_radius=007\ntile_radius=1x\n"
                   "tile_radius=\ntile_shape=round\ntile_shape=#123456\nlist_style=grid\n"
                   "list_style=tiles junk\naccent=#00FF80\n"), 0);
    CHECK_EQ(res.bad, 10);
    CHECK_EQ(res.first_bad, 1);
    CHECK_EQ(res.set, 1);
    CHECK_EQ(th.c[UIR_CYAN], 0x00FF80);
    CHECK_EQ(th.radius, ui_themes[UI_THEME_CLASSIC].radius);
    CHECK_EQ(th.shape, ui_themes[UI_THEME_CLASSIC].shape);
    CHECK_EQ(th.list, ui_themes[UI_THEME_CLASSIC].list);
    /* nothing but bad style lines: not a theme, Classic whole */
    CHECK_EQ(parse("tile_radius=40\nlist_style=grid\n"), -1);
    CHECK(!memcmp(&th, &ui_themes[UI_THEME_CLASSIC], sizeof th));
    /* a later bad value leaves the earlier good one */
    CHECK_EQ(parse("tile_radius=10\ntile_radius=50\n"), 0);
    CHECK_EQ(th.radius, 10);
    CHECK_EQ(res.bad, 1);

    /* out of range in a theme (not from a file): Classic's, nothing "fixed" */
    {
        struct ui_theme t = ui_themes[UI_THEME_PHOSPHOR];

        t.radius = 200;
        t.shape = 7;
        t.list = 9;
        CHECK_EQ(ui_theme_check(&t), 0);
        CHECK_EQ(t.radius, 7);
        CHECK_EQ(t.shape, UI_SHAPE_RAISED);
        CHECK_EQ(t.list, UI_LIST_LINES);
        CHECK(!memcmp(&t, &ui_themes[UI_THEME_PHOSPHOR], sizeof t));
    }
    CHECK_STR(ui_shape_name(UI_SHAPE_FLAT), "flat");
    CHECK_STR(ui_shape_name(99), "raised");
    CHECK_STR(ui_list_name(UI_LIST_TILES), "tiles");
    CHECK_STR(ui_list_name(-1), "lines");
}

static void not_themes(void)
{
    static char big[UI_THM_MAX + 2];

    CHECK_EQ(parse(""), -1);
    CHECK_EQ(parse("# nothing but a comment\n\n"), -1);
    CHECK_EQ(parse("sparkle=#123456\n"), -1);   /* no role this version knows */
    CHECK_EQ(ui_thm_parse("text=#FFFFFF\0\1\2", 15, &th, &res), -1);    /* binary */
    CHECK(!memcmp(&th, &ui_themes[UI_THEME_CLASSIC], sizeof th));
    CHECK_EQ(ui_thm_parse(0, 10, &th, &res), -1);
    memset(big, '#', sizeof big - 1);
    memcpy(big, "text=#FFFFFF\n", 13);
    CHECK_EQ(ui_thm_parse(big, UI_THM_MAX + 1, &th, &res), -1);
    CHECK(!memcmp(&th, &ui_themes[UI_THEME_CLASSIC], sizeof th));
    CHECK_EQ(ui_thm_parse(big, UI_THM_MAX, &th, &res), 0);
}

/* a card theme that fails the contrast: those roles Classic's */
static void contrast_mended(void)
{
    /* grey text on grey: the text and backgrounds Classic's */
    CHECK_EQ(parse("text=#777777\nbackground=#707070\naccent=#00FF00\n"), 0);
    CHECK(res.fixed & UI_FIX_TEXT);
    CHECK_EQ(th.c[UIR_FG], before[UIR_FG]);
    CHECK_EQ(th.c[UIR_BG0], before[UIR_BG0]);
    CHECK_EQ(th.c[UIR_CYAN], 0x00FF00);           /* the rest as the file says */
    CHECK(passes(&th));

    /* a dark red transmit on black: Classic's red */
    CHECK_EQ(parse("tx=#400000\n"), 0);
    CHECK_EQ(res.fixed, UI_FIX_TX);
    CHECK_EQ(th.c[UIR_RED], before[UIR_RED]);
    CHECK(passes(&th));

    /* transmit the same as the text: not unmistakable */
    CHECK_EQ(parse("tx=#ECF0F5\n"), 0);
    CHECK_EQ(res.fixed, UI_FIX_TX);
    CHECK_EQ(th.c[UIR_RED], before[UIR_RED]);

    /* white backgrounds, black text: readable, but Classic's red is not
     * on white: the backgrounds and text go back too */
    CHECK_EQ(parse("background=#FFFFFF\nbackground_top=#FFFFFF\npanel=#FFFFFF\npanel_top=#FFFFFF\n"
                   "key=#FFFFFF\nkey_top=#FFFFFF\npopup=#FFFFFF\npopup_top=#FFFFFF\ntext=#000000\n"
                   "tx=#FFC0C0\n"), 0);
    CHECK_EQ(res.fixed, UI_FIX_TX | UI_FIX_TEXT);
    CHECK(passes(&th));

    /* a dark red transmit on white that passes: kept */
    CHECK_EQ(parse("background=#FFFFFF\nbackground_top=#FFFFFF\npanel=#FFFFFF\npanel_top=#FFFFFF\n"
                   "key=#FFFFFF\nkey_top=#FFFFFF\npopup=#FFFFFF\npopup_top=#FFFFFF\ntext=#000000\n"
                   "tx=#C00000\n"), 0);
    CHECK_EQ(res.fixed, 0);
    CHECK_EQ(th.c[UIR_RED], 0xC00000);
    CHECK(passes(&th));
}

static void names(void)
{
    for (int i = 0; i < UI_ROLES; i++) {
        const char *n = ui_role_name(i);

        CHECK(n != 0);
        CHECK_EQ(ui_role_find(n, (int)strlen(n)), i);
        for (int k = 0; k < i; k++)
            CHECK(strcmp(n, ui_role_name(k)));
    }
    CHECK(ui_role_name(UI_ROLES) == 0);
    CHECK(ui_role_name(-1) == 0);
    CHECK_EQ(ui_role_find("TX", 2), UIR_RED);
    CHECK_EQ(ui_role_find("tx2", 3), -1);
    CHECK_EQ(ui_role_find("t", 1), -1);
    CHECK_STR(ui_wf_name(UI_WF_GREY), "grey");
    CHECK_STR(ui_wf_name(99), "blue");
}

static void round_trip(void)
{
    static char out[UI_THM_MAX];

    for (int n = 0; n < UI_THEMES_BUILT_IN; n++) {
        int len = ui_thm_write(&ui_themes[n], ui_theme_key(n), out, sizeof out);

        CHECK(len > 0 && len < UI_THM_MAX);
        CHECK_EQ((int)strlen(out), len);
        CHECK_EQ(ui_thm_parse(out, len, &th, &res), 0);
        CHECK_EQ(res.set, UI_ROLES + 1 + 3);    /* every role, the waterfall, the tile style's three */
        CHECK_EQ(res.bad + res.unknown + res.fixed, 0);
        CHECK(!memcmp(&th, &ui_themes[n], sizeof th));
        /* too small: -1, the output still a string */
        CHECK_EQ(ui_thm_write(&ui_themes[n], ui_theme_key(n), out, len), -1);
        CHECK_EQ((int)strlen(out) < len, 1);
    }
    /* a tile style other than Classic's, written and read back */
    {
        static const char want12[] = "\r\ntile_radius=12\r\ntile_shape=flat\r\nlist_style=tiles\r\n",
                          want3[] = "\r\ntile_radius=3\r\n";
        struct ui_theme t = ui_themes[UI_THEME_NIGHT];
        int len;

        t.radius = 12;
        t.shape = UI_SHAPE_FLAT;
        t.list = UI_LIST_TILES;
        len = ui_thm_write(&t, "x", out, sizeof out);
        CHECK(len > (int)sizeof want12 && !memcmp(out + len - (sizeof want12 - 1), want12, sizeof want12 - 1));
        CHECK_EQ(ui_thm_parse(out, len, &th, &res), 0);
        CHECK(!memcmp(&th, &t, sizeof th));
        t.radius = 3;
        len = ui_thm_write(&t, "x", out, sizeof out);
        {
            int found = 0;

            for (int i = 0; i + (int)sizeof want3 - 1 <= len; i++)
                found |= !memcmp(out + i, want3, sizeof want3 - 1);
            CHECK(found);
        }
        CHECK_EQ(ui_thm_parse(out, len, &th, &res), 0);
        CHECK_EQ(th.radius, 3);
    }
    CHECK_EQ(ui_thm_write(&ui_themes[0], 0, out, 0), -1);
}

static uint32_t seed = 1;

static uint32_t rnd(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static void fuzz(void)
{
    static char good[UI_THM_MAX];
    int glen = ui_thm_write(&ui_themes[UI_THEME_NIGHT], "night", good, sizeof good), ok = 0, refused = 0;

    /* cut at every length: in a buffer just that size (ASan sees a read past it) */
    for (int n = 0; n <= glen; n++) {
        char *t = malloc(n ? (size_t)n : 1);

        memcpy(t, good, (size_t)n);
        if (ui_thm_parse(t, n, &th, &res) == 0)
            CHECK(passes(&th));
        else
            CHECK(!memcmp(&th, &ui_themes[UI_THEME_CLASSIC], sizeof th));
        free(t);
    }
    for (int i = 0; i < 20000; i++) {
        int n;
        char *t;

        if (i % 3 == 0) {               /* random bytes */
            n = (int)(rnd() % 300);
            t = malloc(n ? (size_t)n : 1);
            for (int k = 0; k < n; k++)
                t[k] = (char)rnd();
        } else if (i % 3 == 1) {        /* random printable text with = and # */
            static const char set[] = "=#\n\r \tabcdefgtxpanelkyroundFf0123456789";

            n = (int)(rnd() % 400);
            t = malloc(n ? (size_t)n : 1);
            for (int k = 0; k < n; k++)
                t[k] = set[rnd() % (sizeof set - 1)];
        } else {                        /* a good file, a few bytes changed */
            n = glen;
            t = malloc((size_t)n);
            memcpy(t, good, (size_t)n);
            for (int c = 1 + (int)(rnd() % 4); c > 0; c--)
                t[rnd() % (uint32_t)n] = (char)rnd();
        }
        if (ui_thm_parse(t, n, &th, &res) == 0) {
            ok++;
            CHECK(passes(&th));
            CHECK(th.wf < UI_WF_N);
            CHECK(th.radius <= UI_TILE_RADIUS_MAX && th.shape < UI_SHAPE_N && th.list < UI_LIST_N);
            CHECK(res.bad >= 0 && res.first_bad >= 0 && res.first_bad <= n);
        } else {
            refused++;
            CHECK(!memcmp(&th, &ui_themes[UI_THEME_CLASSIC], sizeof th));
        }
        free(t);
    }
    CHECK(ok > 0);
    CHECK(refused > 0);
}

static void use(void)
{
    struct ui_theme t = ui_themes[UI_THEME_NIGHT];

    struct ui_theme got;

    t.wf = 200;                         /* out of range: blue */
    t.radius = 99;                      /* ... Classic's style */
    t.shape = 5;
    t.list = 5;
    ui_theme_use(&t);
    CHECK_EQ(ui_th[UIR_FG], ui_themes[UI_THEME_NIGHT].c[UIR_FG]);
    CHECK_EQ(ui_th_wf, UI_WF_BLUE);
    CHECK_EQ(ui_th_radius, 7);
    CHECK_EQ(ui_th_shape, UI_SHAPE_RAISED);
    CHECK_EQ(ui_th_list, UI_LIST_LINES);
    t = ui_themes[UI_THEME_CONTRAST];
    t.radius = 0;
    t.shape = UI_SHAPE_FLAT;
    t.list = UI_LIST_TILES;
    ui_theme_use(&t);
    CHECK_EQ(ui_th_radius, 0);
    CHECK_EQ(ui_th_shape, UI_SHAPE_FLAT);
    CHECK_EQ(ui_th_list, UI_LIST_TILES);
    ui_theme_get(&got);                 /* the theme in use, whole */
    CHECK(!memcmp(&got, &t, sizeof got));
    ui_theme_use(&ui_themes[UI_THEME_CLASSIC]);
    for (int i = 0; i < UI_ROLES; i++)
        CHECK_EQ(ui_th[i], before[i]);
    CHECK_EQ(ui_th_radius, 7);
    CHECK_EQ(ui_th_shape, UI_SHAPE_RAISED);
    CHECK_EQ(ui_th_list, UI_LIST_LINES);
    ui_theme_get(&got);
    CHECK(!memcmp(&got, &ui_themes[UI_THEME_CLASSIC], sizeof got));
}

int main(void)
{
    classic_is_before();
    built_in_contrast();
    integer_contrast();
    good_files();
    tile_style();
    not_themes();
    contrast_mended();
    names();
    round_trip();
    fuzz();
    use();
    return check_done("test_themes");
}

/* menu_nav.c: every page has a way back, and EXIT pressed again and again
 * reaches the radio's screen */
#include <string.h>
#include "host.h"
#include "../app/menu_nav.c"

/* from every page, P_NONE within four EXITs (DV MODE > DV MODES > SET >
 * MENU > the radio), never round in a circle */
static void reaches_the_radio(void)
{
    for (int p = P_NONE + 1; p < P_N; p++) {
        enum page at = (enum page)p;
        int steps = 0;

        while (at != P_NONE && steps < P_N) {
            at = menu_nav_back(at);
            steps++;
        }
        CHECK_EQ(at, P_NONE);
        CHECK(steps <= 4);
        CHECK(menu_nav_back((enum page)p) != (enum page)p);     /* EXIT always moves */
    }
    CHECK_EQ(menu_nav_back(P_NONE), P_NONE);
}

/* where each kind of page goes back to */
static void back_to_where_it_came_from(void)
{
    CHECK_EQ(menu_nav_back(P_MENU1), P_NONE);
    CHECK_EQ(menu_nav_back(P_MENU2), P_NONE);
    CHECK_EQ(menu_nav_back(P_QUICK), P_NONE);
    CHECK_EQ(menu_nav_back(P_SET), P_MENU1);
    CHECK_EQ(menu_nav_back(P_DIGI), P_MENU2);
    /* every SET group's page or list: back to SET */
    for (int g = 0; g < MENU_SET_N; g++) {
        enum page p = menu_nav_set_page(g);

        CHECK(p != P_NONE);             /* every group opens something now */
        CHECK_EQ(menu_nav_back(p), P_SET);
    }
    CHECK_EQ(menu_nav_set_page(-1), P_NONE);
    CHECK_EQ(menu_nav_set_page(MENU_SET_N), P_NONE);
    /* MENU > DIGITAL's modes: back to the list; CLOCK straight to the radio */
    for (int i = 0; i < MENU_DIGI_N; i++) {
        enum page p = menu_digi_modes[i].page;

        CHECK(p != P_NONE);
        CHECK_EQ(menu_nav_back(p), p == P_WORLD ? P_NONE : P_DIGI);
    }
    CHECK_EQ(menu_nav_back(P_DMM), P_DIGI);
    CHECK_EQ(menu_nav_back(P_REF), P_FUNC);
    CHECK_EQ(menu_nav_back(P_DVMODE), P_DVM);
    {
        static const enum page m1[] = { P_MEM, P_SCAN, P_METER, P_SWR, P_MPAD, P_AUDIO, P_REC };
        static const enum page m2[] = { P_GPS, P_CS, P_DVMEM, P_REPLY, P_DTMF, P_PIC, P_HOTSPOT };

        for (unsigned i = 0; i < sizeof m1 / sizeof m1[0]; i++)
            CHECK_EQ(menu_nav_back(m1[i]), P_MENU1);
        for (unsigned i = 0; i < sizeof m2 / sizeof m2[0]; i++)
            CHECK_EQ(menu_nav_back(m2[i]), P_MENU2);
    }
}

/* every page is opened from somewhere: a SET group, a DIGITAL row, or a
 * MENU tile (these, in menu_ui.c's menu_tiles), or it is a list itself */
static void every_page_opens(void)
{
    static const enum page tiles[] = { P_MENU1, P_MENU2, P_SET, P_QUICK, P_DIGI, P_GPS, P_MEM, P_SCAN,
                                       P_METER, P_SWR, P_MPAD, P_AUDIO, P_REC, P_CS, P_DVMEM, P_REPLY,
                                       P_DTMF, P_PIC, P_HOTSPOT, P_REF, P_DVMODE };

    for (int p = P_NONE + 1; p < P_N; p++) {
        int found = 0;

        for (unsigned i = 0; i < sizeof tiles / sizeof tiles[0]; i++)
            found |= (int)tiles[i] == p;
        for (int g = 0; g < MENU_SET_N; g++)
            found |= (int)menu_nav_set_page(g) == p;
        for (int i = 0; i < MENU_DIGI_N; i++)
            found |= (int)menu_digi_modes[i].page == p;
        CHECK(found);
    }
}

/* back on a list, the row the page was opened from is picked (SET's
 * Time Set row after TIME SET, not SET's first row) */
static void back_on_its_row(void)
{
    for (int g = 0; g < MENU_SET_N; g++)
        CHECK_EQ(menu_nav_back_row(menu_nav_set_page(g)), g);
    for (int i = 0; i < MENU_DIGI_N; i++)
        if (menu_digi_modes[i].page != P_WORLD)
            CHECK_EQ(menu_nav_back_row(menu_digi_modes[i].page), i);
    CHECK_EQ(menu_nav_back_row(P_TIME), SET_TIME);
    CHECK_EQ(menu_nav_back_row(P_FUNC), SET_FUNC);
    CHECK_EQ(menu_nav_back_row(P_MYST), SET_MYST);
    CHECK_EQ(menu_nav_back_row(P_DVM), SET_DVM);
    CHECK_EQ(menu_nav_back_row(P_DMM), 10);         /* DIGITAL's DMM row */
    CHECK_EQ(menu_nav_back_row(P_WORLD), -1);       /* to the radio: no list */
    CHECK_EQ(menu_nav_back_row(P_MENU1), -1);
    CHECK_EQ(menu_nav_back_row(P_MEM), -1);         /* to MENU: tiles, no row */
    CHECK_EQ(menu_nav_back_row(P_NONE), -1);
}

static void names(void)
{
    CHECK_STR(menu_nav_name(P_NONE), "none");
    CHECK_STR(menu_nav_name(P_WORLD), "CLOCK");
    CHECK_STR(menu_nav_name(P_BT), "BLUETOOTH SET");
    CHECK_STR(menu_nav_name(P_N), "?");
    for (int p = 0; p < P_N; p++) {
        CHECK(strcmp(menu_nav_name((enum page)p), "?") != 0);
        CHECK(strchr(menu_nav_name((enum page)p), ' ') != menu_nav_name((enum page)p));
    }
    CHECK_STR(menu_set_groups[SET_BT], "Bluetooth Set");
    CHECK_STR(menu_set_groups[SET_MYST], "DV My Station");
    CHECK_STR(menu_digi_modes[9].name, "CLOCK");
    CHECK_STR(menu_digi_modes[10].name, "DMM");
    CHECK_STR(menu_nav_name(P_DMM), "DMM");
}

/* the AF/RF-SQL knob on a page: turned and pushed, the radio screen's
 * (volume and the AF GAIN bar, RF GAIN / SQL), as on the main screen; a
 * page took the turn once, so the volume did not move under MENU / SET /
 * QUICK (Bruce, 2026-12-16). MAIN, MULTI and PBT stay the pages'. */
static void af_knob_is_the_radios(void)
{
    CHECK(menu_nav_radios(INPUT_DIAL, DIAL_AF));
    CHECK(menu_nav_radios(INPUT_KEY, KEY_AF_PUSH));
    CHECK(!menu_nav_radios(INPUT_DIAL, DIAL_MAIN));
    CHECK(!menu_nav_radios(INPUT_DIAL, DIAL_MULTI));
    CHECK(!menu_nav_radios(INPUT_DIAL, DIAL_PBT));
    for (int k = KEY_NONE; k < KEY_COUNT; k++)
        CHECK_EQ(menu_nav_radios(INPUT_KEY, k), k == KEY_AF_PUSH);
    CHECK(!menu_nav_radios(INPUT_TOUCH, DIAL_AF));      /* a touch's id is not a dial */
    CHECK(!menu_nav_radios(INPUT_TOUCH, KEY_AF_PUSH));
}

int main(void)
{
    reaches_the_radio();
    back_to_where_it_came_from();
    every_page_opens();
    back_on_its_row();
    names();
    af_knob_is_the_radios();
    return check_done("test_menu_nav");
}

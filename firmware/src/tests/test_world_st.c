/* world_st.c: the world map's stations: one entry a call, a real place
 * kept over a prefix's, the oldest dropped when full, fading and expiry,
 * counts by source */
#include "host.h"
#include "../app/world_st.c"

static struct wst_list l;

int main(void)
{
    const struct wst *s;
    int count[WST_SRC_N];
    char call[12];

    wst_clear(&l);
    CHECK_EQ(l.n, 0);

    /* a call, then the same in another case: one entry, moved */
    CHECK_EQ(wst_put(&l, "N0CALL", 41500000, -73000000, WST_FT8, 0, 0, 100), 0);
    CHECK_EQ(wst_put(&l, "n0call", 42500000, -72000000, WST_WSPR, 0, 0, 200), 0);
    CHECK_EQ(l.n, 1);
    s = wst_find(&l, "N0Call");
    CHECK(s != 0);
    CHECK_STR(s->call, "N0CALL");
    CHECK_EQ(s->lat_e6, 42500000);
    CHECK_EQ(s->src, WST_WSPR);
    CHECK_EQ(s->heard_s, 200);
    CHECK(wst_find(&l, "N0CALL/P") == 0);
    CHECK(wst_find(&l, "N0CAL") == 0);

    /* a prefix's place does not replace a real one still on the map:
     * only the time moves on */
    {
        uint32_t seq = l.seq;

        CHECK_EQ(wst_put(&l, "N0CALL", 41000000, -98000000, WST_DV, 1, 0x20, 300), 0);
        CHECK(l.seq != seq);
    }
    CHECK_EQ(l.n, 1);
    CHECK_EQ(s->lat_e6, 42500000);
    CHECK_EQ(s->approx, 0);
    CHECK_EQ(s->src, WST_WSPR);
    CHECK_EQ(s->heard_s, 300);
    /* ... but once that real place is past its age, it does */
    CHECK_EQ(wst_put(&l, "N0CALL", 41000000, -98000000, WST_DV, 1, 0x21, 300 + WST_AGE_S + 1), 0);
    CHECK_EQ(s->lat_e6, 41000000);
    CHECK_EQ(s->approx, 1);
    CHECK_EQ(s->src, WST_DV);
    CHECK_EQ(s->dv_mode, 0x21);
    /* and a real place replaces a prefix's at once */
    CHECK_EQ(wst_put(&l, "N0CALL", 10000000, 20000000, WST_APRS, 0, 0x22, 7600), 0);
    CHECK_EQ(s->approx, 0);
    CHECK_EQ(s->src, WST_APRS);
    CHECK_EQ(s->dv_mode, 0);            /* only digital voice keeps its mode */

    /* the CLOCK page's D-STAR callers as world_feed.c puts them (CALL_DSTAR
     * 0x20): one with its own position (D-PRS, approx 0) stays solid where
     * it is when its call ends and the prefix's place comes; one heard
     * only by its call stays hollow at its prefix; one placed by prefix
     * first turns solid when its D-PRS position comes */
    {
        static struct wst_list dv;
        const struct wst *a, *b;

        wst_clear(&dv);
        CHECK_EQ(wst_put(&dv, "AE5PL", 33039833, -96744333, WST_DV, 0, 0x20, 100), 0);   /* D-PRS */
        CHECK_EQ(wst_put(&dv, "AE5PL", 39000000, -98000000, WST_DV, 1, 0x20, 130), 0);   /* the call ends */
        CHECK_EQ(wst_put(&dv, "K1ABC", 42000000, -71000000, WST_DV, 1, 0x20, 140), 0);   /* call only */
        a = wst_find(&dv, "AE5PL");
        b = wst_find(&dv, "K1ABC");
        CHECK(a && b);
        CHECK_EQ(a->approx, 0);         /* drawn solid ... */
        CHECK_EQ(a->lat_e6, 33039833);  /* ... at its own place */
        CHECK_EQ(a->lon_e6, -96744333);
        CHECK_EQ(a->heard_s, 130);
        CHECK_EQ(a->dv_mode, 0x20);
        CHECK_EQ(b->approx, 1);         /* drawn hollow */
        CHECK_EQ(wst_put(&dv, "K1ABC", 41714000, -72727000, WST_DV, 0, 0x20, 150), 0);   /* its D-PRS */
        CHECK_EQ(b->approx, 0);
        CHECK_EQ(b->lat_e6, 41714000);
        CHECK_EQ(dv.n, 2);
    }

    /* refused: no call, a call too long, a place off the globe, a source not known */
    CHECK_EQ(wst_put(&l, "", 0, 0, WST_FT8, 0, 0, 1), -1);
    CHECK_EQ(wst_put(&l, "N0CALLN0CALL", 0, 0, WST_FT8, 0, 0, 1), -1);     /* 12 characters */
    CHECK_EQ(wst_put(&l, "N0CALL/QRPP", 0, 0, WST_FT8, 0, 0, 7600), 0);    /* 11: taken */
    CHECK_EQ(wst_put(&l, "N1CALL", 90000001, 0, WST_FT8, 0, 0, 1), -1);
    CHECK_EQ(wst_put(&l, "N1CALL", 0, -180000001, WST_FT8, 0, 0, 1), -1);
    CHECK_EQ(wst_put(&l, "N1CALL", 0, 0, WST_SRC_N, 0, 0, 1), -1);
    CHECK_EQ(wst_put(&l, "N1CALL", 0, 0, -1, 0, 0, 1), -1);
    CHECK_EQ(l.n, 2);

    /* capacity: a hundred calls fill it; the next one takes the oldest's place */
    wst_clear(&l);
    for (int i = 0; i < WST_N; i++) {
        call[0] = 'N';
        call[1] = (char)('0' + i % 10);
        call[2] = (char)('A' + i / 10);
        call[3] = 'C';
        call[4] = 'L';
        call[5] = 0;
        /* heard at 1000 + i, but the 50th long before the others */
        CHECK_EQ(wst_put(&l, call, 0, 0, WST_FT8, 0, 0, i == 50 ? 10 : 1000 + (uint32_t)i), 0);
    }
    CHECK_EQ(l.n, WST_N);
    CHECK(wst_find(&l, "N0FCL") != 0);  /* the 50th */
    CHECK_EQ(wst_put(&l, "N9ZZZ", 0, 0, WST_FT4, 0, 0, 2000), 0);
    CHECK_EQ(l.n, WST_N);
    CHECK(wst_find(&l, "N0FCL") == 0);
    CHECK(wst_find(&l, "N9ZZZ") != 0);
    CHECK(wst_find(&l, "N0ACL") != 0);  /* the next oldest stays */
    /* full again: now the oldest is the first */
    CHECK_EQ(wst_put(&l, "N9ZZY", 0, 0, WST_FT4, 0, 0, 2001), 0);
    CHECK(wst_find(&l, "N0ACL") == 0);
    CHECK(wst_find(&l, "N1ACL") != 0);
    /* a call already there is moved, never added */
    CHECK_EQ(wst_put(&l, "N9ZZZ", 0, 0, WST_FT8, 0, 0, 2002), 0);
    CHECK_EQ(l.n, WST_N);
    CHECK(wst_find(&l, "N1ACL") != 0);

    /* the counts by source; the expired ones not counted, then taken off */
    wst_counts(&l, 2002, count);
    CHECK_EQ(count[WST_FT8], WST_N - 1);
    CHECK_EQ(count[WST_FT4], 1);
    CHECK_EQ(count[WST_WSPR] + count[WST_APRS] + count[WST_DV], 0);
    wst_counts(&l, 1097 + WST_AGE_S + 1, count);       /* those heard up to 1097 gone */
    CHECK_EQ(count[WST_FT8], 3);        /* 1098, 1099 and N9ZZZ at 2002 */
    CHECK_EQ(count[WST_FT4], 1);
    {
        uint32_t seq = l.seq;

        wst_expire(&l, 1097 + WST_AGE_S + 1);
        CHECK_EQ(l.n, 4);
        CHECK(l.seq != seq);
        seq = l.seq;
        wst_expire(&l, 1097 + WST_AGE_S + 1);           /* nothing more: no change */
        CHECK_EQ(l.seq, seq);
    }
    CHECK(wst_find(&l, "N9JCL") != 0);  /* 1099 */
    CHECK(wst_find(&l, "N7JCL") == 0);  /* 1097 */

    /* fading: full colour, then down to WST_DIM, then gone */
    {
        struct wst w;

        w.heard_s = 5000;
        CHECK_EQ(wst_fade(&w, 5000), 255);
        CHECK_EQ(wst_fade(&w, 5000 + WST_FADE_S), 255);
        CHECK(wst_fade(&w, 5000 + WST_FADE_S + 60) < 255);
        CHECK(wst_fade(&w, 5000 + (WST_FADE_S + WST_AGE_S) / 2) > WST_DIM);
        CHECK(wst_fade(&w, 5000 + (WST_FADE_S + WST_AGE_S) / 2) < 255);
        CHECK_EQ(wst_fade(&w, 5000 + WST_AGE_S), WST_DIM);
        CHECK_EQ(wst_fade(&w, 5000 + WST_AGE_S + 1), 0);
        /* the clock wrapping round */
        w.heard_s = 0xFFFFFFF0u;
        CHECK_EQ(wst_fade(&w, 0x10), 255);
    }

    return check_done("test_world_st");
}

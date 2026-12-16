/* maiden.c: locators to places, and the distances between them (the
 * values from a sphere of 6371 km, worked out in floating point) */
#include "host.h"
#include "../app/maiden.c"

/* @got within 1 km of @want */
static int near_km(int32_t got, int32_t want)
{
    return got >= want - 1 && got <= want + 1;
}

int main(void)
{
    int32_t lat, lon;

    /* a square's middle: FN31 is 74..72 W, 41..42 N */
    CHECK_EQ(maiden_pos("FN31", &lat, &lon), 0);
    CHECK_EQ(lat, 41500000);
    CHECK_EQ(lon, -73000000);
    /* a subsquare's: p (15) and r (17), 5 x 2.5 minutes, either case */
    CHECK_EQ(maiden_pos("FN31pr", &lat, &lon), 0);
    CHECK_EQ(lat, 41000000 + 35 * 1000000 / 48);
    CHECK_EQ(lon, -74000000 + 31 * 1000000 / 24);
    CHECK_EQ(maiden_pos("FN31PR", &lat, &lon), 0);
    CHECK_EQ(lon, -74000000 + 31 * 1000000 / 24);
    CHECK_EQ(maiden_pos("AA00", &lat, &lon), 0);
    CHECK_EQ(lat, -89500000);
    CHECK_EQ(lon, -179000000);
    CHECK_EQ(maiden_pos("RR99xx", &lat, &lon), 0);
    CHECK_EQ(lat, 89000000 + 47 * 1000000 / 48);   /* x (23): the top subsquare's middle */
    /* not locators */
    CHECK_EQ(maiden_pos("", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FN3", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FN31p", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FN31pr1", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("SN31", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FS31", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FNA1", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("FN31yx", &lat, &lon), -1);
    CHECK_EQ(maiden_pos("RR73x", &lat, &lon), -1);

    /* distances: none, a degree north, across the Atlantic and the Pacific */
    CHECK_EQ(maiden_km("FN31", "FN31"), 0);
    CHECK(near_km(maiden_km("FN31", "FN32"), 111));
    CHECK(near_km(maiden_km("KP20", "KP21"), 111));
    CHECK(near_km(maiden_km("FN31", "FN31pr"), 35));
    CHECK(near_km(maiden_km("FN31pr", "JO31"), 5877));
    CHECK(near_km(maiden_km("FN31", "JO31"), 5912));
    CHECK(near_km(maiden_km("JO31", "FN31"), 5912));
    CHECK(near_km(maiden_km("FN42", "PM95"), 10822));
    CHECK(near_km(maiden_km("IO91", "RE78"), 18862));
    /* across 180 degrees: the short way */
    CHECK(near_km(maiden_km("RE78", "AE18"), 666));
    /* nearly the far side of the earth: pole to pole, half the equator */
    CHECK(near_km(maiden_km("AA00", "RR99"), 19904));
    CHECK(near_km(maiden_km("JJ00", "AJ00"), 19904));
    CHECK_EQ(maiden_km("JJ00", "JJ00"), 0);
    CHECK_EQ(maiden_km("FN31", "RR7"), -1);
    CHECK_EQ(maiden_km("", "FN31"), -1);
    /* the exact far side */
    CHECK(near_km((int32_t)maiden_geo_km(0, 0, 0, 180000000), 20015));
    CHECK(near_km((int32_t)maiden_geo_km(45000000, 90000000, -45000000, -90000000), 20015));

    return check_done("test_maiden");
}

/* tz.c and tz_tab.c: the automatic UTC offset. The zone from a position,
 * daylight saving by the rules at the exact minutes (2026-2030), the
 * offsets against the IANA tz database (tz_vectors.h, made by
 * tools/mktz_vectors.py), the GPS steps, and Manual left alone. */
#include <stdio.h>
#include "host.h"
#include "../app/tz.c"
#include "../app/tz_tab.c"
#include "tz_vectors.h"

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

#define E6(deg) ((int32_t)((deg) * 1000000.0 + ((deg) < 0 ? -0.5 : 0.5)))

static int zone_named(const char *name)
{
    for (int i = 0; i < tz_zones_n; i++)
        if (same(tz_zones[i].name, name))
            return i;
    return -2;
}

/* the zone's name at a position; "-" none */
static const char *at(double lat, double lon)
{
    int z = tz_find(E6(lat), E6(lon));

    return z < 0 ? "-" : tz_zones[z].name;
}

static void check_at(double lat, double lon, const char *want, int line)
{
    const char *got = at(lat, lon);

    host_checks++;
    if (!same(got, want)) {
        host_failed++;
        printf("test_tz.c:%d: (%d.%06d, %d.%06d) is %s, not %s\n", line, (int)lat,
            (int)((lat < 0 ? -lat : lat) * 1e6) % 1000000, (int)lon,
            (int)((lon < 0 ? -lon : lon) * 1e6) % 1000000, got, want);
    }
}
#define AT(lat, lon, want) check_at(lat, lon, want, __LINE__)

static void dates(void)
{
    CHECK_EQ((int)tz_days(1970, 1, 1), 0);
    CHECK_EQ((int)tz_days(2000, 3, 1), 11017);
    CHECK_EQ((int)tz_days(2026, 12, 16), 20803);
    CHECK_EQ((int)tz_days(1969, 12, 31), -1);
    CHECK_EQ(weekday(tz_days(2026, 3, 8)), 0);      /* a Sunday */
    CHECK_EQ(weekday(tz_days(2026, 12, 16)), 3);    /* a Wednesday */
    CHECK_EQ(weekday(tz_days(2028, 2, 29)), 2);     /* a Tuesday, leap day */
    CHECK_EQ(weekday(-1), 3);
}

/* @rule with @std_q: standard just before UTC y-mo-d hh:mm, DST from it
 * (@starts), or the other way round */
static void edge(int rule, int std_q, int y, int mo, int d, int hh, int mm, int starts, int line)
{
    int before_h = hh, before_m = mm - 1, before_d = d, before_mo = mo;
    int a, b;

    if (before_m < 0) {
        before_m += 60;
        if (--before_h < 0) {           /* the day before: never the 1st here */
            before_h += 24;
            before_d--;
        }
    }
    a = tz_dst(rule, std_q, y, before_mo, before_d, before_h, before_m);
    b = tz_dst(rule, std_q, y, mo, d, hh, mm);
    host_checks++;
    if (a != !starts || b != starts) {
        host_failed++;
        printf("test_tz.c:%d: rule %d at %d-%02d-%02d %02d:%02d UTC: DST %d then %d, not %d then %d\n",
            line, rule, y, mo, d, hh, mm, a, b, !starts, starts);
    }
}
#define ON(rule, q, y, mo, d, hh, mm)  edge(rule, q, y, mo, d, hh, mm, 1, __LINE__)
#define OFF(rule, q, y, mo, d, hh, mm) edge(rule, q, y, mo, d, hh, mm, 0, __LINE__)

/* the changes at their exact minutes, worked out by hand from the rules
 * (and the same as the tz database's: tz_vectors.h) */
static void rules(void)
{
    /* US Eastern (-05:00): 02:00 local, 2nd Sunday March and 1st Sunday
     * November: 07:00 and 06:00 UTC */
    ON(TZ_US, -20, 2026, 3, 8, 7, 0);   OFF(TZ_US, -20, 2026, 11, 1, 6, 0);
    ON(TZ_US, -20, 2027, 3, 14, 7, 0);  OFF(TZ_US, -20, 2027, 11, 7, 6, 0);
    ON(TZ_US, -20, 2028, 3, 12, 7, 0);  OFF(TZ_US, -20, 2028, 11, 5, 6, 0);
    ON(TZ_US, -20, 2029, 3, 11, 7, 0);  OFF(TZ_US, -20, 2029, 11, 4, 6, 0);
    ON(TZ_US, -20, 2030, 3, 10, 7, 0);  OFF(TZ_US, -20, 2030, 11, 3, 6, 0);
    /* US Pacific (-08:00): the same dates, 10:00 and 09:00 UTC */
    ON(TZ_US, -32, 2026, 3, 8, 10, 0);  OFF(TZ_US, -32, 2026, 11, 1, 9, 0);
    ON(TZ_US, -32, 2030, 3, 10, 10, 0); OFF(TZ_US, -32, 2030, 11, 3, 9, 0);
    /* Newfoundland (-03:30): 05:30 and 04:30 UTC */
    ON(TZ_US, -14, 2027, 3, 14, 5, 30); OFF(TZ_US, -14, 2027, 11, 7, 4, 30);
    /* EU: last Sunday of March and of October, 01:00 UTC, whatever the zone */
    ON(TZ_EU, 4, 2026, 3, 29, 1, 0);    OFF(TZ_EU, 4, 2026, 10, 25, 1, 0);
    ON(TZ_EU, 4, 2027, 3, 28, 1, 0);    OFF(TZ_EU, 4, 2027, 10, 31, 1, 0);
    ON(TZ_EU, 4, 2028, 3, 26, 1, 0);    OFF(TZ_EU, 4, 2028, 10, 29, 1, 0);
    ON(TZ_EU, 4, 2029, 3, 25, 1, 0);    OFF(TZ_EU, 4, 2029, 10, 28, 1, 0);
    ON(TZ_EU, 4, 2030, 3, 31, 1, 0);    OFF(TZ_EU, 4, 2030, 10, 27, 1, 0);
    ON(TZ_EU, 0, 2026, 3, 29, 1, 0);    OFF(TZ_EU, 0, 2026, 10, 25, 1, 0);   /* London */
    ON(TZ_EU, 8, 2030, 3, 31, 1, 0);    OFF(TZ_EU, 8, 2030, 10, 27, 1, 0);   /* Helsinki */
    /* Sydney (+10:00): 1st Sunday October and April, 02:00 standard:
     * 16:00 UTC the Saturday before */
    ON(TZ_AU, 40, 2026, 10, 3, 16, 0);  OFF(TZ_AU, 40, 2026, 4, 4, 16, 0);
    ON(TZ_AU, 40, 2027, 10, 2, 16, 0);  OFF(TZ_AU, 40, 2027, 4, 3, 16, 0);
    ON(TZ_AU, 40, 2028, 9, 30, 16, 0);  OFF(TZ_AU, 40, 2028, 4, 1, 16, 0);
    ON(TZ_AU, 40, 2029, 10, 6, 16, 0);  OFF(TZ_AU, 40, 2029, 3, 31, 16, 0);
    ON(TZ_AU, 40, 2030, 10, 5, 16, 0);  OFF(TZ_AU, 40, 2030, 4, 6, 16, 0);
    /* Adelaide (+09:30): 16:30 UTC */
    ON(TZ_AU, 38, 2026, 10, 3, 16, 30); OFF(TZ_AU, 38, 2026, 4, 4, 16, 30);
    /* Auckland (+12:00): last Sunday September, 1st Sunday April, 02:00
     * standard: 14:00 UTC the Saturday before */
    ON(TZ_NZ, 48, 2026, 9, 26, 14, 0);  OFF(TZ_NZ, 48, 2026, 4, 4, 14, 0);
    ON(TZ_NZ, 48, 2027, 9, 25, 14, 0);  OFF(TZ_NZ, 48, 2027, 4, 3, 14, 0);
    ON(TZ_NZ, 48, 2028, 9, 23, 14, 0);  OFF(TZ_NZ, 48, 2028, 4, 1, 14, 0);
    ON(TZ_NZ, 48, 2029, 9, 29, 14, 0);  OFF(TZ_NZ, 48, 2029, 3, 31, 14, 0);
    ON(TZ_NZ, 48, 2030, 9, 28, 14, 0);  OFF(TZ_NZ, 48, 2030, 4, 6, 14, 0);
    /* Chatham (+12:45) changes with NZ */
    ON(TZ_CHATHAM, 51, 2026, 9, 26, 14, 0); OFF(TZ_CHATHAM, 51, 2026, 4, 4, 14, 0);
    /* the southern summer over the new year */
    CHECK_EQ(tz_dst(TZ_AU, 40, 2026, 12, 31, 23, 59), 1);
    CHECK_EQ(tz_dst(TZ_AU, 40, 2027, 1, 1, 0, 0), 1);
    CHECK_EQ(tz_dst(TZ_AU, 40, 2027, 7, 1, 0, 0), 0);
    CHECK_EQ(tz_dst(TZ_NZ, 48, 2026, 12, 25, 0, 0), 1);
    /* Cuba keeps DST from March 2026 to November 2027 */
    ON(TZ_CUBA, -20, 2026, 3, 8, 5, 0);
    CHECK_EQ(tz_dst(TZ_CUBA, -20, 2026, 12, 1, 12, 0), 1);
    CHECK_EQ(tz_dst(TZ_CUBA, -20, 2027, 3, 1, 12, 0), 1);
    OFF(TZ_CUBA, -20, 2027, 11, 7, 5, 0);
    ON(TZ_CUBA, -20, 2028, 3, 12, 5, 0);
    OFF(TZ_CUBA, -20, 2028, 11, 5, 5, 0);
    /* no rule: never */
    CHECK_EQ(tz_dst(TZ_NONE, -28, 2026, 7, 1, 12, 0), 0);
    CHECK_EQ(tz_dst(99, -28, 2026, 7, 1, 12, 0), 0);
}

/* every zone's offset against the tz database, 2026-2030 */
static void vectors(void)
{
    int n = (int)(sizeof tz_vectors / sizeof tz_vectors[0]), bad = 0;

    CHECK(n > 1000);
    for (int i = 0; i < n; i++) {
        const struct tz_vector *v = &tz_vectors[i];
        int z = zone_named(v->zone), q;

        host_checks++;
        if (z < 0) {
            host_failed++;
            printf("test_tz: no zone %s\n", v->zone);
            continue;
        }
        q = tz_zones[z].std_q + 4 * tz_dst(tz_zones[z].rule, tz_zones[z].std_q,
                                           v->y, v->mo, v->d, v->hh, v->mm);
        if (q * 15 != v->offset_min) {
            host_failed++;
            if (bad++ < 20)
                printf("test_tz: %s at %d-%02d-%02d %02d:%02d UTC: %d min, the database %d\n",
                    v->zone, v->y, v->mo, v->d, v->hh, v->mm, q * 15, v->offset_min);
        }
    }
}

static void table(void)
{
    int ok = 1;

    for (int i = 0; i < tz_boxes_n; i++) {
        const struct tz_box *b = &tz_boxes[i];

        if (b->zone >= tz_zones_n || b->lat0 >= b->lat1 || b->lon0 >= b->lon1 ||
            b->lat0 < -9000 || b->lat1 > 9000 || b->lon0 < -18000 || b->lon1 > 18000)
            ok = 0;
    }
    CHECK(ok);
    for (int i = 0; i < tz_zones_n; i++) {
        ok &= tz_zones[i].rule < TZ_RULES && tz_zones[i].std_q >= -48 && tz_zones[i].std_q <= 56;
        for (int j = 0; j < i; j++)
            ok &= !same(tz_zones[i].name, tz_zones[j].name);
    }
    CHECK(ok);
}

/* cities by their well-known coordinates */
static void cities(void)
{
    AT(42.3601, -71.0589, "America/New_York");          /* Boston */
    AT(40.7128, -74.0060, "America/New_York");          /* New York */
    AT(41.8781, -87.6298, "America/Chicago");           /* Chicago */
    AT(39.7392, -104.9903, "America/Denver");           /* Denver */
    AT(33.4484, -112.0740, "America/Phoenix");          /* Phoenix */
    AT(32.6927, -114.6277, "America/Phoenix");          /* Yuma */
    AT(34.0522, -118.2437, "America/Los_Angeles");      /* Los Angeles */
    AT(47.6062, -122.3321, "America/Los_Angeles");      /* Seattle */
    AT(36.1699, -115.1398, "America/Los_Angeles");      /* Las Vegas */
    AT(61.2181, -149.9003, "America/Anchorage");        /* Anchorage */
    AT(58.3019, -134.4197, "America/Juneau");           /* Juneau */
    AT(21.3069, -157.8583, "Pacific/Honolulu");         /* Honolulu */
    AT(25.7617, -80.1918, "America/New_York");          /* Miami */
    AT(24.5551, -81.7800, "America/New_York");          /* Key West */
    AT(29.7604, -95.3698, "America/Chicago");           /* Houston */
    AT(50.4452, -104.6189, "America/Regina");           /* Regina */
    AT(52.1332, -106.6700, "America/Regina");           /* Saskatoon */
    AT(43.6532, -79.3832, "America/Toronto");           /* Toronto */
    AT(45.5017, -73.5673, "America/Toronto");           /* Montreal */
    AT(49.2827, -123.1207, "America/Vancouver");        /* Vancouver */
    AT(48.4284, -123.3656, "America/Vancouver");        /* Victoria */
    AT(51.0447, -114.0719, "America/Edmonton");         /* Calgary */
    AT(49.8951, -97.1384, "America/Winnipeg");          /* Winnipeg */
    AT(44.6488, -63.5752, "America/Halifax");           /* Halifax */
    AT(47.5615, -52.7126, "America/St_Johns");          /* St. John's */
    AT(60.7212, -135.0568, "America/Whitehorse");       /* Whitehorse */
    AT(62.4540, -114.3718, "America/Edmonton");         /* Yellowknife */
    AT(63.7467, -68.5170, "America/Iqaluit");           /* Iqaluit */
    AT(19.4326, -99.1332, "America/Mexico_City");       /* Mexico City */
    AT(25.6866, -100.3161, "America/Mexico_City");      /* Monterrey */
    AT(21.1619, -86.8515, "America/Cancun");            /* Cancun */
    AT(29.0729, -110.9559, "America/Hermosillo");       /* Hermosillo */
    AT(28.6320, -106.0691, "America/Chihuahua");        /* Chihuahua */
    AT(23.2494, -106.4111, "America/Mazatlan");         /* Mazatlan */
    AT(23.1136, -82.3666, "America/Havana");            /* Havana */
    AT(18.4655, -66.1057, "America/Puerto_Rico");       /* San Juan */
    AT(51.5074, -0.1278, "Europe/London");              /* London */
    AT(53.3498, -6.2603, "Europe/Dublin");              /* Dublin */
    AT(54.5973, -5.9301, "Europe/London");              /* Belfast */
    AT(38.7223, -9.1393, "Europe/Lisbon");              /* Lisbon */
    AT(40.4168, -3.7038, "Europe/Madrid");              /* Madrid */
    AT(48.8566, 2.3522, "Europe/Paris");                /* Paris */
    AT(52.5200, 13.4050, "Europe/Berlin");              /* Berlin */
    AT(52.2297, 21.0122, "Europe/Warsaw");              /* Warsaw */
    AT(59.3293, 18.0686, "Europe/Berlin");              /* Stockholm (a link to Berlin) */
    AT(41.9028, 12.4964, "Europe/Rome");                /* Rome */
    AT(52.3676, 4.9041, "Europe/Brussels");             /* Amsterdam (a link to Brussels) */
    AT(48.2082, 16.3738, "Europe/Vienna");              /* Vienna */
    AT(50.0755, 14.4378, "Europe/Prague");              /* Prague */
    AT(47.3769, 8.5417, "Europe/Zurich");               /* Zurich */
    AT(47.4979, 19.0402, "Europe/Budapest");            /* Budapest */
    AT(48.1351, 11.5820, "Europe/Berlin");              /* Munich */
    AT(60.1699, 24.9384, "Europe/Helsinki");            /* Helsinki */
    AT(59.4370, 24.7536, "Europe/Tallinn");             /* Tallinn */
    AT(54.6872, 25.2797, "Europe/Vilnius");             /* Vilnius */
    AT(53.9006, 27.5590, "Europe/Minsk");               /* Minsk */
    AT(50.4501, 30.5234, "Europe/Kyiv");                /* Kyiv */
    AT(47.0105, 28.8638, "Europe/Chisinau");            /* Chisinau */
    AT(44.4268, 26.1025, "Europe/Bucharest");           /* Bucharest */
    AT(42.6977, 23.3219, "Europe/Sofia");               /* Sofia */
    AT(37.9838, 23.7275, "Europe/Athens");              /* Athens */
    AT(41.0082, 28.9784, "Europe/Istanbul");            /* Istanbul */
    AT(44.7866, 20.4489, "Europe/Belgrade");            /* Belgrade */
    AT(45.8150, 15.9819, "Europe/Belgrade");            /* Zagreb (a link to Belgrade) */
    AT(55.7558, 37.6173, "Europe/Moscow");              /* Moscow */
    AT(59.9343, 30.3351, "Europe/Moscow");              /* St Petersburg */
    AT(64.1466, -21.9426, "Atlantic/Reykjavik");        /* Reykjavik */
    AT(64.1814, -51.6941, "America/Nuuk");              /* Nuuk */
    AT(30.0444, 31.2357, "Africa/Cairo");               /* Cairo */
    AT(32.0853, 34.7818, "Asia/Jerusalem");             /* Tel Aviv */
    AT(-33.9249, 18.4241, "Africa/Johannesburg");       /* Cape Town */
    AT(-1.2921, 36.8219, "Africa/Nairobi");             /* Nairobi */
    AT(6.5244, 3.3792, "Africa/Lagos");                 /* Lagos */
    AT(5.6037, -0.1870, "Africa/Abidjan");              /* Accra: GMT */
    AT(35.6892, 51.3890, "Asia/Tehran");                /* Tehran */
    AT(25.2048, 55.2708, "Asia/Dubai");                 /* Dubai */
    AT(24.7136, 46.6753, "Asia/Riyadh");                /* Riyadh */
    AT(28.6139, 77.2090, "Asia/Kolkata");               /* Delhi */
    AT(19.0760, 72.8777, "Asia/Kolkata");               /* Mumbai */
    AT(27.7172, 85.3240, "Asia/Kathmandu");             /* Kathmandu */
    AT(24.8607, 67.0011, "Asia/Karachi");               /* Karachi */
    AT(30.1798, 66.9750, "Asia/Karachi");               /* Quetta */
    AT(34.5553, 69.2075, "Asia/Kabul");                 /* Kabul */
    AT(13.7563, 100.5018, "Asia/Bangkok");              /* Bangkok */
    AT(16.8409, 96.1735, "Asia/Yangon");                /* Yangon */
    AT(1.3521, 103.8198, "Asia/Kuala_Lumpur");          /* Singapore: +08 */
    AT(-6.2088, 106.8456, "Asia/Jakarta");              /* Jakarta */
    AT(14.5995, 120.9842, "Asia/Manila");               /* Manila */
    AT(39.9042, 116.4074, "Asia/Shanghai");             /* Beijing */
    AT(31.2304, 121.4737, "Asia/Shanghai");             /* Shanghai */
    AT(22.3193, 114.1694, "Asia/Shanghai");             /* Hong Kong: +08 */
    AT(25.0330, 121.5654, "Asia/Taipei");               /* Taipei */
    AT(37.5665, 126.9780, "Asia/Seoul");                /* Seoul */
    AT(35.6762, 139.6503, "Asia/Tokyo");                /* Tokyo */
    AT(43.0618, 141.3545, "Asia/Tokyo");                /* Sapporo */
    AT(26.2124, 127.6809, "Asia/Tokyo");                /* Naha */
    AT(43.1155, 131.8855, "Asia/Vladivostok");          /* Vladivostok */
    AT(55.0084, 82.9357, "Asia/Novosibirsk");           /* Novosibirsk */
    AT(56.8389, 60.6057, "Asia/Yekaterinburg");         /* Yekaterinburg */
    AT(47.8864, 106.9057, "Asia/Ulaanbaatar");          /* Ulaanbaatar */
    AT(43.2220, 76.8512, "Asia/Almaty");                /* Almaty */
    AT(-33.8688, 151.2093, "Australia/Sydney");         /* Sydney */
    AT(-35.2809, 149.1300, "Australia/Sydney");         /* Canberra */
    AT(-37.8136, 144.9631, "Australia/Melbourne");      /* Melbourne */
    AT(-27.4698, 153.0251, "Australia/Brisbane");       /* Brisbane */
    AT(-34.9285, 138.6007, "Australia/Adelaide");       /* Adelaide */
    AT(-31.9505, 115.8605, "Australia/Perth");          /* Perth */
    AT(-12.4634, 130.8456, "Australia/Darwin");         /* Darwin */
    AT(-42.8821, 147.3272, "Australia/Hobart");         /* Hobart */
    AT(-31.9530, 141.4530, "Australia/Broken_Hill");    /* Broken Hill */
    AT(-36.8485, 174.7633, "Pacific/Auckland");         /* Auckland */
    AT(-41.2865, 174.7762, "Pacific/Auckland");         /* Wellington */
    AT(-43.9535, -176.5597, "Pacific/Chatham");         /* Waitangi, Chatham */
    AT(-18.1416, 178.4419, "Pacific/Fiji");             /* Suva */
    AT(-23.5505, -46.6333, "America/Sao_Paulo");        /* Sao Paulo */
    AT(-34.6037, -58.3816, "America/Argentina/Buenos_Aires");   /* Buenos Aires */
    AT(-34.9011, -56.1645, "America/Montevideo");       /* Montevideo */
    AT(-33.4489, -70.6693, "America/Santiago");         /* Santiago */
    AT(-53.1638, -70.9171, "America/Punta_Arenas");     /* Punta Arenas */
    AT(-12.0464, -77.0428, "America/Lima");             /* Lima */
    AT(4.7110, -74.0721, "America/Bogota");             /* Bogota */
    AT(10.4806, -66.9036, "America/Caracas");           /* Caracas */
    AT(-3.1190, -60.0217, "America/Manaus");            /* Manaus */
    AT(-16.4897, -68.1193, "America/La_Paz");           /* La Paz */
    AT(-25.2637, -57.5759, "America/Asuncion");         /* Asuncion */
    AT(-51.6977, -57.8517, "Atlantic/Stanley");         /* Stanley */
}

/* near the borders the rectangles follow */
static void borders(void)
{
    AT(31.7619, -106.4850, "America/Denver");           /* El Paso: Mountain */
    AT(31.6904, -106.4245, "America/Denver");           /* Ciudad Juarez: US Mountain rules too */
    AT(31.4638, -100.4370, "America/Chicago");          /* San Angelo */
    AT(32.5149, -117.0382, "America/Los_Angeles");      /* Tijuana's border: US Pacific rules too */
    AT(32.7157, -117.1611, "America/Los_Angeles");      /* San Diego */
    AT(41.5934, -87.3464, "America/Chicago");           /* Gary, NW Indiana */
    AT(41.6764, -86.2520, "America/New_York");          /* South Bend */
    AT(39.7684, -86.1581, "America/New_York");          /* Indianapolis */
    AT(37.9716, -87.5711, "America/Chicago");           /* Evansville, SW Indiana */
    AT(38.2527, -85.7585, "America/New_York");          /* Louisville */
    AT(37.7719, -87.1112, "America/Chicago");           /* Owensboro */
    AT(36.1627, -86.7816, "America/Chicago");           /* Nashville */
    AT(35.9606, -83.9207, "America/New_York");          /* Knoxville */
    AT(35.0456, -85.3097, "America/New_York");          /* Chattanooga */
    AT(33.5186, -86.8104, "America/Chicago");           /* Birmingham */
    AT(33.7490, -84.3880, "America/New_York");          /* Atlanta */
    AT(32.4610, -84.9877, "America/New_York");          /* Columbus, GA */
    AT(30.4383, -84.2807, "America/New_York");          /* Tallahassee */
    AT(30.4213, -87.2169, "America/Chicago");           /* Pensacola */
    AT(42.3314, -83.0458, "America/New_York");          /* Detroit */
    AT(45.1078, -87.6143, "America/Chicago");           /* Menominee, Michigan's UP */
    AT(45.7453, -87.0646, "America/New_York");          /* Escanaba */
    AT(46.8083, -100.7837, "America/Chicago");          /* Bismarck */
    AT(46.8792, -102.7896, "America/Denver");           /* Dickinson, SW North Dakota */
    AT(44.3683, -100.3510, "America/Chicago");          /* Pierre */
    AT(44.0805, -103.2310, "America/Denver");           /* Rapid City */
    AT(41.1240, -100.7654, "America/Chicago");          /* North Platte */
    AT(41.8666, -103.6672, "America/Denver");           /* Scottsbluff */
    AT(39.3511, -101.7102, "America/Denver");           /* Goodland, Kansas */
    AT(35.2220, -101.8313, "America/Chicago");          /* Amarillo */
    AT(43.6150, -116.2023, "America/Denver");           /* Boise */
    AT(47.6777, -116.7805, "America/Los_Angeles");      /* Coeur d'Alene */
    AT(48.3809, -89.2477, "America/Toronto");           /* Thunder Bay */
    AT(49.7670, -94.4894, "America/Winnipeg");          /* Kenora */
    AT(49.5120, -115.7690, "America/Edmonton");         /* Cranbrook, BC: Mountain */
    AT(55.7596, -120.2353, "America/Dawson_Creek");     /* Dawson Creek */
    AT(51.0486, -57.1250, "America/St_Johns");          /* L'Anse-au-Clair coast */
    AT(53.3017, -60.3261, "America/Goose_Bay");         /* Happy Valley-Goose Bay */
    AT(46.0878, -64.7782, "America/Halifax");           /* Moncton */
    AT(44.9061, -66.9897, "America/New_York");          /* Eastport, Maine */
    AT(51.1290, 1.3080, "Europe/London");               /* Dover */
    AT(50.9513, 1.8587, "Europe/Paris");                /* Calais */
    AT(60.7105, 28.7490, "Europe/Moscow");              /* Vyborg */
    AT(60.9827, 25.6612, "Europe/Helsinki");            /* Lahti */
    AT(65.8481, 24.1466, "Europe/Helsinki");            /* Tornio */
    AT(65.8333, 23.9000, "Europe/Berlin");              /* Haparanda, Sweden */
    AT(36.1408, -5.3536, "Europe/Madrid");              /* Gibraltar: CET, named for Spain */
    AT(35.7595, -5.8340, "Africa/Casablanca");          /* Tangier */
    AT(36.7538, 3.0588, "Africa/Algiers");              /* Algiers */
    AT(-28.0167, 153.4000, "Australia/Brisbane");       /* Gold Coast */
    AT(-28.1786, 153.5376, "Australia/Sydney");         /* Tweed Heads */
}

/* the sea: nothing, the nautical offset */
static void sea(void)
{
    AT(30.0, -40.0, "-");                               /* the mid-Atlantic */
    AT(0.0, -140.0, "-");                               /* the mid-Pacific */
    AT(-40.0, 90.0, "-");                               /* the Indian Ocean */
    CHECK_EQ(tz_nautical_q(E6(-40.0)), -12);            /* -2.67 h: -3 */
    CHECK_EQ(tz_nautical_q(E6(-140.0)), -36);
    CHECK_EQ(tz_nautical_q(E6(90.0)), 24);
    CHECK_EQ(tz_nautical_q(E6(-7.4)), 0);
    CHECK_EQ(tz_nautical_q(E6(-7.5)), -4);              /* half an hour: away from 0 */
    CHECK_EQ(tz_nautical_q(E6(7.5)), 4);
    CHECK_EQ(tz_nautical_q(E6(180.0)), 48);
    CHECK_EQ(tz_nautical_q(E6(-180.0)), -48);
    CHECK_EQ(tz_nautical_q(E6(0.0)), 0);
    CHECK_EQ(tz_find(E6(90.0), E6(0.0)), -1);           /* the pole, the box edges */
    CHECK_EQ(tz_find(E6(0.0), E6(180.0)), -1);
}

static struct tz_now fix_at(double lat, double lon, int y, int mo, int d, int hh, int mm, uint32_t ms)
{
    struct tz_now n = { 0 };

    n.fix = 1;
    n.lat_e6 = E6(lat), n.lon_e6 = E6(lon);
    n.time_ok = 1;
    n.y = y, n.mo = mo, n.d = d, n.hh = hh, n.mm = mm;
    n.now_ms = ms;
    return n;
}

static void steps(void)
{
    struct tz_auto a = { 0 };
    struct tz_now n = { 0 };
    char t[48];

    /* Manual: the offset set, whatever was picked */
    CHECK_EQ(tz_use_q(&a, 0, -20), -20);
    /* no fix yet: nothing picked, the manual offset in Auto too */
    n.time_ok = 1, n.y = 2026, n.mo = 12, n.d = 16, n.hh = 14, n.mm = 46;
    tz_auto_step(&a, &n);
    CHECK_EQ(a.have, 0);
    CHECK_EQ(tz_use_q(&a, 1, -20), -20);
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "waiting for a GPS fix"));

    /* Boston in December: EST */
    n = fix_at(42.3601, -71.0589, 2026, 12, 16, 14, 46, 1000);
    tz_auto_step(&a, &n);
    CHECK_EQ(a.have, 1);
    CHECK_EQ(tz_use_q(&a, 1, 0), -20);
    CHECK_EQ(tz_use_q(&a, 0, 8), 8);                    /* Manual left alone */
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "America/New_York"));
    /* the fix lost: the zone kept, DST still from the GPS's time */
    n.fix = 0;
    n.y = 2027, n.mo = 3, n.d = 14, n.hh = 6, n.mm = 59, n.now_ms = 2000;
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), -20);
    n.hh = 7, n.mm = 0;                                 /* the minute DST starts */
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), -16);
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "America/New_York DST"));
    /* no time either: the last offset kept */
    n.time_ok = 0;
    n.mo = 12;
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), -16);
    /* a small move within the hour: not looked up again */
    n = fix_at(42.40, -71.10, 2027, 7, 1, 12, 0, 3000);
    tz_auto_step(&a, &n);
    CHECK_EQ((int)a.at_ms, 1000);
    CHECK_EQ(tz_use_q(&a, 1, 0), -16);
    /* an hour later: looked up again */
    n.now_ms = 1000 + TZ_RECHECK_MS;
    tz_auto_step(&a, &n);
    CHECK_EQ((int)a.at_ms, (int)(1000 + TZ_RECHECK_MS));
    /* driven to Phoenix: MST, no DST in July */
    n = fix_at(33.4484, -112.0740, 2027, 7, 1, 20, 0, 1000 + TZ_RECHECK_MS + 5000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), -28);
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "America/Phoenix"));
    /* Regina, Tokyo: no DST either */
    n = fix_at(50.4452, -104.6189, 2027, 7, 1, 20, 0, 1000 + TZ_RECHECK_MS + 6000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), -24);
    n = fix_at(35.6762, 139.6503, 2027, 7, 1, 20, 0, 1000 + TZ_RECHECK_MS + 7000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), 36);
    /* Sydney in January (summer, DST), Auckland in July (winter) */
    n = fix_at(-33.8688, 151.2093, 2027, 1, 10, 0, 0, 1000 + TZ_RECHECK_MS + 8000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), 44);
    n = fix_at(-36.8485, 174.7633, 2027, 7, 10, 0, 0, 1000 + TZ_RECHECK_MS + 9000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), 48);
    /* London in July, Berlin in January */
    n = fix_at(51.5074, -0.1278, 2027, 7, 1, 12, 0, 1000 + TZ_RECHECK_MS + 10000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), 4);
    n = fix_at(52.52, 13.405, 2028, 1, 1, 12, 0, 1000 + TZ_RECHECK_MS + 11000);
    tz_auto_step(&a, &n);
    CHECK_EQ(tz_use_q(&a, 1, 0), 4);
    /* out to sea: the nautical offset, said to be approximate */
    n = fix_at(30.0, -40.0, 2028, 1, 1, 12, 0, 1000 + TZ_RECHECK_MS + 12000);
    tz_auto_step(&a, &n);
    CHECK_EQ(a.zone, -1);
    CHECK_EQ(tz_use_q(&a, 1, 0), -12);
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "Sea UTC-3 (approx.)"));
    n = fix_at(-40.0, 90.0, 2028, 1, 1, 12, 0, 1000 + TZ_RECHECK_MS + 13000);
    tz_auto_step(&a, &n);
    tz_text(t, sizeof t, &a);
    CHECK(same(t, "Sea UTC+6 (approx.)"));
    /* the task clock wrapping: still an hour */
    a.at_ms = 0xFFFFF000u;
    n.now_ms = 0xFFFFF000u + 1000;
    n.lat_e6 = a.lat_e6, n.lon_e6 = a.lon_e6;
    tz_auto_step(&a, &n);
    CHECK_EQ((int)a.at_ms, (int)0xFFFFF000u);
    n.now_ms = 0xFFFFF000u + TZ_RECHECK_MS;
    tz_auto_step(&a, &n);
    CHECK_EQ((int)a.at_ms, (int)(0xFFFFF000u + TZ_RECHECK_MS));
}

static void texts(void)
{
    char t[16];

    tz_offset_text(t, sizeof t, -20);
    CHECK(same(t, "UTC-05:00"));
    tz_offset_text(t, sizeof t, 22);
    CHECK(same(t, "UTC+05:30"));
    tz_offset_text(t, sizeof t, 0);
    CHECK(same(t, "UTC+00:00"));
    tz_offset_text(t, sizeof t, -14);
    CHECK(same(t, "UTC-03:30"));
    tz_offset_text(t, sizeof t, 51);
    CHECK(same(t, "UTC+12:45"));
}

int main(void)
{
    dates();
    rules();
    vectors();
    table();
    cities();
    borders();
    sea();
    steps();
    texts();
    return check_done("test_tz");
}

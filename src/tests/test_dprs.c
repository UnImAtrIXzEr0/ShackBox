/* dprs.c: D-STAR position reports in the slow data. The GPS-A CRC against
 * the example in AE5PL's D-PRS paper; APRS positions (plain, compressed,
 * with a time, ambiguous) against values worked from the APRS 1.0.1
 * rules; NMEA sentences with their checksums; the lines put together
 * from 6-byte blocks, with other blocks between, frames lost, bad
 * characters and long lines. */
#include <stdio.h>
#include "host.h"
#include "lib.h"
#include "dprs.h"

/* "$$CRCxxxx," in front of @body, its CRC over body and the CR */
static void gpsa(char *out, int size, const char *body)
{
    char b[DPRS_LINE + 2];
    int n = (int)strlen(body);

    memcpy(b, body, (unsigned)n);
    b[n] = '\r';
    snprintf(out, (size_t)size, "$$CRC%04X,%s", dprs_crc(b, n + 1), body);
}

/* @text through blocks of @per characters (mini header 0x30 | per) */
static int feed(dprs_rx *d, const char *text, int per, const char *my, struct dprs_pos *out, int *count)
{
    int n = (int)strlen(text), got = 0;

    for (int i = 0; i < n; i += per) {
        uint8_t blk[6] = { 0x66, 0x66, 0x66, 0x66, 0x66, 0x66 };
        int k = n - i < per ? n - i : per;

        blk[0] = (uint8_t)(0x30 | k);
        memcpy(&blk[1], &text[i], (unsigned)k);
        if (dprs_block(d, blk, my, out)) {
            got = 1;
            if (count)
                (*count)++;
        }
    }
    return got;
}

/* within 10 millionths of a degree (about a metre): the example's figures are rounded */
#define NEAR(a, b) CHECK((a) - (b) <= 10 && (b) - (a) <= 10)

int main(void)
{
    static const char ae5pl[] = "$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/";
    static const char gga[] = "$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47";
    static const char rmc[] = "$GPRMC,123519,A,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W*6A";
    char call[DPRS_CALL], sym[2], line[DPRS_LINE + 16], text[512];
    int32_t lat, lon;
    dprs_rx d;
    struct dprs_pos p;
    int count;

    /* the CRC: AE5PL's example line, over the call to the CR included */
    CHECK_EQ(dprs_crc("AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/\r", 44), 0xCE3E);
    CHECK(dprs_crc("AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/", 43) != 0xCE3E);   /* CR left out */

    /* ... the whole line: the source and the place */
    CHECK_EQ(dprs_gpsa(ae5pl, (int)strlen(ae5pl), call, &lat, &lon, sym), 0);
    CHECK_STR(call, "AE5PL-T");
    CHECK_EQ(lat, 33039833);            /* 33 deg 2.39 min */
    CHECK_EQ(lon, -96744333);           /* 96 deg 44.66 min W */
    CHECK(sym[0] == '/' && sym[1] == '>');
    /* the CRC in small letters reads the same */
    CHECK_EQ(dprs_gpsa("$$CRCce3e,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/", 53, call, &lat, &lon, sym), 0);

    /* any character changed, or one missing: refused by the CRC */
    {
        int n = (int)strlen(ae5pl), refused = 0;

        for (int i = 10; i < n; i++) {
            memcpy(line, ae5pl, (unsigned)n);
            line[i] ^= 0x01;
            refused += dprs_gpsa(line, n, call, &lat, &lon, sym) == -2;
            memcpy(line, ae5pl, (unsigned)i);
            memcpy(line + i, ae5pl + i + 1, (unsigned)(n - i - 1));
            refused += dprs_gpsa(line, n - 1, call, &lat, &lon, sym) == -2;
        }
        CHECK_EQ(refused, 2 * (n - 10));
    }
    CHECK_EQ(dprs_gpsa("$$CRCCE3G,AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/", 53, call, &lat, &lon, sym), -2);
    CHECK_EQ(dprs_gpsa("$$CRCCE3E AE5PL-T>API282,DSTAR*:!3302.39N/09644.66W>/", 53, call, &lat, &lon, sym), -2);
    CHECK_EQ(dprs_gpsa("$$CRC", 5, call, &lat, &lon, sym), -2);

    /* a good CRC on a line without a position: no position */
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:>on the air");
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7 API705,DSTAR*:!3302.39N/09644.66W>");     /* no '>' */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:!9302.39N/09644.66W>");     /* past the pole */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:!3362.39N/09644.66W>");     /* 62 minutes */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:!3302.39X/09644.66W>");     /* no hemisphere */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:!3302.39N/18144.66E>");     /* past 180 */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);
    gpsa(line, sizeof line, "N0CALL-7>API705,DSTAR*:!3302.39N/09644.66W");      /* cut short */
    CHECK_EQ(dprs_gpsa(line, (int)strlen(line), call, &lat, &lon, sym), -1);

    /* APRS positions: south and east, '=' and the times of STD 7.0 6.8 */
    CHECK_EQ(dprs_aprs_pos("=3351.30S\\15112.50E-", 20, &lat, &lon, sym), 0);
    CHECK_EQ(lat, -33855000);
    CHECK_EQ(lon, 151208333);
    CHECK(sym[0] == '\\' && sym[1] == '-');
    CHECK_EQ(dprs_aprs_pos("/010710z3302.39N/09644.66W>", 27, &lat, &lon, sym), 0);
    CHECK_EQ(lat, 33039833);
    CHECK_EQ(dprs_aprs_pos("/072130h3302.39N/09644.66W>", 27, &lat, &lon, sym), 0);
    CHECK_EQ(dprs_aprs_pos("@______z3302.39N/09644.66W>", 27, &lat, &lon, sym), 0);  /* no time yet */
    CHECK_EQ(dprs_aprs_pos("/0107103302.39N/09644.66W>", 26, &lat, &lon, sym), -1);  /* no time letter */
    /* ambiguity: the hundredths and tenths of a minute left out */
    CHECK_EQ(dprs_aprs_pos("!3302.  N/09644.  W>", 20, &lat, &lon, sym), 0);
    CHECK_EQ(lat, 33033333);
    CHECK_EQ(lon, -96733333);
    /* compressed (APRS 1.0.1 chapter 9's example): 49 deg 30 min N, 72 deg 45 min W */
    CHECK_EQ(dprs_aprs_pos("!/5L!!<*e7>7P[", 14, &lat, &lon, sym), 0);
    NEAR(lat, 49500000);
    NEAR(lon, -72750000);
    CHECK(sym[0] == '/' && sym[1] == '>');
    CHECK_EQ(dprs_aprs_pos("!/5L!~<*e7>7P[", 14, &lat, &lon, sym), -1);  /* '~' is not base 91 */
    /* not the sender's own place: Mic-E, objects, messages, status */
    CHECK_EQ(dprs_aprs_pos("`(_fn\"Oj/", 9, &lat, &lon, sym), -1);
    CHECK_EQ(dprs_aprs_pos(";LEADER   *092345z4903.50N/07201.75W>", 37, &lat, &lon, sym), -1);
    CHECK_EQ(dprs_aprs_pos(":N0CALL   :hi", 13, &lat, &lon, sym), -1);
    CHECK_EQ(dprs_aprs_pos("", 0, &lat, &lon, sym), -1);

    /* NMEA: GGA and RMC (the usual examples), GLL; checksums; no fix */
    CHECK_EQ(dprs_nmea(gga, (int)strlen(gga), &lat, &lon), 0);
    CHECK_EQ(lat, 48117300);            /* 48 deg 7.038 min */
    CHECK_EQ(lon, 11516667);            /* 11 deg 31 min E */
    CHECK_EQ(dprs_nmea(rmc, (int)strlen(rmc), &lat, &lon), 0);
    CHECK_EQ(lat, 48117300);
    CHECK_EQ(dprs_nmea("$GPGLL,4916.45,N,12311.12,W,225444,A*31", 39, &lat, &lon), 0);
    CHECK_EQ(lat, 49274167);
    CHECK_EQ(lon, -123185333);
    CHECK_EQ(dprs_nmea("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*48", 66, &lat, &lon), -2);
    CHECK_EQ(dprs_nmea("$GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,", 63, &lat, &lon), -2);
    CHECK_EQ(dprs_nmea("$GPGGA,123519,4807.038,N,01131.001,E,1,08,0.9,545.4,M,46.9,M,,*47", 66, &lat, &lon), -2);
    {   /* a sentence saying there is no fix: no position (AE5PL: not shown when not in lock) */
        static const char *const nofix[] = {
            "GPGGA,123519,4807.038,N,01131.000,E,0,00,,,M,,M,,",
            "GPRMC,123519,V,4807.038,N,01131.000,E,022.4,084.4,230394,003.1,W",
            "GPGLL,4916.45,N,12311.12,W,225444,V",
            "GPGSV,3,1,11,03,03,111,00,04,15,270,00,06,01,010,00,13,06,292,00",
            "GPRMC,123519,A,,,,,022.4,084.4,230394,003.1,W",
        };
        for (int i = 0; i < 5; i++) {
            int sum = 0;

            for (const char *c = nofix[i]; *c; c++)
                sum ^= (uint8_t)*c;
            snprintf(line, sizeof line, "$%s*%02X", nofix[i], sum);
            CHECK_EQ(dprs_nmea(line, (int)strlen(line), &lat, &lon), -1);
        }
    }
    /* another talker (GN: GPS and GLONASS) reads the same */
    {
        int sum = 0;
        const char *s = "GNGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,";

        for (const char *c = s; *c; c++)
            sum ^= (uint8_t)*c;
        snprintf(line, sizeof line, "$%s*%02X", s, sum);
        CHECK_EQ(dprs_nmea(line, (int)strlen(line), &lat, &lon), 0);
        CHECK_EQ(lat, 48117300);
    }

    /* ---- lines from blocks */

    /* GPS-A: the header's call names it; without a header, the report's
     * own call, its SSID cut (as the RX HISTORY names the caller) */
    dprs_init(&d);
    snprintf(text, sizeof text, "%s\r", ae5pl);
    count = 0;
    CHECK(feed(&d, text, 5, "AE5PL", &p, &count));
    CHECK_EQ(count, 1);
    CHECK_STR(p.call, "AE5PL");
    CHECK_EQ(p.kind, DPRS_GPSA);
    CHECK_EQ(p.lat_e6, 33039833);
    CHECK_EQ(p.lon_e6, -96744333);
    CHECK(feed(&d, text, 3, "", &p, 0));        /* any block length (1..5) */
    CHECK_STR(p.call, "AE5PL");
    CHECK(feed(&d, text, 1, "W1XYZ", &p, 0));
    CHECK_STR(p.call, "W1XYZ");
    /* CR LF, and a LF first: the same */
    snprintf(text, sizeof text, "\n%s\r\n", ae5pl);
    CHECK(feed(&d, text, 4, "", &p, 0));

    /* blocks of other kinds between (a message, the header resent,
     * filler): the line goes on through them */
    dprs_init(&d);
    {
        static const uint8_t other[3][6] = {
            { 0x40, 'H', 'E', 'L', 'L', 'O' }, { 0x55, 1, 2, 3, 4, 5 }, { 0x66, 0x66, 0x66, 0x66, 0x66, 0x66 },
        };
        int n = (int)strlen(ae5pl), got = 0;

        snprintf(text, sizeof text, "%s\r", ae5pl);
        n++;
        for (int i = 0, k = 0; i < n; i += 5, k++) {
            uint8_t blk[6];
            int m = n - i < 5 ? n - i : 5;

            blk[0] = (uint8_t)(0x30 | m);
            memcpy(&blk[1], &text[i], (unsigned)m);
            got += dprs_block(&d, other[k % 3], "", &p);
            got += dprs_block(&d, blk, "", &p);
        }
        CHECK_EQ(got, 1);
        CHECK_STR(p.call, "AE5PL");
    }
    /* a block of mini header 0x30 or 0x36 (no length 1..5): not taken */
    {
        uint8_t blk[6] = { 0x30, '$', '$', 'C', 'R', 'C' };

        dprs_init(&d);
        CHECK_EQ(dprs_block(&d, blk, "", &p), 0);
        CHECK_EQ(d.n, 0);
        blk[0] = 0x36;
        CHECK_EQ(dprs_block(&d, blk, "", &p), 0);
        CHECK_EQ(d.n, 0);
    }

    /* frames lost in a line: that line dropped (even though the rest
     * could pass), the next taken */
    dprs_init(&d);
    {
        char good[DPRS_LINE + 16];

        gpsa(good, sizeof good, "N0CALL-9>API705,DSTAR*:!4130.00N/07230.00W>");
        snprintf(text, sizeof text, "%s\r", ae5pl);
        count = 0;
        feed(&d, "$$CRCCE3E,AE5PL-T>API2", 5, "", &p, &count);
        dprs_gap(&d);
        feed(&d, "82,DSTAR*:!3302.39N/09644.66W>/\r", 5, "", &p, &count);
        CHECK_EQ(count, 0);             /* nothing was cut out of it, yet it is not trusted */
        CHECK_EQ(d.gaps, 1);
        snprintf(text, sizeof text, "%s\r", good);
        CHECK(feed(&d, text, 5, "", &p, &count));
        CHECK_EQ(count, 1);
        CHECK_STR(p.call, "N0CALL");
        CHECK_EQ(p.lat_e6, 41500000);
        CHECK_EQ(p.lon_e6, -72500000);
    }
    /* a gap that took the carriage return: the broken line runs into the
     * next, which starts again at its '$' */
    dprs_init(&d);
    count = 0;
    feed(&d, "$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.3", 5, "", &p, &count);
    dprs_gap(&d);                       /* "9N/09644.66W>/\r" lost */
    snprintf(text, sizeof text, "%s\r", ae5pl);
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 1);
    /* the lost part made up of other characters: refused by the CRC, never a wrong place */
    dprs_init(&d);
    count = 0;
    feed(&d, "$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.39N/09645.66W>/\r", 5, "", &p, &count);
    CHECK_EQ(count, 0);
    CHECK_EQ(d.crc_bad, 1);
    /* characters that cannot be in a line, and a line too long: dropped */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "$$CRCCE3E,AE5PL-T>API282,DSTAR*:!3302.39N\x01/09644.66W>/\r");
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 0);
    memset(text, 'A', 300);
    text[300] = '\r';
    text[301] = 0;
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 0);
    CHECK(d.n == 0 && !d.bad);
    snprintf(text, sizeof text, "%s\r", ae5pl);         /* and the next is fine */
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 1);

    /* GPS mode: GGA, RMC, then the identification line. With a header:
     * named by it at once (the same place twice: the ring keeps one) */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "%s\r%s\rN0CALL A,HELLO FROM N0CALL    \r", gga, rmc);
    feed(&d, text, 5, "N0CALL", &p, &count);
    CHECK_EQ(count, 2);
    CHECK_STR(p.call, "N0CALL");
    CHECK_EQ(p.kind, DPRS_NMEA);
    CHECK_EQ(p.lat_e6, 48117300);
    CHECK_EQ(p.lon_e6, 11516667);
    /* without one: named by the identification line, once it comes */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "%s\r%s\r", gga, rmc);
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 0);
    feed(&d, "N0CALL A,HELLO FROM N0CALL    \r", 5, "", &p, &count);
    CHECK_EQ(count, 1);
    CHECK_STR(p.call, "N0CALL");
    CHECK_EQ(p.lat_e6, 48117300);
    snprintf(text, sizeof text, "%s\r", gga);   /* then at once */
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 2);
    /* an identification line that is not a call: nothing */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "%s\rHELLO  A,NOT A CALL          \r", gga);
    feed(&d, text, 5, "", &p, &count);
    CHECK_EQ(count, 0);
    /* a new transmission forgets the last one's fix and call */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "%s\r", gga);
    feed(&d, text, 5, "", &p, &count);
    dprs_reset(&d);
    feed(&d, "N0CALL A,HELLO FROM N0CALL    \r", 5, "", &p, &count);
    CHECK_EQ(count, 0);
    /* an NMEA sentence with a bit wrong: counted, no place */
    dprs_init(&d);
    count = 0;
    snprintf(text, sizeof text, "%s\r", gga);
    text[20] ^= 0x02;
    feed(&d, text, 5, "N0CALL", &p, &count);
    CHECK_EQ(count, 0);
    CHECK_EQ(d.sum_bad, 1);

    return check_done("dprs");
}

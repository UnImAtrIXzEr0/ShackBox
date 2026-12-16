/*
 * Meter frame decoders. Written from the protocol descriptions listed in
 * docs/PROVENANCE.md (libreble/multimeter docs, MIT; DeanCording/owonb35,
 * MIT; bendtherules/multimeter-connect-web, MIT). No code was copied.
 * Decoded from documentation only: never run against a real meter.
 *
 * SPDX-License-Identifier: MIT
 */
#include "dmm_core.h"

#include <string.h>

static void reading_clear(dmm_reading_t *r)
{
    memset(r, 0, sizeof(*r));
    r->fn = DMM_FN_OTHER;
    r->base = DMM_BASE_NONE;
}

/* ---- OWON "plus" (B35T+, B41T+, OW18E, CM2100B): 6 bytes ---------------- */

static const struct {
    uint8_t fn;
    uint8_t base;
} OWON_FN[14] = {
    {DMM_FN_VDC, DMM_BASE_V},      /* 0 DC V */
    {DMM_FN_VAC, DMM_BASE_V},      /* 1 AC V */
    {DMM_FN_ADC, DMM_BASE_A},      /* 2 DC A */
    {DMM_FN_AAC, DMM_BASE_A},      /* 3 AC A */
    {DMM_FN_OHM, DMM_BASE_OHM},    /* 4 ohm */
    {DMM_FN_CAP, DMM_BASE_FARAD},  /* 5 F */
    {DMM_FN_HZ, DMM_BASE_HZ},      /* 6 Hz */
    {DMM_FN_DUTY, DMM_BASE_PCT},   /* 7 % */
    {DMM_FN_TEMPC, DMM_BASE_DEGC}, /* 8 degC */
    {DMM_FN_TEMPF, DMM_BASE_DEGF}, /* 9 degF */
    {DMM_FN_DIODE, DMM_BASE_V},    /* 10 diode */
    {DMM_FN_CONT, DMM_BASE_OHM},   /* 11 continuity */
    {DMM_FN_OTHER, DMM_BASE_NONE}, /* 12 hFE */
    {DMM_FN_NCV, DMM_BASE_NONE},   /* 13 NCV */
};

int dmm_decode_owon_plus(const uint8_t *f, size_t n, dmm_reading_t *r)
{
    if (!f || !r)
        return DMM_E_ARG;
    reading_clear(r);
    if (n != 6)
        return DMM_E_LEN;

    uint16_t w0 = (uint16_t)(f[0] | (f[1] << 8));
    uint16_t w1 = (uint16_t)(f[2] | (f[3] << 8));
    uint16_t w2 = (uint16_t)(f[4] | (f[5] << 8));

    unsigned func = (w0 >> 6) & 0xFu;
    unsigned scale = (w0 >> 3) & 0x7u;
    unsigned dec = w0 & 0x7u;

    if (func >= sizeof(OWON_FN) / sizeof(OWON_FN[0]))
        return DMM_E_FIELD;

    r->fn = (dmm_fn_t)OWON_FN[func].fn;
    r->base = (dmm_base_t)OWON_FN[func].base;
    /* prefix index 0..7 = p n u m (none) k M G */
    r->exp10 = (int8_t)(((int)scale - 4) * 3);

    if (w1 & 0x0001u)
        r->flags |= DMM_F_HOLD;
    if (w1 & 0x0002u)
        r->flags |= DMM_F_REL;
    if (w1 & 0x0004u)
        r->flags |= DMM_F_AUTO;
    if (w1 & 0x0008u)
        r->flags |= DMM_F_LOWBAT;
    if (w1 & 0x0010u)
        r->flags |= DMM_F_MIN;
    if (w1 & 0x0020u)
        r->flags |= DMM_F_MAX;

    /* decimal code 6 = "U.L", 7 = "O.L"; flag bit 6 = OL */
    if (dec >= 6 || (w1 & 0x0040u)) {
        r->overload = 1;
        return DMM_OK;
    }
    int32_t mag = (int32_t)(w2 & 0x7FFFu);
    r->mant = (w2 & 0x8000u) ? -mag : mag;
    r->decimals = (uint8_t)dec;
    return DMM_OK;
}

/* ---- Old OWON B35/B35T: 14-byte text frame -------------------------------- */

static int one_bit_set(unsigned v)
{
    return v != 0 && (v & (v - 1)) == 0;
}

int dmm_decode_owon_old(const uint8_t *f, size_t n, dmm_reading_t *r)
{
    if (!f || !r)
        return DMM_E_ARG;
    reading_clear(r);
    if (n != 14)
        return DMM_E_LEN;
    if (f[12] != 0x0D || f[13] != 0x0A)
        return DMM_E_HEADER;
    if ((f[0] != '+' && f[0] != '-') || f[5] != ' ')
        return DMM_E_FIELD;

    uint8_t mode = f[7], b8 = f[8], b9 = f[9], b10 = f[10];

    if (mode & 0x02u)
        r->flags |= DMM_F_HOLD;
    if (mode & 0x04u)
        r->flags |= DMM_F_REL;
    if (mode & 0x20u)
        r->flags |= DMM_F_AUTO;
    if (b8 & 0x20u)
        r->flags |= DMM_F_MAX;
    if (b8 & 0x10u)
        r->flags |= DMM_F_MIN;
    if (b8 & 0x08u)
        r->flags |= DMM_F_LOWBAT;

    /* prefix: byte 8 bit 1 nano; byte 9 bits 7..4 = u m k M */
    unsigned pfx = (b8 & 0x02u) ? 1u : 0u;
    pfx |= (unsigned)(b9 & 0xF0u);
    if (pfx && !one_bit_set(pfx))
        return DMM_E_FIELD;
    if (pfx == 0x01u)
        r->exp10 = -9;
    else if (pfx == 0x80u)
        r->exp10 = -6;
    else if (pfx == 0x40u)
        r->exp10 = -3;
    else if (pfx == 0x20u)
        r->exp10 = 3;
    else if (pfx == 0x10u)
        r->exp10 = 6;

    int is_ac = (mode & 0x08u) != 0;
    int cont = (b9 & 0x08u) != 0;
    int diode = (b9 & 0x04u) != 0;
    int pct = (b9 & 0x02u) != 0;
    unsigned base = b10 & 0xEFu; /* bit 4 (hFE) handled below */

    if (b10 & 0x10u)
        return DMM_E_UNSUPPORTED; /* hFE: no unit on the DMM1 line */
    if (base && !one_bit_set(base))
        return DMM_E_FIELD;
    if (pct && base)
        return DMM_E_FIELD;

    if (pct) {
        r->base = DMM_BASE_PCT;
        r->fn = DMM_FN_DUTY;
    } else if (base == 0x80u || (base == 0 && diode)) {
        r->base = DMM_BASE_V;
        r->fn = diode ? DMM_FN_DIODE : (is_ac ? DMM_FN_VAC : DMM_FN_VDC);
    } else if (base == 0x40u) {
        r->base = DMM_BASE_A;
        r->fn = is_ac ? DMM_FN_AAC : DMM_FN_ADC;
    } else if (base == 0x20u || (base == 0 && cont)) {
        r->base = DMM_BASE_OHM;
        r->fn = cont ? DMM_FN_CONT : DMM_FN_OHM;
    } else if (base == 0x08u) {
        r->base = DMM_BASE_HZ;
        r->fn = DMM_FN_HZ;
    } else if (base == 0x04u) {
        r->base = DMM_BASE_FARAD;
        r->fn = DMM_FN_CAP;
    } else if (base == 0x02u) {
        r->base = DMM_BASE_DEGC;
        r->fn = DMM_FN_TEMPC;
    } else if (base == 0x01u) {
        r->base = DMM_BASE_DEGF;
        r->fn = DMM_FN_TEMPF;
    } else {
        return DMM_E_FIELD;
    }

    if (f[1] == '?' && f[4] == '?') {
        r->overload = 1;
        return DMM_OK;
    }
    int32_t v = 0;
    for (int i = 1; i <= 4; i++) {
        if (f[i] < '0' || f[i] > '9')
            return DMM_E_FIELD;
        v = v * 10 + (f[i] - '0');
    }
    r->mant = (f[0] == '-') ? -v : v;
    switch (f[6]) {
    case '1': r->decimals = 3; break;
    case '2': r->decimals = 2; break;
    case '4': r->decimals = 1; break;
    default: r->decimals = 0; break;
    }
    return DMM_OK;
}

/* ---- BDM (Aneng AN9002, ZOYI ZT-300AB, BSIDE, ...): 11 bytes ------------- */

static const uint8_t BDM_KEY[11] = {0x41, 0x21, 0x73, 0x55, 0xA2, 0xC1,
                                    0x32, 0x71, 0x66, 0xAA, 0x3B};

void dmm_bdm_descramble(const uint8_t in[11], uint8_t out[11])
{
    for (int i = 0; i < 11; i++)
        out[i] = (uint8_t)(in[i] ^ BDM_KEY[i]);
}

/* bit i of the 88-bit map, MSB of byte 0 is bit 0 */
static int bdm_bit(const uint8_t d[11], unsigned i)
{
    if (i >= 88)
        return 0;
    return (d[i >> 3] >> (7u - (i & 7u))) & 1;
}

/* Segment bits per digit, in the order the glyph keys below use. */
static const uint8_t BDM_DIGIT_BITS[4][7] = {
    {24, 25, 36, 37, 26, 38, 39},
    {32, 33, 44, 45, 34, 46, 47},
    {40, 41, 52, 53, 42, 54, 55},
    {48, 49, 60, 61, 50, 62, 63},
};
static const uint8_t BDM_DP_BITS[3] = {35, 43, 51};

static const struct {
    uint8_t key; /* first listed bit is the MSB of the 7-bit key */
    char ch;
} BDM_GLYPH[] = {
    {0x77, '0'}, {0x12, '1'}, {0x5D, '2'}, {0x5B, '3'}, {0x3A, '4'},
    {0x6B, '5'}, {0x6F, '6'}, {0x52, '7'}, {0x7F, '8'}, {0x7B, '9'},
    {0x7E, 'A'}, {0x07, 'U'}, {0x2D, 'T'}, {0x0F, 'O'}, {0x25, 'L'},
    {0x08, '-'}, /* middle segment alone: derived, not in a source table */
    {0x00, ' '},
};

enum {
    BDM_MINUS = 27, BDM_BUZZ = 28, BDM_REL = 30, BDM_LOWBAT = 31,
    BDM_DIODE = 56, BDM_DEGC = 57, BDM_DEGF = 58, BDM_HOLD = 59,
    BDM_NANO_F = 64, BDM_MICRO_F = 65, BDM_MILLI_F = 66, BDM_FARAD = 67,
    BDM_AC = 68, BDM_PCT = 69, BDM_MIN = 70, BDM_MAX = 71,
    BDM_AMP = 72, BDM_DC = 73, BDM_MILLI_V = 74, BDM_VOLT = 75,
    BDM_MEGA = 76, BDM_KILO = 77, BDM_OHM = 78, BDM_HZ = 79,
    BDM_MILLI_A = 84, BDM_MICRO_A = 85, BDM_AUTO = 87
};

int dmm_decode_bdm(const uint8_t *f, size_t n, dmm_reading_t *r)
{
    if (!f || !r)
        return DMM_E_ARG;
    reading_clear(r);
    if (n != 11)
        return DMM_E_LEN;
    if (f[0] != 0x1B || f[1] != 0x84)
        return DMM_E_HEADER;

    uint8_t d[11];
    dmm_bdm_descramble(f, d);
    if (d[2] != 3)
        return DMM_E_UNSUPPORTED; /* only the 11-byte "AB_300" layout */

    char txt[4];
    for (int k = 0; k < 4; k++) {
        unsigned key = 0;
        for (int s = 0; s < 7; s++)
            key = (key << 1) | (unsigned)bdm_bit(d, BDM_DIGIT_BITS[k][s]);
        txt[k] = '?';
        for (size_t g = 0; g < sizeof(BDM_GLYPH) / sizeof(BDM_GLYPH[0]); g++) {
            if (BDM_GLYPH[g].key == key) {
                txt[k] = BDM_GLYPH[g].ch;
                break;
            }
        }
        if (txt[k] == '?')
            return DMM_E_FIELD;
    }

    /* flags */
    if (bdm_bit(d, BDM_AUTO))
        r->flags |= DMM_F_AUTO;
    if (bdm_bit(d, BDM_HOLD))
        r->flags |= DMM_F_HOLD;
    if (bdm_bit(d, BDM_REL))
        r->flags |= DMM_F_REL;
    if (bdm_bit(d, BDM_MIN))
        r->flags |= DMM_F_MIN;
    if (bdm_bit(d, BDM_MAX))
        r->flags |= DMM_F_MAX;
    if (bdm_bit(d, BDM_LOWBAT))
        r->flags |= DMM_F_LOWBAT;

    /* prefix: at most one */
    static const struct {
        uint8_t bit;
        int8_t exp;
    } PFX[] = {
        {BDM_NANO_F, -9}, {BDM_MICRO_F, -6}, {BDM_MILLI_F, -3},
        {BDM_MILLI_V, -3}, {BDM_MILLI_A, -3}, {BDM_MICRO_A, -6},
        {BDM_MEGA, 6}, {BDM_KILO, 3},
    };
    int npfx = 0;
    for (size_t i = 0; i < sizeof(PFX) / sizeof(PFX[0]); i++) {
        if (bdm_bit(d, PFX[i].bit)) {
            r->exp10 = PFX[i].exp;
            npfx++;
        }
    }
    if (npfx > 1)
        return DMM_E_FIELD;

    /* base unit: exactly one */
    static const struct {
        uint8_t bit;
        uint8_t base;
    } BASE[] = {
        {BDM_VOLT, DMM_BASE_V},     {BDM_AMP, DMM_BASE_A},
        {BDM_OHM, DMM_BASE_OHM},    {BDM_FARAD, DMM_BASE_FARAD},
        {BDM_HZ, DMM_BASE_HZ},      {BDM_PCT, DMM_BASE_PCT},
        {BDM_DEGC, DMM_BASE_DEGC},  {BDM_DEGF, DMM_BASE_DEGF},
    };
    int nbase = 0;
    for (size_t i = 0; i < sizeof(BASE) / sizeof(BASE[0]); i++) {
        if (bdm_bit(d, BASE[i].bit)) {
            r->base = (dmm_base_t)BASE[i].base;
            nbase++;
        }
    }
    int ac = bdm_bit(d, BDM_AC), diode = bdm_bit(d, BDM_DIODE);
    int buzz = bdm_bit(d, BDM_BUZZ);
    if (nbase == 0 && diode) {
        r->base = DMM_BASE_V;
        nbase = 1;
    } else if (nbase == 0 && buzz) {
        r->base = DMM_BASE_OHM;
        nbase = 1;
    }
    if (nbase != 1)
        return DMM_E_FIELD;

    switch (r->base) {
    case DMM_BASE_V:
        r->fn = diode ? DMM_FN_DIODE : (ac ? DMM_FN_VAC : DMM_FN_VDC);
        break;
    case DMM_BASE_A: r->fn = ac ? DMM_FN_AAC : DMM_FN_ADC; break;
    case DMM_BASE_OHM: r->fn = buzz ? DMM_FN_CONT : DMM_FN_OHM; break;
    case DMM_BASE_FARAD: r->fn = DMM_FN_CAP; break;
    case DMM_BASE_HZ: r->fn = DMM_FN_HZ; break;
    case DMM_BASE_PCT: r->fn = DMM_FN_DUTY; break;
    case DMM_BASE_DEGC: r->fn = DMM_FN_TEMPC; break;
    case DMM_BASE_DEGF: r->fn = DMM_FN_TEMPF; break;
    default: return DMM_E_FIELD;
    }

    /* text: overload if any 'L' */
    int has_l = 0;
    for (int k = 0; k < 4; k++)
        if (txt[k] == 'L')
            has_l = 1;
    if (has_l) {
        r->overload = 1;
        return DMM_OK;
    }

    int32_t v = 0;
    int ndig = 0;
    for (int k = 0; k < 4; k++) {
        char c = txt[k];
        if (c == ' ') {
            if (ndig)
                return DMM_E_FIELD; /* blank after a digit */
            continue;
        }
        if (c < '0' || c > '9')
            return DMM_E_UNSUPPORTED; /* letters or dashes on the display */
        v = v * 10 + (c - '0');
        ndig++;
    }
    if (!ndig)
        return DMM_E_FIELD;

    for (int i = 0; i < 3; i++) {
        if (bdm_bit(d, BDM_DP_BITS[i])) {
            r->decimals = (uint8_t)(3 - i);
            break;
        }
    }
    r->mant = bdm_bit(d, BDM_MINUS) ? -v : v;
    return DMM_OK;
}

/* ---- UNI-T UT60BT / UT161: 19-byte measurement frame --------------------- */

#define NO_RANGE 127
static const struct {
    uint8_t fn;
    uint8_t base;
    uint8_t nexp; /* 1: the one entry applies to every range */
    int8_t exp[8];
} UNIT_FN[31] = {
    /* 0 ACV */ {DMM_FN_VAC, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 1 ACmV */ {DMM_FN_VAC, DMM_BASE_V, 1, {-3}},
    /* 2 DCV */ {DMM_FN_VDC, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 3 DCmV */ {DMM_FN_VDC, DMM_BASE_V, 1, {-3}},
    /* 4 Hz */ {DMM_FN_HZ, DMM_BASE_HZ, 8, {0, 0, 3, 3, 3, 6, 6, 6}},
    /* 5 % */ {DMM_FN_DUTY, DMM_BASE_PCT, 1, {0}},
    /* 6 OHM */ {DMM_FN_OHM, DMM_BASE_OHM, 7, {0, 3, 3, 3, 6, 6, 6}},
    /* 7 CONT */ {DMM_FN_CONT, DMM_BASE_OHM, 1, {0}},
    /* 8 DIODE */ {DMM_FN_DIODE, DMM_BASE_V, 1, {0}},
    /* 9 CAP */ {DMM_FN_CAP, DMM_BASE_FARAD, 8, {-9, -9, -6, -6, -6, -3, -3, -3}},
    /* 10 degC */ {DMM_FN_TEMPC, DMM_BASE_DEGC, 1, {0}},
    /* 11 degF */ {DMM_FN_TEMPF, DMM_BASE_DEGF, 1, {0}},
    /* 12 DCuA */ {DMM_FN_ADC, DMM_BASE_A, 2, {-6, -6}},
    /* 13 ACuA */ {DMM_FN_AAC, DMM_BASE_A, 2, {-6, -6}},
    /* 14 DCmA */ {DMM_FN_ADC, DMM_BASE_A, 2, {-3, -3}},
    /* 15 ACmA */ {DMM_FN_AAC, DMM_BASE_A, 2, {-3, -3}},
    /* 16 DCA */ {DMM_FN_ADC, DMM_BASE_A, 2, {0, 0}},
    /* 17 ACA */ {DMM_FN_AAC, DMM_BASE_A, 2, {0, 0}},
    /* 18 hFE */ {DMM_FN_OTHER, DMM_BASE_NONE, 1, {0}},
    /* 19 Live */ {DMM_FN_OTHER, DMM_BASE_NONE, 1, {0}},
    /* 20 NCV */ {DMM_FN_NCV, DMM_BASE_NONE, 1, {0}},
    /* 21 LozV */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 22..30: from the source's upstream, unverified on hardware there */
    /* 22 ACA */ {DMM_FN_AAC, DMM_BASE_A, 2, {0, 0}},
    /* 23 DCA */ {DMM_FN_ADC, DMM_BASE_A, 2, {0, 0}},
    /* 24 LPF */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 25 AC/DC */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 26 LPF */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 27 AC+DC */ {DMM_FN_OTHER, DMM_BASE_A, 2, {0, 0}},
    /* 28 LPFA */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
    /* 29 AC+DC2 */ {DMM_FN_OTHER, DMM_BASE_A, 2, {0, 0}},
    /* 30 INRUSH */ {DMM_FN_OTHER, DMM_BASE_V, 4, {0, 0, 0, 0}},
};

static uint16_t sum16(const uint8_t *p, size_t n)
{
    uint16_t s = 0;
    for (size_t i = 0; i < n; i++)
        s = (uint16_t)(s + p[i]);
    return s;
}

static int is_pad(uint8_t c)
{
    return c == ' ' || c == 0;
}

int dmm_decode_unit(const uint8_t *f, size_t n, dmm_reading_t *r)
{
    if (!f || !r)
        return DMM_E_ARG;
    reading_clear(r);
    if (n != DMM_UNIT_DATA_LEN)
        return DMM_E_LEN;
    if (f[0] != 0xAB || f[1] != 0xCD || f[2] != 0x10)
        return DMM_E_HEADER;
    if (sum16(f, 17) != (uint16_t)((f[17] << 8) | f[18]))
        return DMM_E_CHECKSUM;

    unsigned code = f[3] & 0x7Fu;
    if (code >= sizeof(UNIT_FN) / sizeof(UNIT_FN[0]))
        return DMM_E_FIELD;
    if (f[4] < '0' || f[4] > '7')
        return DMM_E_FIELD;
    unsigned range = (unsigned)(f[4] - '0');
    unsigned idx = UNIT_FN[code].nexp == 1 ? 0 : range;
    if (idx >= UNIT_FN[code].nexp)
        return DMM_E_FIELD;

    r->fn = (dmm_fn_t)UNIT_FN[code].fn;
    r->base = (dmm_base_t)UNIT_FN[code].base;
    r->exp10 = UNIT_FN[code].exp[idx];

    uint8_t fa = f[14], fb = f[15];
    if (fa & 0x08u)
        r->flags |= DMM_F_MAX;
    if (fa & 0x04u)
        r->flags |= DMM_F_MIN;
    if (fa & 0x02u)
        r->flags |= DMM_F_HOLD;
    if (fa & 0x01u)
        r->flags |= DMM_F_REL;
    if (!(fb & 0x04u))
        r->flags |= DMM_F_AUTO; /* bit 2 = autorange off */
    if (fb & 0x02u)
        r->flags |= DMM_F_LOWBAT;

    /* display text, bytes 5..11 */
    const uint8_t *t = f + 5;
    size_t a = 0, b = 7;
    while (a < b && is_pad(t[a]))
        a++;
    while (b > a && is_pad(t[b - 1]))
        b--;
    if (a == b)
        return DMM_E_FIELD;

    /* overload: optional '-', then "OL", dots anywhere */
    {
        char s[8];
        size_t m = 0;
        for (size_t i = a; i < b; i++)
            if (t[i] != '.')
                s[m++] = (char)t[i];
        size_t o = (m > 0 && s[0] == '-') ? 1 : 0;
        if (m == o + 2 && s[o] == 'O' && s[o + 1] == 'L') {
            r->overload = 1;
            return DMM_OK;
        }
    }

    size_t i = a;
    int neg = 0;
    if (t[i] == '-') {
        neg = 1;
        i++;
    }
    int32_t v = 0;
    int ndig = 0, seen_dot = 0, dec = 0;
    for (; i < b; i++) {
        uint8_t c = t[i];
        if (c == '.') {
            if (seen_dot)
                return DMM_E_FIELD;
            seen_dot = 1;
        } else if (c >= '0' && c <= '9') {
            v = v * 10 + (c - '0'); /* at most 7 digits: no overflow */
            ndig++;
            if (seen_dot)
                dec++;
        } else {
            return DMM_E_FIELD;
        }
    }
    if (!ndig)
        return DMM_E_FIELD;
    r->mant = neg ? -v : v;
    r->decimals = (uint8_t)dec;
    return DMM_OK;
}

/* ---- Dispatcher ------------------------------------------------------------ */

int dmm_decode(dmm_family_t fam, const uint8_t *f, size_t n, dmm_reading_t *r,
               dmm_family_t *found)
{
    if (found)
        *found = DMM_FAM_UNKNOWN;
    if (!f || !r)
        return DMM_E_ARG;
    if (fam == DMM_FAM_UNKNOWN) {
        if (n == 6)
            fam = DMM_FAM_OWON_PLUS;
        else if (n == 11)
            fam = DMM_FAM_BDM;
        else if (n == 14)
            fam = DMM_FAM_OWON_OLD;
        else {
            reading_clear(r);
            return DMM_E_LEN;
        }
    }
    if (found)
        *found = fam;
    switch (fam) {
    case DMM_FAM_OWON_PLUS: return dmm_decode_owon_plus(f, n, r);
    case DMM_FAM_OWON_OLD: return dmm_decode_owon_old(f, n, r);
    case DMM_FAM_BDM: return dmm_decode_bdm(f, n, r);
    case DMM_FAM_UNIT: return dmm_decode_unit(f, n, r);
    default: reading_clear(r); return DMM_E_ARG;
    }
}

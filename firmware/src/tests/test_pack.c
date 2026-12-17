/* pack.c, PACK.TXT's parser: a good manifest read whole (CRLF, a BOM,
 * comments, keys in any case, LICENSE, unknown keys, UTF-8); every way a
 * file can be bad refused, the pack left empty; cut at every length,
 * random bytes and random changes to a good file never read past the end
 * nor give a pack that is not whole */
#include <stdio.h>
#include <stdlib.h>
#include "host.h"
#include "../fs/pack.c"

static const char good[] =
    "# ShackBox icon pack\n"
    "NAME=Wires look\n"
    "VERSION=1.0\n"
    "AUTHOR=N0CALL\n"
    "LICENCE=CC-BY-4.0\n"
    "KIND=icons\n";

static struct pack p;

/* @s's room of @n holds a NUL */
static int ended(const char *s, int n)
{
    for (int i = 0; i < n; i++)
        if (!s[i])
            return 1;
    return 0;
}

static int parse(const char *s)
{
    return pack_parse(s, (int)strlen(s), &p);
}

/* @p is all zero: what a refused file leaves */
static int empty(void)
{
    static const struct pack zero;

    return !memcmp(&p, &zero, sizeof p);
}

/* @p is a pack that can be used: each text NUL-ended in its room, none
 * empty, the kind one of the four */
static int whole(void)
{
    return ended(p.name, sizeof p.name) && p.name[0] && ended(p.version, sizeof p.version) &&
           p.version[0] && ended(p.author, sizeof p.author) && p.author[0] &&
           ended(p.licence, sizeof p.licence) && p.licence[0] && p.kind >= PACK_LANG &&
           p.kind <= PACK_THEMES;
}

static void good_files(void)
{
    CHECK_EQ(parse(good), 0);
    CHECK_STR(p.name, "Wires look");
    CHECK_STR(p.version, "1.0");
    CHECK_STR(p.author, "N0CALL");
    CHECK_STR(p.licence, "CC-BY-4.0");
    CHECK_EQ(p.kind, PACK_ICONS);
    CHECK_EQ(pack_use(good, (int)strlen(good), PACK_ICONS, &p), 0);
    CHECK_STR(p.name, "Wires look");

    /* CRLF, a byte order mark, spaces, keys in lower case, LICENSE, an
     * unknown key, a blank line, no end on the last line, a Japanese name */
    CHECK_EQ(parse("\xEF\xBB\xBF" "name = \xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E \r\n"
                   "\r\n  version=2.3.1\r\nAuthor=JA1XYZ\r\nLicense=MIT\r\n"
                   "COLOURS=dark\r\n# comment = with equals\r\nkind=LANG"), 0);
    CHECK_STR(p.name, "\xE6\x97\xA5\xE6\x9C\xAC\xE8\xAA\x9E");
    CHECK_STR(p.version, "2.3.1");
    CHECK_STR(p.licence, "MIT");
    CHECK_EQ(p.kind, PACK_LANG);
    CHECK_EQ(parse("NAME=a=b\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=themes\n"), 0);
    CHECK_STR(p.name, "a=b");           /* the first '=' splits */
    CHECK_EQ(p.kind, PACK_THEMES);
    CHECK_EQ(parse("NAME=f\nVERSION=1\nAUTHOR=x\nLICENCE=OFL-1.1\nKIND=fonts\n"), 0);
    CHECK_EQ(p.kind, PACK_FONTS);

    /* the longest values that fit, and a line of exactly PACK_LINE */
    {
        char t[600], line[PACK_LINE + 1];

        memset(line, 'v', sizeof line);
        memcpy(line, "UNKNOWN=", 8);
        line[PACK_LINE] = 0;
        snprintf(t, sizeof t, "NAME=%.31s\nVERSION=%.15s\nAUTHOR=%.31s\nLICENCE=%.23s\nKIND=icons\n%s\n",
                 "nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn", "vvvvvvvvvvvvvvvvvvvvv",
                 "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa", "lllllllllllllllllllllllllllllll", line);
        CHECK_EQ(parse(t), 0);
        CHECK_EQ(strlen(p.name), 31);
        CHECK_EQ(strlen(p.version), 15);
        CHECK_EQ(strlen(p.author), 31);
        CHECK_EQ(strlen(p.licence), 23);
    }
}

static void bad(const char *s, int want)
{
    int r = parse(s);

    CHECK_EQ(r, want);
    CHECK(empty());
}

static void bad_files(void)
{
    char t[PACK_MAX + 64];

    CHECK_EQ(pack_parse(0, 10, &p), PACK_E_NOFILE);
    CHECK_EQ(pack_use(0, 0, PACK_ICONS, &p), PACK_E_NOFILE);
    CHECK(empty());
    CHECK_EQ(pack_parse(good, -1, &p), PACK_E_NOFILE);
    bad("", PACK_E_MISSING);
    bad("# only a comment\n\n", PACK_E_MISSING);
    /* each key missing in turn */
    bad("VERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_MISSING);
    bad("NAME=n\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_MISSING);
    bad("NAME=n\nVERSION=1\nLICENCE=MIT\nKIND=icons\n", PACK_E_MISSING);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nKIND=icons\n", PACK_E_MISSING);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\n", PACK_E_MISSING);
    /* twice, LICENCE and LICENSE being one */
    bad("NAME=n\nNAME=m\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_TWICE);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nLICENSE=MIT\nKIND=icons\n", PACK_E_TWICE);
    /* not KEY=VALUE */
    bad("NAME n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_SYNTAX);
    bad("=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_SYNTAX);
    /* values empty, too long, with a tab inside */
    bad("NAME=\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_VALUE);
    bad("NAME=   \nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_VALUE);
    bad("NAME=nnnnnnnnnnnnnnnnnnnnnnnnnnnnnnnn\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_VALUE);
    bad("NAME=n\nVERSION=1234567890123456\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_VALUE);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=123456789012345678901234\nKIND=icons\n", PACK_E_VALUE);
    bad("NAME=a\tb\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", PACK_E_VALUE);
    /* the kind */
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=iconz\n", PACK_E_KIND);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icon\n", PACK_E_KIND);
    bad("NAME=n\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=iconss\n", PACK_E_KIND);
    CHECK_EQ(pack_use(good, (int)strlen(good), PACK_LANG, &p), PACK_E_WRONG);
    CHECK(empty());
    /* not text: NUL, controls, DEL, broken UTF-8 (a lone continuation, a
     * lead byte not followed, overlong, a surrogate, past U+10FFFF, cut at
     * the end) */
    {
        static const char *const junk[] = {
            "\x01", "\x7F", "\x80", "\xC3", "\xC3x", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80",
            "\xF4\x90\x80\x80", "\xF8\x88\x80\x80\x80", "\xFF", "\xE6\x97",
        };

        for (unsigned j = 0; j < sizeof junk / sizeof junk[0]; j++) {
            snprintf(t, sizeof t, "NAME=n%s\nVERSION=1\nAUTHOR=x\nLICENCE=MIT\nKIND=icons\n", junk[j]);
            bad(t, PACK_E_BINARY);
            /* at the very end: nothing read past it */
            snprintf(t, sizeof t, "%.*s%s", (int)sizeof good - 2, good, junk[j]);
            bad(t, PACK_E_BINARY);
        }
        memcpy(t, good, sizeof good);
        t[20] = 0;                      /* a NUL inside */
        CHECK_EQ(pack_parse(t, (int)sizeof good - 1, &p), PACK_E_BINARY);
        CHECK(empty());
    }
    /* a line one past PACK_LINE; a comment too */
    memset(t, 'x', sizeof t);
    memcpy(t, "UNKNOWN=", 8);
    snprintf(t + PACK_LINE + 1, sizeof t - PACK_LINE - 1, "\n%s", good);
    bad(t, PACK_E_LONG);
    memset(t, 'x', sizeof t);
    t[0] = '#';
    snprintf(t + PACK_LINE + 1, sizeof t - PACK_LINE - 1, "\n%s", good);
    bad(t, PACK_E_LONG);
    /* past PACK_MAX: refused before it is read */
    memset(t, '\n', sizeof t);
    memcpy(t, good, sizeof good - 1);
    CHECK_EQ(pack_parse(t, PACK_MAX, &p), 0);
    CHECK_EQ(pack_parse(t, PACK_MAX + 1, &p), PACK_E_TOOBIG);
    CHECK(empty());
}

/* cut at every length: never past @n (a copy with no NUL after it, under
 * the sanitizer-free harness checked by a guard byte the parse must not
 * need), and a pack only when all five lines are there */
static void truncated(void)
{
    char *t = malloc(sizeof good);
    int n = (int)sizeof good - 1, last = n;

    while (last > 0 && good[last - 1] == '\n')
        last--;                         /* the last value's end */
    for (int k = 0; k <= n; k++) {
        memcpy(t, good, (size_t)k);
        if (k < n)
            t[k] = '\x01';              /* what follows: junk, if it were read */
        int r = pack_parse(t, k, &p);

        CHECK(r == 0 ? whole() && k >= last : empty());
    }
    free(t);
}

static uint32_t seed = 12345;

static uint32_t rnd(void)
{
    seed = seed * 1103515245u + 12345u;
    return seed >> 8;
}

static void fuzz(void)
{
    static char t[PACK_MAX + 16];
    int ok = 0, refused = 0;

    for (int i = 0; i < 20000; i++) {
        int n, r;

        if (i % 2) {                    /* random bytes */
            n = (int)(rnd() % (PACK_MAX + 8));
            for (int k = 0; k < n; k++)
                t[k] = (char)rnd();
        } else {                        /* a good file, a few bytes changed */
            n = (int)sizeof good - 1;
            memcpy(t, good, (size_t)n);
            for (int c = 1 + (int)(rnd() % 3); c > 0; c--)
                t[rnd() % (uint32_t)n] = (char)rnd();
        }
        r = pack_parse(t, n, &p);
        if (r == 0) {
            ok++;
            CHECK(whole());
        } else {
            refused++;
            CHECK(r > 0 && r <= PACK_E_WRONG && empty());
        }
    }
    CHECK(ok > 0);                      /* some changes leave it good (a comment's byte) */
    CHECK(refused > 0);
}

static void names(void)
{
    CHECK_STR(pack_kind_name(PACK_ICONS), "icons");
    CHECK_STR(pack_kind_name(0), "?");
    CHECK_STR(pack_kind_name(99), "?");
    CHECK_STR(pack_error(0), "ok");
    CHECK_STR(pack_error(PACK_E_MISSING), "a key missing");
    CHECK_STR(pack_error(PACK_E_WRONG), "another kind of pack");
    CHECK_STR(pack_error(-1), "?");
    CHECK_STR(pack_error(PACK_E_WRONG + 1), "?");
}

int main(void)
{
    good_files();
    bad_files();
    truncated();
    fuzz();
    names();
    return check_done("test_pack");
}

/* Decoded text: see dig_text.h */
#include <string.h>
#include "dig_text.h"

void dig_text_clear(struct dig_text *t)
{
    t->len = 0;
    t->buf[0] = 0;
    t->seq++;
}

/* room for one more: the oldest quarter dropped, to the next word or line */
static void make_room(struct dig_text *t)
{
    int cut = DIG_TEXT_N / 4, i;

    for (i = cut; i < DIG_TEXT_N / 2 && i < t->len; i++)
        if (t->buf[i] == ' ' || t->buf[i] == '\n')
            break;
    cut = i < DIG_TEXT_N / 2 && i < t->len ? i + 1 : cut;
    memmove(t->buf, t->buf + cut, (size_t)(t->len - cut));
    t->len = (uint16_t)(t->len - cut);
    t->buf[t->len] = 0;
}

void dig_text_put(struct dig_text *t, int c)
{
    char last = t->len ? t->buf[t->len - 1] : '\n';

    if (c == '\r' || c == '\n')
        c = '\n';
    else if (c == '\t')
        c = ' ';
    else if (c < ' ' || c > '~')
        return;
    if ((c == '\n' || c == ' ') && (last == '\n' || last == ' ')) {
        if (c == '\n' && last == ' ' && t->len)
            t->buf[t->len - 1] = '\n';  /* a line's trailing space becomes its break */
        else
            return;
        t->seq++;
        return;
    }
    if (t->len >= DIG_TEXT_N)
        make_room(t);
    t->buf[t->len++] = (char)c;
    t->buf[t->len] = 0;
    t->seq++;
}

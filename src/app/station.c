/* Our call and grid, checked: see station.h */
#include "station.h"

static int up(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

static int is_digit(int c)
{
    return c >= '0' && c <= '9';
}

int station_call(const char *in, char *out, int size)
{
    int n = 0, letters = 0, digits = 0, prev = '/';

    if (size < STATION_CALL_MAX + 1)
        return -1;
    out[0] = 0;
    for (; in[n]; n++) {
        int c = up(in[n]);

        if (n == STATION_CALL_MAX)
            return out[0] = 0, -1;      /* too long */
        if (c >= 'A' && c <= 'Z')
            letters++;
        else if (is_digit(c))
            digits++;
        else if (c != '/' || prev == '/')
            return out[0] = 0, -1;      /* not a call's character; '/' first or twice */
        out[n] = (char)c;
        prev = c;
    }
    out[n] = 0;
    if (n < 3 || prev == '/' || !letters || !digits)
        return out[0] = 0, -1;
    return 0;
}

int station_grid(const char *in, char *out)
{
    int n = 0;

    out[0] = 0;
    while (in[n])
        n++;
    if (n != 4 && n != 6)
        return -1;
    if (up(in[0]) < 'A' || up(in[0]) > 'R' || up(in[1]) < 'A' || up(in[1]) > 'R' ||
        !is_digit(in[2]) || !is_digit(in[3]))
        return -1;
    if (n == 6 && (up(in[4]) < 'A' || up(in[4]) > 'X' || up(in[5]) < 'A' || up(in[5]) > 'X'))
        return -1;
    out[0] = (char)up(in[0]);
    out[1] = (char)up(in[1]);
    out[2] = in[2];
    out[3] = in[3];
    out[4] = 0;
    return 0;
}

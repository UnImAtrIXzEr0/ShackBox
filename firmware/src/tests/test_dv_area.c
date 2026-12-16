/* The digital voice modes' shared area (modes/dv_area.h): what another
 * mode left in the area does not change what a mode does once started.
 * A mode's transmission (its frequency out) and the reception of it (the
 * voice frames and call messages it gives), as the voc task's link
 * (app/voc_cmd.c) runs them: rx_start() on a change of mode, tx_start()
 * at a transmission's start, rx_start() again after it. Run on an area of
 * zeros, of ones, of noise, and as each other mode left it, with all else
 * the same (each run in a process of its own, forked from one state), it
 * gives the same. Run after run in one process it need not: a mode keeps
 * some state of its own (outside the area) from one call to the next.
 * The modes are linked as on the radio, each its own file (Makefile,
 * TEST_SRC_dv_area). */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include "host.h"
#include "lib.h"
#include "modes.h"
#include "dv_area.h"
#include "settings.h"
#include "call_rx.h"
#include "../app/dv_set.h"

#define MIC_N  (LINK_AUDIO_RATE * 2)    /* 2 s spoken */
#define TAIL_N (LINK_AUDIO_RATE * 2)    /* at most this after tx_stop() */
#define AIR_N  ((MIC_N + TAIL_N) * LINK_TX_PER)
#define PI     3.14159265f

static const struct dv_mode *const modes[] = {
    &dv_m17, &dv_dmr, &dv_p25, &dv_ysf, &dv_nxdn48, &dv_nxdn96, &dv_dstar
};
#define N_MODES ((int)(sizeof modes / sizeof modes[0]))

struct dv_rx_seen dv_rx_seen;
static uint32_t hash;
static int voice_n, posts_n;
static int16_t air[AIR_N];

static void mix(const void *p, size_t n)
{
    const uint8_t *b = p;

    for (size_t i = 0; i < n; i++)
        hash = (hash ^ b[i]) * 16777619u;
}

void settings_get(struct settings *s)
{
    memset(s, 0, sizeof *s);
    memcpy(s->my_call, "N0CALL", 7);
}

int call_rx_post(int type, const uint8_t *p, int n)
{
    posts_n++;
    mix(&type, sizeof type);
    mix(p, (size_t)n);
    return 0;
}

int dv_sql_open(int dsql, const char *ur, const char *my, int flag1)
{
    return 1;
}

void dv_set_read(int *dsql, char my[16])
{
    *dsql = 0;
    memset(my, 0, 16);
}

static void voice(int codec, const uint8_t *b, int n)
{
    voice_n++;
    mix(&codec, sizeof codec);
    mix(b, (size_t)n);
}

/* a voice of sorts: two tones, their level rising and falling */
static int16_t mic(int i)
{
    float t = (float)i / LINK_AUDIO_RATE;
    float env = 0.5f + 0.5f * sinf(2.0f * PI * 3.0f * t);

    return (int16_t)(8000.0f * env * (sinf(2.0f * PI * 300.0f * t) + 0.5f * sinf(2.0f * PI * 1100.0f * t)));
}

/* the area as something else left it: @fill 1 all ones, else bytes of a
 * sequence from @fill */
static void leave(uint32_t fill)
{
    uint8_t *a = (uint8_t *)&dv_area;

    for (size_t i = 0; i < sizeof dv_area; i++) {
        a[i] = fill == 1 ? 0xFF : (uint8_t)(fill >> 24);
        fill = fill * 1664525u + 1013904223u;
    }
}

/* what mode @m does on the area as it is: a transmission, then the
 * reception of it; a hash of all it gave */
static uint32_t run(const struct dv_mode *m)
{
    int n = 0, i;

    hash = 2166136261u;
    voice_n = posts_n = 0;
    dv_voice = voice;
    m->rx_start();                      /* the link: a new mode */
    m->tx_start();
    for (i = 0; i < MIC_N + TAIL_N; i++) {
        int more;

        if (i == MIC_N)
            m->tx_stop();
        more = m->tx_sample(i < MIC_N ? mic(i) : 0, &air[n]);
        n += LINK_TX_PER;
        if (!more)
            break;
    }
    CHECK(i < MIC_N + TAIL_N);          /* the transmission ended */
    mix(air, (size_t)n * sizeof air[0]);
    m->rx_start();                      /* receiving again */
    for (i = 0; i < n; i++)             /* the frequency in the discriminator's units */
        air[i] = (int16_t)((float)air[i] * (LINK_DEV_FULL / 32767.0f * LINK_DISC_PER_HZ));
    for (i = 0; i < n; i += 256)
        m->rx_samples(&air[i], n - i < 256 ? n - i : 256);
    return hash;
}

/* what a run left, from the process that ran it */
static struct shared {
    uint32_t hash;
    int voice_n;
    union dv_area area;
} *shared;

/* @m run in a process of its own on the area as @from (0: as it is) */
static uint32_t run_apart(const struct dv_mode *m, const union dv_area *from)
{
    pid_t pid = fork();
    int status;

    if (pid == 0) {
        alarm(10);                      /* a run that never ends (on garbage): killed, a failure */
        if (from)
            memcpy(&dv_area, from, sizeof dv_area);
        shared->hash = run(m);
        shared->voice_n = voice_n;
        memcpy(&shared->area, &dv_area, sizeof dv_area);
        _exit(0);
    }
    CHECK(pid > 0);
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
    return shared->hash;
}

int main(void)
{
    static const uint32_t fills[] = { 1, 0x12345678u, 0xCAFEF00Du };
    static union dv_area left[N_MODES];         /* as each mode left it */

    alarm(120);                         /* all of it takes a few seconds: never stuck */
    shared = mmap(0, sizeof *shared, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (shared == MAP_FAILED) {
        CHECK(!"a shared mapping");
        return check_done("dv_area");
    }
    for (int k = 0; k < N_MODES; k++) {
        leave(0);
        run_apart(modes[k], 0);
        memcpy(&left[k], &shared->area, sizeof left[k]);
    }
    for (int k = 0; k < N_MODES; k++) {
        const struct dv_mode *m = modes[k];
        uint32_t clear;

        leave(0);
        clear = run_apart(m, 0);
        printf("%-7s %d voice frames heard\n", m->name, shared->voice_n);
        CHECK(shared->voice_n > 0);     /* the transmission heard: the check means something */
        for (int i = 0; i < (int)(sizeof fills / sizeof fills[0]); i++) {
            leave(fills[i]);
            CHECK_EQ(run_apart(m, 0), clear);
        }
        for (int j = 0; j < N_MODES; j++)       /* after each of the others */
            CHECK_EQ(run_apart(m, &left[j]), clear);
        /* a run after another in this process, as on the radio: what the
         * first left outside the area counts, but the area still does not */
        leave(0);
        run(m);
        leave(0);
        clear = run_apart(m, 0);
        for (int j = 0; j < N_MODES; j++)
            CHECK_EQ(run_apart(m, &left[j]), clear);
    }
    return check_done("dv_area");
}

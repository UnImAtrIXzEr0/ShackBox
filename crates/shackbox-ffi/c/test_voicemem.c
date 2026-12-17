/* Host check of the voice memory C interface as the firmware would use
 * it: record 2.5 s in 160-sample pieces into a file image (header space
 * first, header written last), play it back in 100-byte pieces, damage a
 * byte and see the CRC refuse it, the slot table and the WAV header.
 *   make -C crates/shackbox-ffi/c test_voicemem && ./test_voicemem */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "shackbox_voicemem.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
#define N 20000

static int16_t pcm[N], back[N];
static uint8_t file[SBX_VM_HEADER + N / 2 + 1];

static int play(const uint8_t *f, int len, int *samples)
{
    if (sbx_vm_play_begin(f) != 0) return -100;
    int off = SBX_VM_HEADER, got = 0, taken;
    while (off < len) {
        int chunk = len - off > 100 ? 100 : len - off;
        int n = sbx_vm_play_push(f + off, chunk, &taken, back + got, 256);
        if (n < 0 || taken == 0) break;
        got += n;
        off += taken;
    }
    *samples = got;
    return sbx_vm_play_finish();
}

int main(void)
{
    for (int k = 0; k < N; k++)
        pcm[k] = (int16_t)(10000 * sin(2 * 3.14159265358979 * 600 * k / 8000.0));
    CHECK(sbx_vm_rec_push(pcm, 10, file, 10, NULL) == -1);       /* not recording */
    CHECK(sbx_vm_rec_begin("CQ TEST", 2, 0, 1000) == 0);          /* rate 0 */
    CHECK(sbx_vm_rec_begin("CQ TEST", 2, 8000, N) == 1);
    int len = SBX_VM_HEADER, taken;
    for (int k = 0; k < N; k += 160) {
        int w = sbx_vm_rec_push(pcm + k, 160, file + len, 81, &taken);
        CHECK(w == 80 && taken == 160);
        len += w;
    }
    CHECK(sbx_vm_rec_full() == 1);
    len += sbx_vm_rec_finish(file + len, file);
    printf("recorded %d bytes for %d samples\n", len, N);
    CHECK(len == SBX_VM_HEADER + N / 2);
    CHECK(!memcmp(file, "SBVM", 4));

    int got;
    CHECK(play(file, len, &got) == 0);
    CHECK(got == N);
    double s = 0, e = 0;
    for (int k = 800; k < N; k++) {
        s += (double)pcm[k] * pcm[k];
        e += ((double)pcm[k] - back[k]) * ((double)pcm[k] - back[k]);
    }
    printf("played %d samples, SNR %.1f dB\n", got, 10 * log10(s / e));
    CHECK(10 * log10(s / e) > 20);

    file[SBX_VM_HEADER + 500] ^= 0x10;
    CHECK(play(file, len, &got) == -5);
    file[SBX_VM_HEADER + 500] ^= 0x10;
    CHECK(play(file, len - 1, &got) == -6);
    file[0] = 'X';
    CHECK(sbx_vm_play_begin(file) == -1);
    file[0] = 'S';
    CHECK(sbx_vm_play_finish() == -7);

    char name[13];
    CHECK(sbx_vm_slot_file(0, name) == 1 && !strcmp(name, "VMEM1.SBV"));
    CHECK(sbx_vm_slot_file(8, name) == 0);
    CHECK(sbx_vm_slot_first_free() == 0);
    CHECK(sbx_vm_slot_set(0, file) == 1);
    CHECK(sbx_vm_slot_first_free() == 1);
    CHECK(sbx_vm_slot_ms(0) == 2500);
    CHECK(sbx_vm_slot_set(0, NULL) == 0);
    CHECK(sbx_vm_slot_first_free() == 0);

    uint8_t w[44];
    sbx_vm_wav_header(N, 8000, w);
    CHECK(!memcmp(w, "RIFF", 4) && !memcmp(w + 8, "WAVEfmt ", 8) && !memcmp(w + 36, "data", 4));
    CHECK(w[40] == (uint8_t)(2 * N) && w[41] == (uint8_t)((2 * N) >> 8));
    printf(fails ? "test_voicemem: %d FAILED\n" : "test_voicemem: ok\n", fails);
    return fails != 0;
}

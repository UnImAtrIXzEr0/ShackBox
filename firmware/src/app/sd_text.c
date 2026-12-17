/* SET > SD Card's words and numbers (sd_text.h) */
#include "lib.h"
#include "settings.h"
#include "sd_text.h"
#include "sd_paths.h"

const char *const sd_files[SD_FILES] = {
    SDP_BOOT, SDP_APP, SDP_DSPPROG, SDP_FPGA, SDP_SETTINGS, SDP_SETTINGS_B,
    SETTINGS_COPY, MEM_FILE, CALL_LOG_FILE, WIFI_FILE, IDS_FILE, LAYOUT_FILE,
};

const signed char sd_files_moved[SD_FILES] = {
    -1, -1, -1, -1, -1, -1,
    -1, SDF_MEMORY, SDF_CALLLOG, -1, -1, SDF_LAYOUT,
};

void sd_text_kb(char *t, int size, uint32_t kb)
{
    if (kb < 1024)
        format(t, size, "%lu KB", (unsigned long)kb);
    else if (kb < 1024u * 1024)
        format(t, size, "%lu.%lu MB", (unsigned long)(kb >> 10),
               (unsigned long)((kb & 1023) * 10 >> 10));
    else
        format(t, size, "%lu.%02lu GB", (unsigned long)(kb >> 20),
               (unsigned long)((kb & 0xFFFFF) * 100 >> 20));
}

void sd_text_bytes(char *t, int size, uint32_t bytes)
{
    if (bytes < 1024)
        format(t, size, "%lu B", (unsigned long)bytes);
    else
        sd_text_kb(t, size, bytes / 1024 + !!(bytes % 1024));
}

void sd_text_rate(char *t, int size, uint32_t kb, uint32_t ms)
{
    uint32_t rate;                      /* KB/s */

    if (!ms)
        ms = 1;
    rate = kb <= 0xFFFFFFFFu / 1000 ? kb * 1000 / ms : kb / ms * 1000;
    if (rate < 1024)
        format(t, size, "%lu KB/s", (unsigned long)rate);
    else
        format(t, size, "%lu.%02lu MB/s", (unsigned long)(rate >> 10),
               (unsigned long)((rate & 1023) * 100 >> 10));
}

uint32_t sd_text_kb_of(uint32_t clusters, uint32_t bytes)
{
    if (bytes >= 1024)
        return clusters * (bytes / 1024);
    return bytes ? clusters / (1024 / bytes) : 0;
}

int sd_text_percent(uint32_t part, uint32_t whole)
{
    if (!whole)
        return 0;
    if (part >= whole)
        return 100;
    if (whole > 0xFFFFFFFFu / 100)
        return (int)(part / (whole / 100 + 1));
    return (int)(part * 100 / whole);
}

int sd_text_writable(const char *name)
{
    const char *own = SETTINGS_COPY;

    for (; *name && *own; name++, own++)
        if ((*name >= 'a' && *name <= 'z' ? *name - 32 : *name) != *own)
            return 0;
    return !*name && !*own;
}

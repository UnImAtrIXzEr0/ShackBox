/* The scanner's heard log on the card: see scanner_log.h */
#include "errors.h"
#include "fat.h"
#include "scanner.h"
#include "scanner_log.h"

int scanner_log_write(uint32_t dir, const char *data, uint32_t n, uint32_t max, uint16_t date, uint16_t time)
{
    static const char head[] = SCNR_LOG_HEAD;
    uint32_t cluster, size = 0;
    int r;

    if (fat_find_in(dir, SCAN_LOG, 0, &cluster, &size))
        size = 0;                       /* none yet */
    if (size && size + n > max) {
        r = fat_done(fat_delete(dir, SCAN_LOG_OLD));
        if (r && r != E_NOFILE)
            return r;
        if ((r = fat_rename(dir, SCAN_LOG, SCAN_LOG_OLD)))
            return r;
        size = 0;
    }
    if (!size && (r = fat_append(dir, SCAN_LOG, (const uint8_t *)head, sizeof head - 1, date, time)))
        return r;
    return n ? fat_append(dir, SCAN_LOG, (const uint8_t *)data, n, date, time) : 0;
}

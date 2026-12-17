/* The one-time move of the files you edit into \SHACKBOX\CONFIG: see
 * sd_paths.h (sdp_move) and docs/SD_LAYOUT.md, *Moving the files*.
 *
 * Each step is one fat_ call, and each leaves a card on which the file is
 * found whole by sdp_file_dir, the old one or the new:
 *
 *   1. MOVING.TMP (a cut earlier left it) deleted, the file written as
 *      MOVING.TMP: until it is renamed nothing reads it;
 *   2. read back: its size and CRC those of \IC-705's (else E_VERIFY);
 *   3. a copy in CONFIG already (a cut after 5, or one you put there):
 *      deleted if the same, else kept as CONFIG\<name>.OLD. Between 3 and
 *      4 CONFIG has no file of the name, so \IC-705's is used;
 *   4. MOVING.TMP renamed to the name (one sector): from here CONFIG's is
 *      used;
 *   5. \IC-705's renamed <name>.OLD (one sector; an older .OLD deleted
 *      first). Cut before it, the next start copies the same bytes again.
 *
 * A file in \IC-705 is copied over CONFIG's every start it is there: so a
 * file you (or an older tool) put in \IC-705 after the move is the one
 * used, as before \SHACKBOX, and CONFIG's is kept as <name>.OLD. */
#undef LOG_TAG
#define LOG_TAG "card"
#include "FreeRTOS.h"
#include "errors.h"
#include "fat.h"
#include "heap_room.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "sd_paths.h"

#define MOVED_ON 0x5D91                 /* 2026-12-17: the copy's date (there may be no clock yet) */

/* @name with the extension SDP_MOVED_EXT, into @out */
static void old_name(const char *name, char out[13])
{
    int i = 0;

    while (name[i] && name[i] != '.' && i < 8) {
        out[i] = name[i];
        i++;
    }
    format(out + i, 13 - i, ".%s", SDP_MOVED_EXT);
}

/* file @name of @dir into @buf (@room bytes): its size, its CRC */
static int load(uint32_t dir, const char *name, uint8_t *buf, uint32_t room, uint32_t *size,
                uint32_t *crc)
{
    uint32_t cluster;
    int r;

    if ((r = fat_find_in(dir, name, 0, &cluster, size)))
        return r;
    if (*size > room)
        return E_TOOBIG;
    if (*size && (r = fat_load(cluster, *size, buf, room)))
        return r;
    *crc = crc32(buf, *size);
    return 0;
}

/* file @name of @dir deleted: 0 if done or there was none */
static int drop(uint32_t dir, const char *name)
{
    int r = fat_done(fat_delete(dir, name));

    return r == E_NOFILE ? 0 : r;
}

/* the steps above, with @buf of @room bytes */
static int copy(int f, uint32_t to, uint8_t *buf, uint32_t room, int had)
{
    const char *name = sdp_file_name(f);
    uint32_t size, crc, n = 0, n_crc = 0, b, b_crc;
    char old[13];
    int r, kept = 0;

    old_name(name, old);
    if (had && (r = load(to, name, buf, room, &n, &n_crc)))
        return r;
    if ((r = load(ic705_dir, name, buf, room, &size, &crc)) ||                    /* 1 */
        (r = drop(to, SDP_MOVE_TMP)) ||
        (r = fat_done(fat_write(to, SDP_MOVE_TMP, buf, size, MOVED_ON, 0))))
        return r;
    if ((r = load(to, SDP_MOVE_TMP, buf, room, &b, &b_crc)))                     /* 2 */
        return r;
    if (b != size || b_crc != crc)
        return E_VERIFY;
    if (had && n == size && n_crc == crc) {                                       /* 3 */
        if ((r = drop(to, name)))
            return r;
    } else if (had) {
        if ((r = drop(to, old)) || (r = fat_rename(to, name, old)))
            return r;
        kept = 1;
    }
    if ((r = fat_rename(to, SDP_MOVE_TMP, name)) ||                               /* 4 */
        (r = drop(ic705_dir, old)) || (r = fat_rename(ic705_dir, name, old)))    /* 5 */
        return r;
    if (kept)
        LOGW("%s: the copy already in %s\\%s was different: kept there as %s", name, SDP_NEW_PATH,
             SDP_D_CONFIG, old);
    LOGI("%s\\%s moved to %s\\%s (%lu bytes); the old one is now %s", SDP_OLD_PATH, name, SDP_NEW_PATH,
         SDP_D_CONFIG, (unsigned long)size, old);
    return 0;
}

/* file @f into folder @to, if it is in \IC-705: 0 (moved, nothing to
 * move, or it stays: too big), or the card's E_ code */
static int move_one(int f, uint32_t to)
{
    const char *name = sdp_file_name(f);
    uint32_t cluster, size, n = 0, room;
    uint8_t *buf;
    int r, had;

    if ((r = fat_find_in(ic705_dir, name, 0, &cluster, &size)))
        return r == E_NOFILE ? 0 : r;   /* nothing to move */
    r = fat_find_in(to, name, 0, &cluster, &n);
    if (r && r != E_NOFILE)
        return r;
    had = !r;
    room = ((size > n ? size : n) + 511) & ~511u;
    if (!room)
        room = 512;
    if (size > SDP_MOVE_MAX || n > SDP_MOVE_MAX || !heap_room(room) || !(buf = pvPortMalloc(room))) {
        LOGW("%s\\%s: %lu bytes, too big to move (or no memory): used where it is", SDP_OLD_PATH, name,
             (unsigned long)size);
        return 0;
    }
    r = copy(f, to, buf, room, had);
    vPortFree(buf);
    return r;
}

int sdp_move(void)
{
    uint32_t to;
    int r;

    if (!ic705_dir)
        return E_NOCARD;
    for (int f = 0; f < SDF_FILES; f++) {
        int k = sdp_file_kind(f);

        if (!sdp_file_moved(f) || !sdp_ready(k))
            continue;                   /* its folder not made: it stays (sdp_start said so) */
        /* the first failure ends it, as in sdp_start: one time-out at most */
        if ((r = sdp_new_dir(k, &to)) || (r = move_one(f, to))) {
            LOGW("%s\\%s not moved: %s; it and the files after it stay in %s", SDP_OLD_PATH,
                 sdp_file_name(f), error_name(r), SDP_OLD_PATH);
            return r;
        }
        sdp_file_dir(f, &to);           /* where it is now, for sdp_file_path */
    }
    return 0;
}

#undef LOG_TAG

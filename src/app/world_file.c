/* WORLD.MAP from the card: see world_file.h */
#define LOG_TAG "world"
#include "FreeRTOS.h"
#include "task.h"
#include "heap_room.h"
#include "fat.h"
#include "lib.h"
#include "log.h"
#include "remote.h"
#include "world_file.h"
#include "sd_paths.h"

static uint8_t *px;                     /* the remote task's to make and free */
static struct wmap_info info;
static volatile int want, state = WF_NONE, err;

void world_file_want(int on)
{
    taskENTER_CRITICAL();
    want = on;
    if (on && state != WF_OK)
        state = WF_READING;
    taskEXIT_CRITICAL();
}

int world_file_state(void)
{
    return state;
}

const uint8_t *world_file_px(void)
{
    return state == WF_OK && want ? px : 0;
}

const struct wmap_info *world_file_info(void)
{
    return &info;
}

const char *world_file_note(void)
{
    switch (state) {
    case WF_NONE:    return "";
    case WF_READING: return "Reading WORLD.MAP";
    case WF_OK:      return "";
    case WF_NOFILE:  return "WORLD map file missing";
    case WF_NOCARD:  return "WORLD map: no card";
    case WF_NOMEM:   return HEAP_NO_ROOM;
    default:         return err ? wmap_error(err) : "WORLD.MAP: too long";
    }
}

static int load(void)
{
    uint32_t dir, cluster, size, room;
    uint8_t *file;
    int r;

    err = 0;
    if (!ic705_dir && card_open())
        return WF_NOCARD;
    if (!ic705_dir)
        return WF_NOCARD;
    if (sdp_find(SDP_MAPS, WMAP_FILE, &dir, &cluster, &size))      /* \SHACKBOX\MAPS, else \IC-705 */
        return WF_NOFILE;
    if (size > WMAP_MAX) {
        LOGW("%s: %lu bytes, past %d", WMAP_FILE, (unsigned long)size, WMAP_MAX);
        return WF_BAD;
    }
    room = (size + 511) / 512 * 512;    /* whole sectors are read */
    if (!px && (!heap_room(WMAP_BYTES + room) || !(px = pvPortMalloc(WMAP_BYTES))))
        return WF_NOMEM;
    if (!heap_room(room) || !(file = pvPortMalloc(room ? room : 512)))
        return WF_NOMEM;
    if (size && fat_load(cluster, size, file, room)) {
        vPortFree(file);
        LOGW("%s: not read", WMAP_FILE);
        err = WMAP_E_SHORT;
        return WF_BAD;
    }
    r = wmap_parse(file, size, px, &info);
    vPortFree(file);
    if (r != WMAP_OK) {
        err = r;
        LOGW("%s", wmap_error(r));
        return WF_BAD;
    }
    LOGI("%s: %lu bytes, %d colours", WMAP_FILE, (unsigned long)size, info.colours);
    return WF_OK;
}

void world_file_poll(void)
{
    uint8_t *drop = 0;
    int s;

    if (state == WF_READING && want) {
        s = load();
        taskENTER_CRITICAL();
        if (state == WF_READING)
            state = want ? s : WF_NONE;
        taskEXIT_CRITICAL();
    }
    /* not wanted: the buffer back to the heap */
    taskENTER_CRITICAL();
    if (!want && px) {
        drop = px;
        px = 0;
        state = WF_NONE;
    }
    taskEXIT_CRITICAL();
    if (drop)
        vPortFree(drop);
}

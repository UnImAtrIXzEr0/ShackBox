/*
 * BLE meter client on the NimBLE host (ESP-IDF v5). See ble_meter.h.
 *
 * Everything here runs in the NimBLE host task (GAP/GATT callbacks and a
 * 100 ms callout), so the connection state needs no lock; only the hub,
 * shared with the TCP task, is locked.
 *
 * Meters (see README.md; none tested on hardware):
 *  - OWON plus, old OWON B35, BDM (Aneng/ZOYI/BSIDE): service 0xFFF0,
 *    notifications on 0xFFF4, no handshake; frame type picked by length.
 *  - UNI-T UT60BT/UT161: ISSC transparent UART service 49535343-fe7d-...,
 *    notify ...-1e4d-..., write ...-8841-... (or ...-6daa-...); GET-NAME
 *    then GET-DATA before it sends anything.
 *
 * SPDX-License-Identifier: MIT
 */
#include "ble_meter.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

#include "bridge.h"

static const char *TAG = "ble";

#define TICK_MS 100
#define RESCAN_DELAY_MS 1000u
#define SETUP_TIMEOUT_MS 20000u /* connect + discovery + subscribe */
#define CONNECT_TIMEOUT_MS 10000

typedef enum {
    ST_IDLE,
    ST_SCANNING,
    ST_CONNECTING,
    ST_DISCOVERING,
    ST_READY
} state_t;

static struct {
    uint8_t own_addr_type;
    state_t st;
    uint32_t st_since;
    uint16_t conn;
    char name[DMM_NAME_MAX + 1];

    int use_unit;          /* ISSC service found: UNI-T protocol */
    uint16_t fff0_start, fff0_end;
    uint16_t issc_start, issc_end;
    uint16_t svc_end;
    uint16_t notify_val, notify_end;
    uint16_t write_val;
    uint8_t write_props;
    uint16_t cccd;

    int want_mac;
    uint8_t mac[6]; /* NimBLE order: val[0] is the last byte as printed */

    dmm_unit_rx_t urx;
    dmm_unit_hs_t hs;
} s;

static struct ble_npl_callout s_tick;

/* ISSC transparent UART UUIDs share the first 4 bytes 49535343; the next
 * 2 bytes tell them apart. */
static uint16_t issc_short(const ble_uuid_t *u)
{
    if (u->type != BLE_UUID_TYPE_128)
        return 0;
    const uint8_t *v = BLE_UUID128(u)->value; /* little-endian */
    if (v[15] != 0x49 || v[14] != 0x53 || v[13] != 0x53 || v[12] != 0x43)
        return 0;
    return (uint16_t)((v[11] << 8) | v[10]);
}

#define ISSC_SERVICE 0xFE7Du
#define ISSC_NOTIFY 0x1E4Du
#define ISSC_WRITE 0x8841u
#define ISSC_WRITE_ALT 0x6DAAu

static void set_state(state_t st)
{
    s.st = st;
    s.st_since = bridge_now_ms();
}

static int gap_event(struct ble_gap_event *ev, void *arg);

/* ---- Scan ------------------------------------------------------------------ */

static const char *const NAME_PREFIXES[] = {
    "BDM", "OWON", "B35T", "B41T", "OW18", "CM2100", "UT60BT", "UT161",
};

static int name_matches(const uint8_t *name, uint8_t len)
{
    for (size_t i = 0; i < sizeof(NAME_PREFIXES) / sizeof(NAME_PREFIXES[0]);
         i++) {
        size_t pl = strlen(NAME_PREFIXES[i]);
        if (len >= pl && memcmp(name, NAME_PREFIXES[i], pl) == 0)
            return 1;
    }
    return 0;
}

static void start_scan(void)
{
    struct ble_gap_disc_params dp;
    memset(&dp, 0, sizeof(dp));
    dp.passive = 0; /* active: names often come in the scan response */
    dp.filter_duplicates = 1;
    int rc = ble_gap_disc(s.own_addr_type, BLE_HS_FOREVER, &dp, gap_event, NULL);
    if (rc == 0) {
        set_state(ST_SCANNING);
        ESP_LOGI(TAG, "scanning for a meter");
    } else {
        ESP_LOGW(TAG, "scan did not start: rc=%d", rc);
        set_state(ST_IDLE);
    }
}

static void on_disc(const struct ble_gap_disc_desc *d)
{
    struct ble_hs_adv_fields f;
    if (ble_hs_adv_parse_fields(&f, d->data, d->length_data) != 0)
        return;
    if (s.want_mac) {
        if (memcmp(d->addr.val, s.mac, 6) != 0)
            return;
    } else if (!f.name || !name_matches(f.name, f.name_len)) {
        return;
    }

    size_t nl = f.name ? f.name_len : 0;
    if (nl > DMM_NAME_MAX)
        nl = DMM_NAME_MAX;
    memset(s.name, 0, sizeof(s.name));
    if (nl)
        memcpy(s.name, f.name, nl);

    if (ble_gap_disc_cancel() != 0)
        return;
    ESP_LOGI(TAG, "found \"%s\", connecting", s.name);
    set_state(ST_CONNECTING);
    int rc = ble_gap_connect(s.own_addr_type, &d->addr, CONNECT_TIMEOUT_MS,
                             NULL, gap_event, NULL);
    if (rc != 0) {
        ESP_LOGW(TAG, "connect failed to start: rc=%d", rc);
        set_state(ST_IDLE);
    }
}

/* ---- Discovery and subscription ---------------------------------------------- */

static void drop_link(const char *why)
{
    ESP_LOGW(TAG, "dropping the link: %s", why);
    if (s.conn != BLE_HS_CONN_HANDLE_NONE)
        ble_gap_terminate(s.conn, BLE_ERR_REM_USER_CONN_TERM);
    else
        set_state(ST_IDLE);
}

static int write_cmd(uint8_t cmd)
{
    if (!s.write_val)
        return -1;
    uint8_t b[6];
    dmm_unit_cmd(cmd, b);
    if (s.write_props & BLE_GATT_CHR_PROP_WRITE_NO_RSP)
        return ble_gattc_write_no_rsp_flat(s.conn, s.write_val, b, sizeof(b));
    return ble_gattc_write_flat(s.conn, s.write_val, b, sizeof(b), NULL, NULL);
}

static void do_action(dmm_hs_action_t a)
{
    int rc = 0;
    switch (a) {
    case DMM_HS_ACT_SEND_NAME: rc = write_cmd(DMM_UNIT_CMD_GET_NAME); break;
    case DMM_HS_ACT_SEND_DATA: rc = write_cmd(DMM_UNIT_CMD_GET_DATA); break;
    case DMM_HS_ACT_GIVE_UP: drop_link("UNI-T handshake got no answer"); return;
    default: return;
    }
    if (rc != 0)
        ESP_LOGW(TAG, "command write failed: rc=%d", rc);
}

static int on_subscribed(uint16_t conn, const struct ble_gatt_error *err,
                         struct ble_gatt_attr *attr, void *arg)
{
    (void)conn;
    (void)attr;
    (void)arg;
    if (err->status != 0) {
        drop_link("could not enable notifications");
        return 0;
    }
    uint32_t now = bridge_now_ms();
    set_state(ST_READY);
    dmm_hub_connected(bridge_hub_lock(), s.name, now);
    bridge_hub_unlock();
    ESP_LOGI(TAG, "subscribed (%s)", s.use_unit ? "UNI-T" : "0xFFF0 meter");
    if (s.use_unit) {
        dmm_unit_rx_init(&s.urx);
        do_action(dmm_unit_hs_start(&s.hs, now));
    }
    return 0;
}

static int on_dsc(uint16_t conn, const struct ble_gatt_error *err,
                  uint16_t chr_val_handle, const struct ble_gatt_dsc *dsc,
                  void *arg)
{
    (void)chr_val_handle;
    (void)arg;
    if (err->status == 0) {
        if (!s.cccd &&
            ble_uuid_cmp(&dsc->uuid.u,
                         BLE_UUID16_DECLARE(BLE_GATT_DSC_CLT_CFG_UUID16)) == 0)
            s.cccd = dsc->handle;
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        drop_link("descriptor discovery failed");
        return 0;
    }
    if (!s.cccd) {
        ESP_LOGW(TAG, "no CCCD found; trying the handle after the value");
        s.cccd = (uint16_t)(s.notify_val + 1);
    }
    static const uint8_t on[2] = {0x01, 0x00};
    if (ble_gattc_write_flat(conn, s.cccd, on, sizeof(on), on_subscribed,
                             NULL) != 0)
        drop_link("CCCD write failed to start");
    return 0;
}

static int on_chr(uint16_t conn, const struct ble_gatt_error *err,
                  const struct ble_gatt_chr *chr, void *arg)
{
    (void)arg;
    if (err->status == 0) {
        /* the first characteristic after the notify one ends its range */
        if (s.notify_val && !s.notify_end && chr->def_handle > s.notify_val)
            s.notify_end = (uint16_t)(chr->def_handle - 1);
        if (s.use_unit) {
            uint16_t id = issc_short(&chr->uuid.u);
            if (id == ISSC_NOTIFY && !s.notify_val)
                s.notify_val = chr->val_handle;
            else if (id == ISSC_WRITE ||
                     (id == ISSC_WRITE_ALT && !s.write_val)) {
                s.write_val = chr->val_handle;
                s.write_props = chr->properties;
            }
        } else {
            uint16_t id = ble_uuid_u16(&chr->uuid.u);
            if (id == 0xFFF4 && !s.notify_val)
                s.notify_val = chr->val_handle;
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        drop_link("characteristic discovery failed");
        return 0;
    }
    if (!s.notify_val) {
        drop_link("no notify characteristic");
        return 0;
    }
    if (s.use_unit && !s.write_val) {
        drop_link("UNI-T meter without a write characteristic");
        return 0;
    }
    uint16_t end = s.notify_end ? s.notify_end : s.svc_end;
    if (end <= s.notify_val) {
        s.cccd = (uint16_t)(s.notify_val + 1);
        struct ble_gatt_error done = {.status = BLE_HS_EDONE};
        return on_dsc(conn, &done, s.notify_val, NULL, NULL);
    }
    if (ble_gattc_disc_all_dscs(conn, s.notify_val, end, on_dsc, NULL) != 0)
        drop_link("descriptor discovery failed to start");
    return 0;
}

static int on_svc(uint16_t conn, const struct ble_gatt_error *err,
                  const struct ble_gatt_svc *svc, void *arg)
{
    (void)arg;
    if (err->status == 0) {
        if (ble_uuid_u16(&svc->uuid.u) == 0xFFF0) {
            s.fff0_start = svc->start_handle;
            s.fff0_end = svc->end_handle;
        } else if (issc_short(&svc->uuid.u) == ISSC_SERVICE) {
            s.issc_start = svc->start_handle;
            s.issc_end = svc->end_handle;
        }
        return 0;
    }
    if (err->status != BLE_HS_EDONE) {
        drop_link("service discovery failed");
        return 0;
    }
    uint16_t start;
    if (s.issc_start) {
        s.use_unit = 1;
        start = s.issc_start;
        s.svc_end = s.issc_end;
    } else if (s.fff0_start) {
        s.use_unit = 0;
        start = s.fff0_start;
        s.svc_end = s.fff0_end;
    } else {
        drop_link("no 0xFFF0 or ISSC service");
        return 0;
    }
    if (ble_gattc_disc_all_chrs(conn, start, s.svc_end, on_chr, NULL) != 0)
        drop_link("characteristic discovery failed to start");
    return 0;
}

/* ---- Notifications -------------------------------------------------------- */

static void on_unit_frame(void *ctx, dmm_unit_kind_t kind, const uint8_t *f,
                          size_t n)
{
    (void)ctx;
    uint32_t now = bridge_now_ms();
    if (kind == DMM_UNIT_DATA) {
        dmm_hub_frame(bridge_hub_lock(), DMM_FAM_UNIT, f, n, now);
        bridge_hub_unlock();
    }
    do_action(dmm_unit_hs_frame(&s.hs, kind, now));
}

static void on_notify(const struct ble_gap_event *ev)
{
    if (s.st != ST_READY || ev->notify_rx.attr_handle != s.notify_val)
        return;
    uint8_t buf[64];
    uint16_t len = OS_MBUF_PKTLEN(ev->notify_rx.om);
    if (len > sizeof(buf))
        len = sizeof(buf); /* longer than any meter frame: will not decode */
    if (os_mbuf_copydata(ev->notify_rx.om, 0, len, buf) != 0)
        return;
    if (s.use_unit) {
        dmm_unit_rx_feed(&s.urx, buf, len, on_unit_frame, NULL);
    } else {
        dmm_hub_frame(bridge_hub_lock(), DMM_FAM_UNKNOWN, buf, len,
                      bridge_now_ms());
        bridge_hub_unlock();
    }
}

/* ---- GAP events ------------------------------------------------------------ */

static void reset_link(void)
{
    s.conn = BLE_HS_CONN_HANDLE_NONE;
    s.use_unit = 0;
    s.fff0_start = s.fff0_end = s.issc_start = s.issc_end = 0;
    s.svc_end = s.notify_val = s.notify_end = s.write_val = s.cccd = 0;
    s.write_props = 0;
    dmm_unit_hs_init(&s.hs);
}

static int gap_event(struct ble_gap_event *ev, void *arg)
{
    (void)arg;
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC:
        if (s.st == ST_SCANNING)
            on_disc(&ev->disc);
        return 0;
    case BLE_GAP_EVENT_DISC_COMPLETE:
        if (s.st == ST_SCANNING)
            set_state(ST_IDLE);
        return 0;
    case BLE_GAP_EVENT_CONNECT:
        if (ev->connect.status != 0) {
            ESP_LOGW(TAG, "connect failed: status=%d", ev->connect.status);
            reset_link();
            set_state(ST_IDLE);
            return 0;
        }
        reset_link();
        s.conn = ev->connect.conn_handle;
        set_state(ST_DISCOVERING);
        if (ble_gattc_disc_all_svcs(s.conn, on_svc, NULL) != 0)
            drop_link("service discovery failed to start");
        return 0;
    case BLE_GAP_EVENT_DISCONNECT:
        ESP_LOGI(TAG, "meter disconnected: reason=0x%x", ev->disconnect.reason);
        dmm_hub_disconnected(bridge_hub_lock());
        bridge_hub_unlock();
        reset_link();
        set_state(ST_IDLE);
        return 0;
    case BLE_GAP_EVENT_NOTIFY_RX:
        on_notify(ev);
        return 0;
    default:
        return 0;
    }
}

/* ---- Housekeeping tick, host start ---------------------------------------- */

static void tick(struct ble_npl_event *ev)
{
    (void)ev;
    uint32_t now = bridge_now_ms();
    uint32_t age = now - s.st_since;
    switch (s.st) {
    case ST_IDLE:
        if (age >= RESCAN_DELAY_MS)
            start_scan();
        break;
    case ST_CONNECTING:
    case ST_DISCOVERING:
        if (age >= SETUP_TIMEOUT_MS) {
            if (s.conn != BLE_HS_CONN_HANDLE_NONE) {
                drop_link("setup took too long");
            } else {
                ble_gap_conn_cancel();
                set_state(ST_IDLE);
            }
        }
        break;
    case ST_READY:
        if (s.use_unit)
            do_action(dmm_unit_hs_tick(&s.hs, now));
        break;
    default:
        break;
    }
    ble_npl_callout_reset(&s_tick, ble_npl_time_ms_to_ticks32(TICK_MS));
}

static void on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc == 0)
        rc = ble_hs_id_infer_auto(0, &s.own_addr_type);
    if (rc != 0) {
        ESP_LOGE(TAG, "no usable BLE address: rc=%d", rc);
        return;
    }
    set_state(ST_IDLE);
    ble_npl_callout_reset(&s_tick, ble_npl_time_ms_to_ticks32(TICK_MS));
}

static void on_reset(int reason)
{
    ESP_LOGW(TAG, "BLE host reset: reason=%d", reason);
    s.st = ST_IDLE;
}

static void host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static int parse_mac(const char *str, uint8_t out[6])
{
    unsigned b[6];
    if (sscanf(str, "%2x:%2x:%2x:%2x:%2x:%2x", &b[0], &b[1], &b[2], &b[3],
               &b[4], &b[5]) != 6)
        return 0;
    for (int i = 0; i < 6; i++)
        out[i] = (uint8_t)b[5 - i]; /* NimBLE keeps addresses reversed */
    return 1;
}

void ble_meter_start(const bridge_settings_t *cfg)
{
    memset(&s, 0, sizeof(s));
    reset_link();
    s.st = ST_IDLE;
    if (cfg->meter_mac[0]) {
        s.want_mac = parse_mac(cfg->meter_mac, s.mac);
        if (!s.want_mac)
            ESP_LOGW(TAG, "meter_mac \"%s\" ignored", cfg->meter_mac);
    }

    esp_err_t err = nimble_port_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nimble_port_init: %s", esp_err_to_name(err));
        return;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_npl_callout_init(&s_tick, nimble_port_get_dflt_eventq(), tick, NULL);
    nimble_port_freertos_init(host_task);
}

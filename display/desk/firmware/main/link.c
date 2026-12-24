#include "link.h"
#include <string.h>
#include "esp_log.h"
#include "esp_random.h"
#include "host/ble_hs.h"
#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define NAME "Desk Display"
static const char *TAG = "link";
static link_callbacks_t cb;
static uint8_t addr_type;
static volatile bool paired;

// 5d1c0001-7a3e-4c57-9b1d-2f6e8a40c3b2 and ...0002, ...0003 (bytes reversed)
#define UUID(n) BLE_UUID128_INIT(0xb2, 0xc3, 0x40, 0x8a, 0x6e, 0x2f, 0x1d, 0x9b, 0x57, 0x4c, 0x3e, 0x7a, n, 0x00, 0x1c, 0x5d)
static const ble_uuid128_t SERVICE = UUID(1), INBOX = UUID(2), STATUS = UUID(3);

void ble_store_config_init(void);
static void advertise(void);

bool link_paired(void) { return paired; }

static int inbox(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *c, void *arg) {
    static uint8_t b[520];
    uint16_t n = 0;
    // The stack enforces this already through the characteristic's flags; checked again on purpose.
    struct ble_gap_conn_desc d;
    if (ble_gap_conn_find(conn, &d) || !d.sec_state.encrypted || !d.sec_state.authenticated) return BLE_ATT_ERR_INSUFFICIENT_AUTHEN;
    if (ble_hs_mbuf_to_flat(c->om, b, sizeof b, &n)) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    bool ok = cb.message(b, n);
    memset(b, 0, sizeof b);
    return ok ? 0 : BLE_ATT_ERR_UNLIKELY;
}

static int status(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *c, void *arg) {
    uint8_t v = cb.state();             // a missing bit asks the PC to send that part again
    return os_mbuf_append(c->om, &v, 1) ? BLE_ATT_ERR_INSUFFICIENT_RES : 0;
}

static const struct ble_gatt_svc_def SERVICES[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &SERVICE.u,
     .characteristics = (struct ble_gatt_chr_def[]){
         {.uuid = &INBOX.u, .access_cb = inbox,
          .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC | BLE_GATT_CHR_F_WRITE_AUTHEN},
         {.uuid = &STATUS.u, .access_cb = status,
          .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC | BLE_GATT_CHR_F_READ_AUTHEN},
         {0}}},
    {0},
};

// Once a PC is paired, only that PC can connect. Returns false if none is paired.
static bool allow_only_paired_pc(void) {
    ble_addr_t peer;
    int n = 0;
    if (ble_store_util_bonded_peers(&peer, &n, 1) || n < 1) return false;
    int rc = ble_gap_wl_set(&peer, 1);
    if (rc) ESP_LOGE(TAG, "allow list: %d", rc);
    return true;
}

static int on_gap(struct ble_gap_event *e, void *arg) {
    struct ble_gap_conn_desc d;
    switch (e->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (e->connect.status) { advertise(); break; }
        if (!ble_gap_conn_find(e->connect.conn_handle, &d)) {
            // Notice a lost link after 2 seconds
            struct ble_gap_upd_params p = {.itvl_min = 24, .itvl_max = 40, .latency = 0, .supervision_timeout = 200};
            ble_gap_update_params(e->connect.conn_handle, &p);
        }
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        cb.code(0, false);
        cb.connected(false);
        advertise();
        break;
    case BLE_GAP_EVENT_ENC_CHANGE:
        cb.code(0, false);
        if (e->enc_change.status || ble_gap_conn_find(e->enc_change.conn_handle, &d) || !d.sec_state.authenticated) {
            ble_gap_terminate(e->enc_change.conn_handle, BLE_ERR_AUTH_FAIL);
            break;
        }
        paired = true;
        cb.connected(true);
        break;
    case BLE_GAP_EVENT_PASSKEY_ACTION:
        if (e->passkey.params.action == BLE_SM_IOACT_DISP) {
            struct ble_sm_io io = {.action = BLE_SM_IOACT_DISP, .passkey = esp_random() % 1000000};
            cb.code(io.passkey, true);
            ble_sm_inject_io(e->passkey.conn_handle, &io);
        }
        break;
    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // The PC forgot us and wants to pair again: refuse. The five-plugs reset is the way back.
        return BLE_GAP_REPEAT_PAIRING_IGNORE;
    case BLE_GAP_EVENT_ADV_COMPLETE:
        advertise();
        break;
    }
    return 0;
}

static void advertise(void) {
    paired = allow_only_paired_pc();
    struct ble_hs_adv_fields f = {.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP};
    f.name = (const uint8_t *)NAME;
    f.name_len = strlen(NAME);
    f.name_is_complete = 1;
    struct ble_hs_adv_fields r = {.uuids128 = &SERVICE, .num_uuids128 = 1, .uuids128_is_complete = 1};
    ble_gap_adv_set_fields(&f);
    ble_gap_adv_rsp_set_fields(&r);
    struct ble_gap_adv_params p = {
        .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = 160, .itvl_max = 240,       // 100 to 150 ms
        .filter_policy = paired ? BLE_HCI_ADV_FILT_CONN : BLE_HCI_ADV_FILT_NONE,
    };
    int rc = ble_gap_adv_start(addr_type, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
    if (rc && rc != BLE_HS_EALREADY) ESP_LOGE(TAG, "advertise: %d", rc);
}

static bool forget;
static void on_sync(void) {
    ESP_ERROR_CHECK(ble_hs_util_ensure_addr(0));
    ESP_ERROR_CHECK(ble_hs_id_infer_auto(0, &addr_type));
    if (forget) { ble_store_clear(); forget = false; }
    advertise();
}

static void host_task(void *arg) { nimble_port_run(); nimble_port_freertos_deinit(); }

void link_start(const link_callbacks_t *callbacks, bool forget_pc) {
    cb = *callbacks;
    forget = forget_pc;
    ESP_ERROR_CHECK(nimble_port_init());
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_DISP_ONLY;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 1;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_ERROR_CHECK(ble_gatts_count_cfg(SERVICES));
    ESP_ERROR_CHECK(ble_gatts_add_svcs(SERVICES));
    ble_svc_gap_device_name_set(NAME);
    ble_store_config_init();
    nimble_port_freertos_init(host_task);
}

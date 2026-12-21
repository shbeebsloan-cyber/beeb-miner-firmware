// Beeb Miner setup over Bluetooth, for the Shbeeb Pool app.
//
// The app reads "info" (this miner's one-time public key) and "networks" (WiFi it can see), then
// writes the home WiFi and mining settings to "settings", encrypted. The key is made from an X25519
// exchange plus the secret in the QR code on the screen, so only someone who can see the miner can
// set it up, and nobody listening nearby can read the WiFi password. The miner tries the WiFi first,
// says on "status" how that went, and saves everything only if it works.
#include <string.h>
#include "cJSON.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "beeb_ble.h"
#include "beeb_crypto.h"
#include "connect.h"
#include "http_server.h"
#include "nvs_config.h"

#define MAX_MESSAGE 1536
#define SECRET_LEN 10

static const char * TAG = "beeb_ble";

// be3bxxxx-5b8e-4d1c-9a67-0c5e7a11b1e5, bytes in reverse
#define BEEB_UUID(x) BLE_UUID128_INIT(0xe5, 0xb1, 0x11, 0x7a, 0x5e, 0x0c, 0x67, 0x9a, 0x1c, 0x4d, 0x8e, 0x5b, x, 0x00, 0x3b, 0xbe)
static const ble_uuid128_t SERVICE = BEEB_UUID(0x01), INFO = BEEB_UUID(0x02), NETWORKS = BEEB_UUID(0x03), SETTINGS = BEEB_UUID(0x04), STATUS = BEEB_UUID(0x05);

static GlobalState * state;
static char secret[SECRET_LEN + 1], code[5];
static BeebKeys keys;
static char status_text[24] = "ready", networks_json[500] = "[]";
static uint16_t status_handle, connection = BLE_HS_CONN_HANDLE_NONE;
static uint8_t own_addr_type;
static uint8_t message[MAX_MESSAGE];
static uint16_t message_have, message_total;
static SemaphoreHandle_t message_ready;
static volatile bool busy, restarting, synced;

static void advertise(void);

const char * beeb_ble_secret(void)
{
#ifdef BEEB_BLE_TEST
    strcpy(secret, "TESTTEST22");
#endif
    if (!secret[0]) {
        static const char LETTERS[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ"; // 31, none that look alike
        for (int i = 0; i < SECRET_LEN; ) {
            uint8_t b;
            esp_fill_random(&b, 1);
            if (b < 248) secret[i++] = LETTERS[b % 31];
        }
    }
    return secret;
}

bool beeb_ble_restarting(void) { return restarting; }

static int rng(void * ctx, unsigned char * out, size_t len) { esp_fill_random(out, len); return 0; }

static void set_status(const char * text)
{
    strlcpy(status_text, text, sizeof(status_text));
    ESP_LOGI(TAG, "Setup: %s", text);
    ble_gatts_chr_updated(status_handle);
}

static void scan_networks(void)
{
    static wifi_ap_record_simple_t found[20];
    uint16_t n = 0;
    if (wifi_scan(found, &n) != ESP_OK) return;
    cJSON * list = cJSON_CreateArray();
    for (int i = 0; i < n; i++) { // strongest first
        bool seen = found[i].ssid[0] == 0;
        cJSON * e;
        cJSON_ArrayForEach(e, list) if (!strcmp(cJSON_GetStringValue(cJSON_GetArrayItem(e, 0)), found[i].ssid)) seen = true;
        if (seen) continue;
        cJSON * item = cJSON_CreateArray();
        cJSON_AddItemToArray(item, cJSON_CreateString(found[i].ssid));
        cJSON_AddItemToArray(item, cJSON_CreateNumber(found[i].authmode != WIFI_AUTH_OPEN));
        cJSON_AddItemToArray(list, item);
        char * s = cJSON_PrintUnformatted(list);
        bool fits = s && strlen(s) < sizeof(networks_json);
        if (fits) strcpy(networks_json, s);
        cJSON_free(s);
        if (!fits) break;
    }
    cJSON_Delete(list);
}

// Only what setup needs: never the clock, the voltage or the fan.
static bool allowed(const char * key)
{
    return !strcmp(key, "hostname") || !strncmp(key, "stratum", 7) || !strncmp(key, "fallbackStratum", 15);
}

static void handle_message(void)
{
    char * text = beeb_crypto_open(&keys, rng, message, message_total);
    if (!text) { set_status("wrong_code"); return; }
    cJSON * root = cJSON_Parse(text);
    memset(text, 0, strlen(text)); free(text);
    const char * ssid = cJSON_GetStringValue(cJSON_GetObjectItem(root, "ssid"));
    const char * pass = cJSON_GetStringValue(cJSON_GetObjectItem(root, "wifiPass"));
    if (!ssid || !pass || !ssid[0] || strlen(ssid) > 32 || strlen(pass) > 63) { cJSON_Delete(root); set_status("bad_settings"); return; }

#ifdef BEEB_BLE_TEST
    if (!strcmp(pass, "@saved")) pass = nvs_config_get_string(NVS_CONFIG_WIFI_PASS); // the tester doesn't know the real one
#endif
    set_status("joining");
    int r = wifi_try(ssid, pass, 25000);
    if (r != 0) {
        cJSON_Delete(root);
        set_status(r == WIFI_REASON_NO_AP_FOUND || r == WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY || r == WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD || r == WIFI_REASON_NO_AP_FOUND_IN_RSSI_THRESHOLD ? "not_found"
            : r == WIFI_REASON_AUTH_FAIL || r == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT || r == WIFI_REASON_HANDSHAKE_TIMEOUT ? "wrong_password" : "no_wifi");
        return;
    }
    restarting = true;
    cJSON * safe = cJSON_CreateObject(), * item;
    cJSON_ArrayForEach(item, root) if (allowed(item->string)) cJSON_AddItemToObject(safe, item->string, cJSON_Duplicate(item, false));
    char * redirect = NULL;
    bool ok = check_settings_and_update(safe, &redirect);
    free(redirect);
    cJSON_Delete(safe);
    if (ok) {
        nvs_config_set_string(NVS_CONFIG_WIFI_SSID, ssid);
        nvs_config_set_string(NVS_CONFIG_WIFI_PASS, pass);
    }
    cJSON_Delete(root);
    set_status(ok ? "online" : "bad_settings");
    vTaskDelay(pdMS_TO_TICKS(3000)); // settings are written in the background, and the app gets to read the status
    esp_restart();
}

static int on_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt * ctxt, void * arg)
{
    const ble_uuid_t * id = ctxt->chr->uuid;
    if (ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        char out[160];
        const char * s = out;
        if (!ble_uuid_cmp(id, &INFO.u)) {
            char hex[65];
            for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", keys.public_key[i]);
            snprintf(out, sizeof(out), "{\"v\":1,\"code\":\"%s\",\"board\":\"%s\",\"key\":\"%s\"}", code, state->DEVICE_CONFIG.board_version, keys.ready ? hex : "");
        } else s = !ble_uuid_cmp(id, &NETWORKS.u) ? networks_json : status_text;
        return os_mbuf_append(ctxt->om, s, strlen(s)) == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || ble_uuid_cmp(id, &SETTINGS.u)) return BLE_ATT_ERR_UNLIKELY;
    // Pieces: offset (2 bytes), total size (2 bytes), data
    uint8_t part[512];
    uint16_t len = 0;
    if (busy || restarting) return BLE_ATT_ERR_PREPARE_QUEUE_FULL;
    if (ble_hs_mbuf_to_flat(ctxt->om, part, sizeof(part), &len) || len < 5) return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    uint16_t at = part[0] | part[1] << 8, total = part[2] | part[3] << 8, n = len - 4;
    if (at == 0) { message_have = 0; message_total = total; }
    if (total > MAX_MESSAGE || total != message_total || at != message_have || at + n > total) return BLE_ATT_ERR_INVALID_OFFSET;
    memcpy(message + at, part + 4, n);
    message_have += n;
    if (message_have == message_total) { busy = true; xSemaphoreGive(message_ready); }
    return 0;
}

static const struct ble_gatt_svc_def SERVICES[] = {
    { .type = BLE_GATT_SVC_TYPE_PRIMARY, .uuid = &SERVICE.u, .characteristics = (struct ble_gatt_chr_def[]) {
        { .uuid = &INFO.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_READ },
        { .uuid = &NETWORKS.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_READ },
        { .uuid = &SETTINGS.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_WRITE },
        { .uuid = &STATUS.u, .access_cb = on_access, .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY, .val_handle = &status_handle },
        { 0 } } },
    { 0 },
};

static int on_gap(struct ble_gap_event * event, void * arg)
{
    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) { advertise(); break; }
        connection = event->connect.conn_handle;
        message_have = message_total = 0;
        break;
    case BLE_GAP_EVENT_DISCONNECT:
        connection = BLE_HS_CONN_HANDLE_NONE;
        if (!busy) { beeb_crypto_new_key(&keys, rng); strcpy(status_text, "ready"); }
        advertise();
        break;
    case BLE_GAP_EVENT_ADV_COMPLETE: advertise(); break;
    }
    return 0;
}

static void advertise(void)
{
    if (!synced || ble_gap_adv_active()) return;
    struct ble_hs_adv_fields f = { .flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP, .uuids128 = &SERVICE, .num_uuids128 = 1, .uuids128_is_complete = 1,
        .name = (const uint8_t *) ble_svc_gap_device_name(), .name_len = strlen(ble_svc_gap_device_name()), .name_is_complete = 1 }; // exactly the 31 bytes there are
    struct ble_gap_adv_params p = { .conn_mode = BLE_GAP_CONN_MODE_UND, .disc_mode = BLE_GAP_DISC_MODE_GEN, .itvl_min = 32, .itvl_max = 48 }; // every 20-30 ms: found quickly
    int rc = ble_gap_adv_set_fields(&f);
    if (!rc) rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &p, on_gap, NULL);
    if (rc) ESP_LOGE(TAG, "Advertising failed: %d", rc);
}

static void on_sync(void) { ble_hs_util_ensure_addr(0); ble_hs_id_infer_auto(0, &own_addr_type); synced = true; advertise(); }
static void on_reset(int reason) { synced = false; ESP_LOGW(TAG, "Bluetooth reset: %d", reason); }
static void host_task(void * arg) { nimble_port_run(); nimble_port_freertos_deinit(); }

static bool start_radio(void)
{
    if (nimble_port_init() != ESP_OK) { ESP_LOGE(TAG, "Bluetooth did not start"); return false; }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    char name[16];
    snprintf(name, sizeof(name), "Beeb%s", code);
    if (ble_gatts_count_cfg(SERVICES) || ble_gatts_add_svcs(SERVICES) || ble_svc_gap_device_name_set(name)) return false;
    nimble_port_freertos_init(host_task);
    ESP_LOGI(TAG, "Ready for setup over Bluetooth as \"%s\"", name);
    return true;
}

static void stop_radio(void)
{
    synced = false;
    if (nimble_port_stop() == 0) nimble_port_deinit();
    ESP_LOGI(TAG, "On WiFi, Bluetooth off");
}

static void setup_task(void * arg)
{
    size_t n = strlen(state->SYSTEM_MODULE.ap_ssid);
    strlcpy(code, n >= 4 ? state->SYSTEM_MODULE.ap_ssid + n - 4 : "0000", sizeof(code));
    beeb_crypto_screen(&keys, beeb_ble_secret(), code);
    beeb_crypto_new_key(&keys, rng);

    bool on = false;
    int offline = 0;
    while (1) {
        bool connected = state->SYSTEM_MODULE.is_connected;
        offline = connected ? 0 : offline + 1;
        // At once on a new miner; after a minute without WiFi on one that had it.
#ifdef BEEB_BLE_TEST // only for beeb-release/ble_test.py: on all the time
        static int running; // a minute and a half after starting, so a crash in here leaves time to update again
        if (++running < 90) { vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        connected = false; offline = 99;
#endif
        // Looking for networks interrupts a connection attempt, so only a new miner does it.
        if (!on && !connected && (state->SYSTEM_MODULE.ssid[0] == 0 || offline > 60)) {
#ifdef BEEB_BLE_TEST
            scan_networks();
#endif
            if (state->SYSTEM_MODULE.ssid[0] == 0) scan_networks();
            on = start_radio();
            if (!on) { vTaskDelete(NULL); return; }
        } else if (on && connected && !busy && !restarting) {
            stop_radio();
            on = false;
        }
        if (xSemaphoreTake(message_ready, pdMS_TO_TICKS(1000)) == pdTRUE) {
            handle_message();
            memset(message, 0, sizeof(message));
            busy = false;
        }
    }
}

void beeb_ble_start(GlobalState * global_state)
{
    state = global_state;
    message_ready = xSemaphoreCreateBinary();
    if (!message_ready || xTaskCreate(setup_task, "beeb_ble", 8192, NULL, 4, NULL) != pdPASS) ESP_LOGE(TAG, "Bluetooth setup did not start");
}

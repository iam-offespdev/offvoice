#include "espnow_bridge.h"

#include <stdint.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "ESPNOW_BR";
static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

#define MAX_UNICAST_PEERS 19
#define MAX_LIVE_ENTRIES  24
#define NODE_ONLINE_TTL_MS 35000LL

typedef struct {
    bool used;
    int node_id;
    char mac[18];
    char name[24];
    int rssi;
    uint32_t state_mask;
    int64_t last_seen_ms;
    bool has_temp;
    float temp;
    bool has_hum;
    float hum;
    bool has_pir;
    int pir;
    bool has_lux;
    int lux;
    bool has_bat;
    int bat;
    char sens_txt[64];
} live_node_entry_t;

static bool s_ready = false;
static SemaphoreHandle_t s_lock = NULL;
static uint8_t s_unicast_ring[MAX_UNICAST_PEERS][6];
static int s_unicast_count = 0;
static int s_unicast_next = 0;
static live_node_entry_t s_live[MAX_LIVE_ENTRIES];

static const char *op_name(int op)
{
    switch (op) {
        case ESPNOW_OP_OFF:    return "off";
        case ESPNOW_OP_ON:     return "on";
        case ESPNOW_OP_TOGGLE: return "toggle";
        case ESPNOW_OP_PULSE:  return "pulse";
        case ESPNOW_OP_PWM:    return "pwm";
        case ESPNOW_OP_SERVO:  return "servo";
        default:               return "on";
    }
}

bool espnow_bridge_parse_mac(const char *mac_str, uint8_t out_mac[6])
{
    if (!mac_str || !mac_str[0] || strcasecmp(mac_str, "broadcast") == 0 ||
        strcasecmp(mac_str, "all") == 0) {
        memcpy(out_mac, BCAST_MAC, 6);
        return true;
    }
    unsigned int b[6] = {0};
    if (sscanf(mac_str, "%2x:%2x:%2x:%2x:%2x:%2x",
               &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) == 6) {
        if (strlen(mac_str) != 17) return false;
        for (int i = 0; i < 6; i++) out_mac[i] = (uint8_t)b[i];
        return true;
    }
    return false;
}

static void mac_to_str(const uint8_t mac[6], char out[18])
{
    snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static bool is_broadcast_mac(const uint8_t mac[6])
{
    return memcmp(mac, BCAST_MAC, 6) == 0;
}

static wifi_interface_t active_espnow_ifidx(void)
{
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) == ESP_OK && mode == WIFI_MODE_AP) {
        return WIFI_IF_AP;
    }
    return WIFI_IF_STA;
}

static esp_err_t ensure_peer(const uint8_t mac[6])
{
    if (esp_now_is_peer_exist(mac)) {
        return ESP_OK;
    }

    if (!is_broadcast_mac(mac) && s_unicast_count >= MAX_UNICAST_PEERS) {
        esp_now_del_peer(s_unicast_ring[s_unicast_next]);
        memcpy(s_unicast_ring[s_unicast_next], mac, 6);
        s_unicast_next = (s_unicast_next + 1) % MAX_UNICAST_PEERS;
    } else if (!is_broadcast_mac(mac)) {
        memcpy(s_unicast_ring[s_unicast_count], mac, 6);
        s_unicast_count++;
    }

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, mac, 6);
    peer.channel = 0; // Follow active Wi-Fi channel
    peer.ifidx = active_espnow_ifidx();
    peer.encrypt = false;

    esp_err_t err = esp_now_add_peer(&peer);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_now_add_peer failed: %s", esp_err_to_name(err));
    }
    return err;
}

static void record_heartbeat(const uint8_t *src_mac, int rssi, int node_id, const char *name,
                             bool has_state, uint32_t state_mask,
                             bool has_temp, float temp, bool has_hum, float hum,
                             bool has_pir, int pir, bool has_lux, int lux,
                             bool has_bat, int bat, const char *sens_txt)
{
    if (!src_mac || !s_lock) return;
    char mac_str[18];
    mac_to_str(src_mac, mac_str);
    int64_t now_ms = esp_timer_get_time() / 1000LL;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    int idx = -1;
    int oldest = 0;
    for (int i = 0; i < MAX_LIVE_ENTRIES; i++) {
        if (s_live[i].used && strcasecmp(s_live[i].mac, mac_str) == 0) {
            idx = i;
            break;
        }
        if (!s_live[i].used && idx < 0) {
            idx = i;
        }
        if (s_live[i].last_seen_ms < s_live[oldest].last_seen_ms) {
            oldest = i;
        }
    }
    if (idx < 0) idx = oldest;

    s_live[idx].used = true;
    strcpy(s_live[idx].mac, mac_str);
    if (node_id > 0) s_live[idx].node_id = node_id;
    if (name && name[0]) {
        strncpy(s_live[idx].name, name, sizeof(s_live[idx].name) - 1);
        s_live[idx].name[sizeof(s_live[idx].name) - 1] = '\0';
    }
    s_live[idx].rssi = rssi;
    if (has_state) s_live[idx].state_mask = state_mask;
    if (has_temp) { s_live[idx].has_temp = true; s_live[idx].temp = temp; }
    if (has_hum)  { s_live[idx].has_hum = true;  s_live[idx].hum = hum; }
    if (has_pir)  { s_live[idx].has_pir = true;  s_live[idx].pir = pir; }
    if (has_lux)  { s_live[idx].has_lux = true;  s_live[idx].lux = lux; }
    if (has_bat)  { s_live[idx].has_bat = true;  s_live[idx].bat = bat; }
    if (sens_txt && sens_txt[0]) {
        strncpy(s_live[idx].sens_txt, sens_txt, sizeof(s_live[idx].sens_txt) - 1);
        s_live[idx].sens_txt[sizeof(s_live[idx].sens_txt) - 1] = '\0';
    }
    s_live[idx].last_seen_ms = now_ms;
    xSemaphoreGive(s_lock);
}

static void on_recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    if (!info || !info->src_addr || !data || len <= 0 || len >= 240) return;
    char buf[241];
    memcpy(buf, data, (size_t)len);
    buf[len] = '\0';

    int rssi = info->rx_ctrl ? info->rx_ctrl->rssi : 0;
    int node_id = 0;
    bool has_state = false;
    uint32_t state_mask = 0;
    char node_name[24] = {0};
    bool has_temp = false, has_hum = false, has_pir = false, has_lux = false, has_bat = false;
    float temp = 0.0f, hum = 0.0f;
    int pir = 0, lux = 0, bat = 0;
    char sens_txt[64] = {0};

    cJSON *root = cJSON_Parse(buf);
    if (root) {
        cJSON *id_item = cJSON_GetObjectItem(root, "id");
        if (cJSON_IsNumber(id_item)) node_id = id_item->valueint;

        // FIX #4: Node channel discovery reply — broadcast active Hub channel immediately
        cJSON *creq = cJSON_GetObjectItem(root, "ch_req");
        if (cJSON_IsNumber(creq) && creq->valueint == 1) {
            int ch = espnow_bridge_get_channel();
            char ack[96];
            int alen = snprintf(ack, sizeof(ack), "{\"v\":1,\"ch_ack\":1,\"ch\":%d,\"id\":%d}", ch, node_id);
            if (alen > 0 && alen < (int)sizeof(ack) && s_ready) {
                esp_now_send(BCAST_MAC, (const uint8_t *)ack, (size_t)alen);
                ESP_LOGI(TAG, "CH_ACK -> node=%d ch=%d", node_id, ch);
            }
            cJSON_Delete(root);
            return;
        }

        cJSON *nm_item = cJSON_GetObjectItem(root, "name");
        if (cJSON_IsString(nm_item) && nm_item->valuestring[0]) {
            strncpy(node_name, nm_item->valuestring, sizeof(node_name) - 1);
        }
        cJSON *st_item = cJSON_GetObjectItem(root, "st");
        if (cJSON_IsNumber(st_item) && st_item->valueint >= 0) {
            has_state = true;
            state_mask = (uint32_t)st_item->valueint;
        }
        cJSON *it = cJSON_GetObjectItem(root, "temp");
        if (cJSON_IsNumber(it)) { has_temp = true; temp = (float)it->valuedouble; }
        it = cJSON_GetObjectItem(root, "hum");
        if (cJSON_IsNumber(it)) { has_hum = true; hum = (float)it->valuedouble; }
        it = cJSON_GetObjectItem(root, "pir");
        if (cJSON_IsNumber(it)) { has_pir = true; pir = it->valueint ? 1 : 0; }
        else if (cJSON_IsBool(it)) { has_pir = true; pir = cJSON_IsTrue(it) ? 1 : 0; }
        it = cJSON_GetObjectItem(root, "lux");
        if (cJSON_IsNumber(it)) { has_lux = true; lux = it->valueint; }
        it = cJSON_GetObjectItem(root, "bat");
        if (cJSON_IsNumber(it)) { has_bat = true; bat = it->valueint; }
        it = cJSON_GetObjectItem(root, "sens");
        if (cJSON_IsString(it) && it->valuestring[0]) {
            strncpy(sens_txt, it->valuestring, sizeof(sens_txt) - 1);
        }
        cJSON_Delete(root);
    }

    record_heartbeat(info->src_addr, rssi, node_id, node_name, has_state, state_mask,
                     has_temp, temp, has_hum, hum, has_pir, pir, has_lux, lux, has_bat, bat, sens_txt);
}

static void on_send_cb(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    if (!mac_addr) return;
    if (status == ESP_NOW_SEND_SUCCESS) {
        ESP_LOGI(TAG, "TX OK -> %02X:%02X:%02X:%02X:%02X:%02X",
                 mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
    } else {
        ESP_LOGW(TAG, "TX FAIL -> %02X:%02X:%02X:%02X:%02X:%02X (check node power & channel)",
                 mac_addr[0], mac_addr[1], mac_addr[2], mac_addr[3], mac_addr[4], mac_addr[5]);
    }
}

esp_err_t espnow_bridge_init(void)
{
    if (s_ready) return ESP_OK;
    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
    }

    esp_err_t err = esp_now_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_now_init failed: %s", esp_err_to_name(err));
        return err;
    }

    esp_now_register_send_cb(on_send_cb);
    esp_now_register_recv_cb(on_recv_cb);
    ensure_peer(BCAST_MAC);
    s_ready = true;

    char mac_str[18] = {0};
    espnow_bridge_get_mac_str(mac_str, sizeof(mac_str));
    ESP_LOGI(TAG, "ESP-NOW ready! Hub MAC=%s Channel=%d (2-way Heartbeat + Multi-Node)",
             mac_str, espnow_bridge_get_channel());
    return ESP_OK;
}

static bool lookup_live_mac_by_node_id(int node_id, char out_mac[18])
{
    if (node_id <= 0 || !s_lock) return false;
    bool found = false;
    int64_t best_seen = -1;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < MAX_LIVE_ENTRIES; i++) {
        if (s_live[i].used && s_live[i].node_id == node_id && s_live[i].last_seen_ms > best_seen) {
            strcpy(out_mac, s_live[i].mac);
            best_seen = s_live[i].last_seen_ms;
            found = true;
        }
    }
    xSemaphoreGive(s_lock);
    return found;
}

esp_err_t espnow_bridge_send_action(const vs_action_t *a)
{
    if (!a) return ESP_ERR_INVALID_ARG;
    if (!s_ready) {
        esp_err_t init_err = espnow_bridge_init();
        if (init_err != ESP_OK) return init_err;
    }

    char resolved_mac[18] = {0};
    if (a->mac[0]) {
        strncpy(resolved_mac, a->mac, sizeof(resolved_mac) - 1);
    } else if (a->node_id > 0) {
        config_store_resolve_node(a->node_id, resolved_mac, sizeof(resolved_mac), NULL, 0);
        if (!resolved_mac[0]) {
            lookup_live_mac_by_node_id(a->node_id, resolved_mac);
        }
    }

    uint8_t dest[6];
    if (!espnow_bridge_parse_mac(resolved_mac, dest)) {
        ESP_LOGW(TAG, "Invalid ESP-NOW MAC: '%s'", resolved_mac);
        return ESP_ERR_INVALID_ARG;
    }

    int val = a->value;
    if (a->op == ESPNOW_OP_OFF) val = 0;
    else if (a->op == ESPNOW_OP_ON) val = 1;
    else if (a->op == ESPNOW_OP_TOGGLE) val = 2;
    else if (a->op == ESPNOW_OP_SERVO) val = a->angle;

    char payload[160];
    int plen = snprintf(
        payload, sizeof(payload),
        "{\"v\":1,\"id\":%d,\"op\":\"%s\",\"pin\":%d,\"val\":%d,\"dur\":%d}",
        a->node_id, op_name(a->op), a->pin, val, a->duration_ms > 0 ? a->duration_ms : 300
    );
    if (plen <= 0 || plen >= (int)sizeof(payload)) {
        return ESP_ERR_INVALID_SIZE;
    }

    xSemaphoreTake(s_lock, portMAX_DELAY);
    esp_err_t err = ensure_peer(dest);
    if (err == ESP_OK) {
        err = esp_now_send(dest, (const uint8_t *)payload, (size_t)plen);
    }
    xSemaphoreGive(s_lock);

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "ESP-NOW -> %02X:%02X:%02X:%02X:%02X:%02X (node=%d, ch=%d): %s",
                 dest[0], dest[1], dest[2], dest[3], dest[4], dest[5],
                 a->node_id, espnow_bridge_get_channel(), payload);
    } else {
        ESP_LOGW(TAG, "esp_now_send failed: %s", esp_err_to_name(err));
    }
    return err;
}

void espnow_bridge_get_mac_str(char *out, size_t len)
{
    if (!out || len < 18) return;
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(out, len, "%02X:%02X:%02X:%02X:%02X:%02X",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

int espnow_bridge_get_channel(void)
{
    uint8_t primary = 1;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&primary, &second) == ESP_OK) {
        return (int)primary;
    }
    return 1;
}

char *espnow_bridge_get_nodes_status_json_alloc(void)
{
    vs_config_t *cfg = (vs_config_t *)heap_caps_calloc(1, sizeof(vs_config_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cfg) cfg = (vs_config_t *)calloc(1, sizeof(vs_config_t));
    if (!cfg) return NULL;
    config_store_get(cfg);

    int64_t now_ms = esp_timer_get_time() / 1000LL;
    char hub_mac[18] = {0};
    espnow_bridge_get_mac_str(hub_mac, sizeof(hub_mac));

    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "hub_mac", hub_mac);
    cJSON_AddNumberToObject(root, "channel", espnow_bridge_get_channel());

    bool matched_live[MAX_LIVE_ENTRIES] = {0};
    cJSON *nodes_arr = cJSON_AddArrayToObject(root, "nodes");

    if (s_lock) xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < cfg->node_count; i++) {
        const vs_node_t *nd = &cfg->nodes[i];
        int live_idx = -1;
        for (int j = 0; j < MAX_LIVE_ENTRIES; j++) {
            if (!s_live[j].used) continue;
            bool mac_match = nd->mac[0] && strcasecmp(s_live[j].mac, nd->mac) == 0;
            bool id_match = (!nd->mac[0]) && s_live[j].node_id == nd->id;
            if (mac_match || id_match) {
                live_idx = j;
                matched_live[j] = true;
                break;
            }
        }
        bool online = false;
        int rssi = 0;
        int last_seen_s = -1;
        const char *live_mac = nd->mac;
        if (live_idx >= 0) {
            int64_t age_ms = now_ms - s_live[live_idx].last_seen_ms;
            online = (age_ms >= 0 && age_ms < NODE_ONLINE_TTL_MS);
            rssi = s_live[live_idx].rssi;
            last_seen_s = (int)(age_ms / 1000LL);
            if (!live_mac[0]) live_mac = s_live[live_idx].mac;
        }

        cJSON *o = cJSON_CreateObject();
        cJSON_AddNumberToObject(o, "id", nd->id);
        cJSON_AddStringToObject(o, "name", nd->name);
        cJSON_AddStringToObject(o, "mac", nd->mac);
        cJSON_AddStringToObject(o, "live_mac", live_mac);
        cJSON_AddNumberToObject(o, "default_pin", nd->default_pin);
        cJSON_AddBoolToObject(o, "active_low", nd->active_low);
        cJSON_AddBoolToObject(o, "online", online);
        cJSON_AddNumberToObject(o, "rssi", rssi);
        cJSON_AddNumberToObject(o, "last_seen_s", last_seen_s);
        cJSON_AddNumberToObject(o, "state_mask", live_idx >= 0 ? (double)s_live[live_idx].state_mask : 0);
        cJSON_AddStringToObject(o, "board", nd->board[0] ? nd->board : "esp32s3");
        const char *role = nd->role[0] ? nd->role : "relay";
        cJSON_AddStringToObject(o, "role", role);
        cJSON_AddNumberToObject(o, "boot_mode", nd->boot_mode);
        cJSON_AddNumberToObject(o, "master_btn_pin", nd->master_btn_pin);
        if (live_idx >= 0) {
            const live_node_entry_t *le = &s_live[live_idx];
            if (le->has_temp || le->has_hum || le->has_pir || le->has_lux || le->has_bat || le->sens_txt[0]) {
                cJSON *so = cJSON_AddObjectToObject(o, "sensors");
                if (le->has_temp) cJSON_AddNumberToObject(so, "temp", le->temp);
                if (le->has_hum)  cJSON_AddNumberToObject(so, "hum", le->hum);
                if (le->has_pir)  cJSON_AddNumberToObject(so, "pir", le->pir);
                if (le->has_lux)  cJSON_AddNumberToObject(so, "lux", le->lux);
                if (le->has_bat)  cJSON_AddNumberToObject(so, "bat", le->bat);
                if (le->sens_txt[0]) cJSON_AddStringToObject(so, "sens", le->sens_txt);
            }
        }
        cJSON *chs = cJSON_AddArrayToObject(o, "channels");
        bool allow_zero = (strcmp(role, "sensor") == 0 || strcmp(role, "remote") == 0);
        int cc = nd->channel_count;
        if (cc <= 0 && !allow_zero) cc = 1;
        if (cc > VS_MAX_NODE_CHANNELS) cc = VS_MAX_NODE_CHANNELS;
        for (int k = 0; k < cc; k++) {
            cJSON *co = cJSON_CreateObject();
            cJSON_AddNumberToObject(co, "pin", nd->channel_count > 0 ? nd->channels[k].pin : nd->default_pin);
            cJSON_AddNumberToObject(co, "btn_pin", nd->channel_count > 0 ? nd->channels[k].btn_pin : -1);
            cJSON_AddNumberToObject(co, "timer_s", nd->channel_count > 0 ? nd->channels[k].timer_s : 0);
            cJSON_AddStringToObject(co, "label", (nd->channel_count > 0 && nd->channels[k].label[0]) ? nd->channels[k].label : "Relay 1");
            cJSON_AddItemToArray(chs, co);
        }
        cJSON_AddItemToArray(nodes_arr, o);
    }

    cJSON *disc_arr = cJSON_AddArrayToObject(root, "discovered");
    for (int j = 0; j < MAX_LIVE_ENTRIES; j++) {
        if (!s_live[j].used || matched_live[j]) continue;
        int64_t age_ms = now_ms - s_live[j].last_seen_ms;
        if (age_ms < 0 || age_ms > 120000LL) continue;
        cJSON *d = cJSON_CreateObject();
        cJSON_AddNumberToObject(d, "id", s_live[j].node_id);
        cJSON_AddStringToObject(d, "name", s_live[j].name);
        cJSON_AddStringToObject(d, "mac", s_live[j].mac);
        cJSON_AddNumberToObject(d, "rssi", s_live[j].rssi);
        cJSON_AddNumberToObject(d, "last_seen_s", (int)(age_ms / 1000LL));
        cJSON_AddBoolToObject(d, "online", age_ms < NODE_ONLINE_TTL_MS);
        cJSON_AddItemToArray(disc_arr, d);
    }
    if (s_lock) xSemaphoreGive(s_lock);

    free(cfg);
    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

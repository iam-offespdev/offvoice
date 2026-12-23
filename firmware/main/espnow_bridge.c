#include "espnow_bridge.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static const char *TAG = "ESPNOW_BR";
static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

#define MAX_UNICAST_PEERS 19

static bool s_ready = false;
static SemaphoreHandle_t s_lock = NULL;
static uint8_t s_unicast_ring[MAX_UNICAST_PEERS][6];
static int s_unicast_count = 0;
static int s_unicast_next = 0;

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
        // Reject trailing garbage
        if (strlen(mac_str) != 17) return false;
        for (int i = 0; i < 6; i++) out_mac[i] = (uint8_t)b[i];
        return true;
    }
    return false;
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

    // Evict oldest unicast peer if table is full (supports unlimited nodes across 80 commands!)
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
    peer.channel = 0; // Follow current active Wi-Fi channel (AP ch 1 or STA router ch)
    peer.ifidx = active_espnow_ifidx();
    peer.encrypt = false;

    esp_err_t err = esp_now_add_peer(&peer);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "esp_now_add_peer failed: %s", esp_err_to_name(err));
    }
    return err;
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
    ensure_peer(BCAST_MAC);
    s_ready = true;

    char mac_str[18] = {0};
    espnow_bridge_get_mac_str(mac_str, sizeof(mac_str));
    ESP_LOGI(TAG, "ESP-NOW ready! MAC=%s Channel=%d (Broadcast + Multi-Node)",
             mac_str, espnow_bridge_get_channel());
    return ESP_OK;
}

esp_err_t espnow_bridge_send_action(const vs_action_t *a)
{
    if (!a) return ESP_ERR_INVALID_ARG;
    if (!s_ready) {
        esp_err_t init_err = espnow_bridge_init();
        if (init_err != ESP_OK) return init_err;
    }

    uint8_t dest[6];
    if (!espnow_bridge_parse_mac(a->mac, dest)) {
        ESP_LOGW(TAG, "Invalid ESP-NOW MAC: '%s'", a->mac);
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
        "{\"v\":1,\"op\":\"%s\",\"pin\":%d,\"val\":%d,\"dur\":%d}",
        op_name(a->op), a->pin, val, a->duration_ms > 0 ? a->duration_ms : 300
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
        ESP_LOGI(TAG, "ESP-NOW -> %02X:%02X:%02X:%02X:%02X:%02X (ch=%d): %s",
                 dest[0], dest[1], dest[2], dest[3], dest[4], dest[5],
                 espnow_bridge_get_channel(), payload);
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

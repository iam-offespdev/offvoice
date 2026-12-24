#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "driver/gpio.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "OV_NODE_C3";

#define NODE_ID        CONFIG_OV_NODE_ID
#define NODE_NAME      CONFIG_OV_NODE_NAME
#define DEFAULT_CH     CONFIG_OV_DEFAULT_CHANNEL
#define HEARTBEAT_MS   CONFIG_OV_HEARTBEAT_MS
#define CH_COUNT       CONFIG_OV_CH_COUNT

static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
static uint8_t s_hub_sta_mac[6] = {0};
static uint8_t s_hub_ap_mac[6]  = {0};
static volatile bool s_ch_found = false;
static volatile int s_active_ch = DEFAULT_CH;

typedef struct {
    int pin;
    const char *label;
    bool state;
    esp_timer_handle_t pulse_timer;
} relay_ch_t;

#if CH_COUNT > 0
static relay_ch_t s_ch[CH_COUNT] = {
    { .pin = CONFIG_OV_CH1_PIN, .label = CONFIG_OV_CH1_LABEL, .state = false, .pulse_timer = NULL },
#if CH_COUNT >= 2
    { .pin = CONFIG_OV_CH2_PIN, .label = CONFIG_OV_CH2_LABEL, .state = false, .pulse_timer = NULL },
#endif
#if CH_COUNT >= 3
    { .pin = CONFIG_OV_CH3_PIN, .label = CONFIG_OV_CH3_LABEL, .state = false, .pulse_timer = NULL },
#endif
#if CH_COUNT >= 4
    { .pin = CONFIG_OV_CH4_PIN, .label = CONFIG_OV_CH4_LABEL, .state = false, .pulse_timer = NULL },
#endif
};
#endif

static bool parse_mac(const char *str, uint8_t out[6])
{
    unsigned int b[6] = {0};
    if (!str || sscanf(str, "%2x:%2x:%2x:%2x:%2x:%2x",
                       &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
        return false;
    }
    for (int i = 0; i < 6; i++) out[i] = (uint8_t)b[i];
    return true;
}

static bool is_trusted_hub(const uint8_t *mac)
{
    if (!mac) return false;
    return (memcmp(mac, s_hub_sta_mac, 6) == 0) || (memcmp(mac, s_hub_ap_mac, 6) == 0);
}

static inline int relay_level(bool on)
{
#ifdef CONFIG_OV_ACTIVE_LOW
    return on ? 0 : 1;
#else
    return on ? 1 : 0;
#endif
}

static uint32_t get_state_mask(void)
{
    uint32_t m = 0;
#if CH_COUNT > 0
    for (int i = 0; i < CH_COUNT; i++) {
        if (s_ch[i].state) m |= (1UL << i);
    }
#endif
    return m;
}

#if CH_COUNT > 0
static void write_relay(relay_ch_t *ch, bool on)
{
    ch->state = on;
    gpio_set_level((gpio_num_t)ch->pin, relay_level(on));
    ESP_LOGI(TAG, "%s (GPIO %d) -> %s [level=%d]", ch->label, ch->pin, on ? "ON" : "OFF", relay_level(on));
}

static relay_ch_t *find_ch_by_pin(int pin)
{
    for (int i = 0; i < CH_COUNT; i++) {
        if (s_ch[i].pin == pin) return &s_ch[i];
    }
    return NULL;
}
#endif

static void send_heartbeat(void)
{
    char msg[128];
    int n = snprintf(msg, sizeof(msg),
                     "{\"v\":1,\"hb\":1,\"id\":%d,\"name\":\"%s\",\"st\":%lu}",
                     NODE_ID, NODE_NAME, (unsigned long)get_state_mask());
    if (n > 0 && n < (int)sizeof(msg)) {
        esp_err_t err = esp_now_send(BCAST_MAC, (const uint8_t *)msg, (size_t)n);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "HB send failed: %s", esp_err_to_name(err));
        }
    }
}

#if CH_COUNT > 0
static void pulse_timer_cb(void *arg)
{
    relay_ch_t *ch = (relay_ch_t *)arg;
    if (ch) {
        write_relay(ch, false);
        send_heartbeat();
    }
}
#endif

static void handle_cmd_json(const char *json)
{
    cJSON *doc = cJSON_Parse(json);
    if (!doc) return;

    // FIX #4: Handle Hub channel discovery reply
    cJSON *cack = cJSON_GetObjectItem(doc, "ch_ack");
    if (cJSON_IsNumber(cack) && cack->valueint == 1) {
        cJSON *ch_it = cJSON_GetObjectItem(doc, "ch");
        if (cJSON_IsNumber(ch_it) && ch_it->valueint >= 1 && ch_it->valueint <= 13) {
            s_active_ch = ch_it->valueint;
            s_ch_found = true;
            ESP_LOGI(TAG, "Hub channel discovered: CH %d", s_active_ch);
        }
        cJSON_Delete(doc);
        return;
    }

    cJSON *id_it = cJSON_GetObjectItem(doc, "id");
    int id = cJSON_IsNumber(id_it) ? id_it->valueint : 0;
    if (id != 0 && id != NODE_ID) {
        cJSON_Delete(doc);
        return;
    }

    // FIX #1: Require explicit string "op" — never default to "on"
    cJSON *op_it = cJSON_GetObjectItem(doc, "op");
    if (!cJSON_IsString(op_it) || !op_it->valuestring || !op_it->valuestring[0]) {
        ESP_LOGW(TAG, "Ignored command: missing or invalid 'op' field");
        cJSON_Delete(doc);
        return;
    }
    const char *op = op_it->valuestring;

#if CH_COUNT > 0
    cJSON *pin_it = cJSON_GetObjectItem(doc, "pin");
    int pin = cJSON_IsNumber(pin_it) ? pin_it->valueint : s_ch[0].pin;

    cJSON *dur_it = cJSON_GetObjectItem(doc, "dur");
    int dur = cJSON_IsNumber(dur_it) ? dur_it->valueint : 300;
    if (dur < 20) dur = 20;
    if (dur > 10000) dur = 10000;

    relay_ch_t *ch = find_ch_by_pin(pin);
    if (!ch) {
        ESP_LOGW(TAG, "Ignored command for unconfigured pin %d", pin);
        cJSON_Delete(doc);
        return;
    }

    if (strcmp(op, "on") == 0) {
        if (ch->pulse_timer) esp_timer_stop(ch->pulse_timer);
        write_relay(ch, true);
    } else if (strcmp(op, "off") == 0) {
        if (ch->pulse_timer) esp_timer_stop(ch->pulse_timer);
        write_relay(ch, false);
    } else if (strcmp(op, "toggle") == 0) {
        if (ch->pulse_timer) esp_timer_stop(ch->pulse_timer);
        write_relay(ch, !ch->state);
    } else if (strcmp(op, "pulse") == 0) {
        if (!ch->pulse_timer) {
            esp_timer_create_args_t args = {
                .callback = &pulse_timer_cb,
                .arg = ch,
                .name = "ov_pulse",
            };
            esp_timer_create(&args, &ch->pulse_timer);
        }
        esp_timer_stop(ch->pulse_timer);
        write_relay(ch, true);
        esp_timer_start_once(ch->pulse_timer, (uint64_t)dur * 1000ULL);
    } else {
        ESP_LOGW(TAG, "Unsupported op '%s' on pin %d", op, pin);
    }
#else
    ESP_LOGI(TAG, "0-output node received op='%s' (ignored)", op);
#endif

    cJSON_Delete(doc);
    send_heartbeat();
}

static void on_espnow_send(const uint8_t *mac_addr, esp_now_send_status_t status)
{
    (void)mac_addr;
    if (status != ESP_NOW_SEND_SUCCESS) {
        ESP_LOGW(TAG, "ESP-NOW TX FAIL");
    }
}

static void on_espnow_recv(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    // FIX #1: Accept packets ONLY from trusted Hub STA/AP MACs
    if (!info || !is_trusted_hub(info->src_addr)) {
        if (info && info->src_addr) {
            ESP_LOGW(TAG, "Dropped untrusted ESP-NOW src %02X:%02X:%02X:%02X:%02X:%02X",
                     info->src_addr[0], info->src_addr[1], info->src_addr[2],
                     info->src_addr[3], info->src_addr[4], info->src_addr[5]);
        }
        return;
    }
    if (!data || len <= 0 || len >= 240) return;
    char buf[241];
    memcpy(buf, data, (size_t)len);
    buf[len] = '\0';
    ESP_LOGI(TAG, "RX: %s", buf);
    handle_cmd_json(buf);
}

static void discover_hub_channel(void)
{
#ifdef CONFIG_OV_AUTO_CH_SCAN
    char req[64];
    int n = snprintf(req, sizeof(req), "{\"v\":1,\"ch_req\":1,\"id\":%d}", NODE_ID);
    s_ch_found = false;
    ESP_LOGI(TAG, "Scanning channels 1-13 for Hub...");
    for (int ch = 1; ch <= 13 && !s_ch_found; ch++) {
        esp_wifi_set_channel((uint8_t)ch, WIFI_SECOND_CHAN_NONE);
        if (n > 0 && n < (int)sizeof(req)) {
            esp_now_send(BCAST_MAC, (const uint8_t *)req, (size_t)n);
        }
        for (int wait = 0; wait < 12 && !s_ch_found; wait++) {
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
    if (s_ch_found) {
        esp_wifi_set_channel((uint8_t)s_active_ch, WIFI_SECOND_CHAN_NONE);
        ESP_LOGI(TAG, "Locked to Hub channel %d", s_active_ch);
    } else {
        s_active_ch = DEFAULT_CH;
        esp_wifi_set_channel((uint8_t)s_active_ch, WIFI_SECOND_CHAN_NONE);
        ESP_LOGW(TAG, "Hub not found during scan; using fallback CH %d", s_active_ch);
    }
#else
    s_active_ch = DEFAULT_CH;
    esp_wifi_set_channel((uint8_t)s_active_ch, WIFI_SECOND_CHAN_NONE);
#endif
}

static void init_relays(void)
{
#if CH_COUNT > 0
    for (int i = 0; i < CH_COUNT; i++) {
        gpio_reset_pin((gpio_num_t)s_ch[i].pin);
        gpio_set_level((gpio_num_t)s_ch[i].pin, relay_level(false));
        gpio_config_t io = {
            .pin_bit_mask = 1ULL << s_ch[i].pin,
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&io);
        gpio_set_level((gpio_num_t)s_ch[i].pin, relay_level(false));
        s_ch[i].state = false;
    }
#endif
    ESP_LOGI(TAG, "Outputs ready: count=%d", CH_COUNT);
}

static void init_espnow(void)
{
    parse_mac(CONFIG_OV_HUB_STA_MAC, s_hub_sta_mac);
    parse_mac(CONFIG_OV_HUB_AP_MAC, s_hub_ap_mac);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel((uint8_t)DEFAULT_CH, WIFI_SECOND_CHAN_NONE));
#ifdef CONFIG_OV_TX_POWER_FIX
    ESP_ERROR_CHECK(esp_wifi_set_max_tx_power(34)); // 8.5 dBm fix for ESP32-C3 SuperMini
#endif

    uint8_t my_mac[6] = {0};
    esp_read_mac(my_mac, ESP_MAC_WIFI_STA);
    ESP_LOGI(TAG, "Node MAC=%02X:%02X:%02X:%02X:%02X:%02X | Hub STA=%s AP=%s",
             my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5],
             CONFIG_OV_HUB_STA_MAC, CONFIG_OV_HUB_AP_MAC);

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_espnow_send));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_espnow_recv));

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, BCAST_MAC, 6);
    peer.channel = 0; // Follow active radio channel during discovery & runtime
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));

    discover_hub_channel();
    send_heartbeat();
}

void app_main(void)
{
    init_relays();

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    init_espnow();

#if CH_COUNT > 0 && CONFIG_OV_BOOT_BLINKS > 0
    for (int k = 0; k < CONFIG_OV_BOOT_BLINKS; k++) {
        gpio_set_level((gpio_num_t)s_ch[0].pin, relay_level(true));
        vTaskDelay(pdMS_TO_TICKS(110));
        gpio_set_level((gpio_num_t)s_ch[0].pin, relay_level(false));
        vTaskDelay(pdMS_TO_TICKS(110));
    }
#endif
    ESP_LOGI(TAG, "=== OffVoice Node Ready (ID=%d '%s', CH=%d, Outputs=%d) ===",
             NODE_ID, NODE_NAME, s_active_ch, CH_COUNT);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
        send_heartbeat();
    }
}

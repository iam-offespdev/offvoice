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

static const char *TAG = "OV_NODE_C3";

// === OffVoice Hub & Node Configuration (Node #2: Onboard Blue LED) ===
#define NODE_ID          2
#define NODE_NAME        "Room 2"
#define ESPNOW_CHANNEL   1
#define RELAY_ACTIVE_LOW 1       // ESP32-C3 Mini onboard blue LED (GPIO 8): LOW = ON, HIGH = OFF
#define HEARTBEAT_MS     10000

// Broadcast heartbeat works in ALL Hub Wi-Fi modes (SoftAP MAC :C9, STA MAC :C8, AP+STA)
static const uint8_t BCAST_MAC[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct {
    int pin;
    const char *label;
    bool state;
    esp_timer_handle_t pulse_timer;
} relay_ch_t;

static relay_ch_t s_ch[1] = {
    { .pin = 8, .label = "Onboard LED", .state = false, .pulse_timer = NULL },
};
#define CH_COUNT 1

static inline int relay_level(bool on)
{
#if RELAY_ACTIVE_LOW
    return on ? 0 : 1;
#else
    return on ? 1 : 0;
#endif
}

static uint32_t get_state_mask(void)
{
    uint32_t m = 0;
    for (int i = 0; i < CH_COUNT; i++) {
        if (s_ch[i].state) m |= (1UL << i);
    }
    return m;
}

static void write_relay(relay_ch_t *ch, bool on)
{
    ch->state = on;
    gpio_set_level((gpio_num_t)ch->pin, relay_level(on));
    ESP_LOGI(TAG, "%s (GPIO %d) -> %s [level=%d]", ch->label, ch->pin, on ? "ON" : "OFF", relay_level(on));
}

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

static void pulse_timer_cb(void *arg)
{
    relay_ch_t *ch = (relay_ch_t *)arg;
    if (ch) {
        write_relay(ch, false);
        send_heartbeat();
    }
}

static relay_ch_t *find_ch_by_pin(int pin)
{
    for (int i = 0; i < CH_COUNT; i++) {
        if (s_ch[i].pin == pin) return &s_ch[i];
    }
    return NULL;
}

static void handle_cmd_json(const char *json)
{
    cJSON *doc = cJSON_Parse(json);
    if (!doc) return;

    cJSON *id_it = cJSON_GetObjectItem(doc, "id");
    int id = cJSON_IsNumber(id_it) ? id_it->valueint : 0;
    if (id != 0 && id != NODE_ID) {
        cJSON_Delete(doc);
        return;
    }

    cJSON *op_it = cJSON_GetObjectItem(doc, "op");
    const char *op = cJSON_IsString(op_it) ? op_it->valuestring : "on";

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
    (void)info;
    if (!data || len <= 0 || len >= 240) return;
    char buf[241];
    memcpy(buf, data, (size_t)len);
    buf[len] = '\0';
    ESP_LOGI(TAG, "RX: %s", buf);
    handle_cmd_json(buf);
}

static void init_relays(void)
{
    // Pre-load OFF level (HIGH for Active-LOW blue relay) BEFORE enabling output to stop boot click!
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
    ESP_LOGI(TAG, "Onboard LED ready (ACTIVE-LOW): CH1=%s(G%d) -> OFF",
             s_ch[0].label, s_ch[0].pin);
}

static void init_espnow(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    wifi_init_config_t wcfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wcfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_channel(ESPNOW_CHANNEL, WIFI_SECOND_CHAN_NONE));

    uint8_t my_mac[6] = {0};
    esp_read_mac(my_mac, ESP_MAC_WIFI_STA);
    ESP_LOGI(TAG, "Node MAC=%02X:%02X:%02X:%02X:%02X:%02X | HB=Broadcast | CH=%d",
             my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5],
             ESPNOW_CHANNEL);

    ESP_ERROR_CHECK(esp_now_init());
    ESP_ERROR_CHECK(esp_now_register_send_cb(on_espnow_send));
    ESP_ERROR_CHECK(esp_now_register_recv_cb(on_espnow_recv));

    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, BCAST_MAC, 6);
    peer.channel = ESPNOW_CHANNEL;
    peer.ifidx = WIFI_IF_STA;
    peer.encrypt = false;
    ESP_ERROR_CHECK(esp_now_add_peer(&peer));

    send_heartbeat();
}

void app_main(void)
{
    init_relays(); // Immediately safe-OFF before anything else!

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    init_espnow();
    // 2 quick visual blinks on onboard LED to confirm alive!
    for (int k = 0; k < 2; k++) {
        gpio_set_level((gpio_num_t)s_ch[0].pin, relay_level(true));
        vTaskDelay(pdMS_TO_TICKS(110));
        gpio_set_level((gpio_num_t)s_ch[0].pin, relay_level(false));
        vTaskDelay(pdMS_TO_TICKS(110));
    }
    ESP_LOGI(TAG, "=== OffVoice ESP32-C3 Node #2 Onboard LED Ready (ID=%d '%s', GPIO 8) ===", NODE_ID, NODE_NAME);

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
        send_heartbeat();
    }
}

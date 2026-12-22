#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "esp_timer.h"
#include "esp_ota_ops.h"
#include "esp_log.h"

#include "config_store.h"
#include "action_engine.h"
#include "wled_fx.h"
#include "sr_engine.h"
#include "web_server.h"
#include "serial_bridge.h"

static const char *TAG = "VOICE_STUDIO";

static char s_ap_ip[24] = "192.168.4.1";
static char s_sta_ip[24] = "";
static char s_ap_ssid[36] = "VoiceStudio-S3";
static volatile int s_ap_clients = 0;
static volatile int s_sta_retries = 0;
static esp_timer_handle_t s_sta_retry_timer = NULL;

static void schedule_sta_retry(uint64_t delay_ms)
{
    if (!s_sta_retry_timer) return;
    esp_timer_stop(s_sta_retry_timer);
    esp_timer_start_once(s_sta_retry_timer, delay_ms * 1000ULL);
}

static void sta_retry_timer_cb(void *arg)
{
    (void)arg;
    // Never interrupt active SoftAP clients with 2.4GHz off-channel STA scans
    if (s_ap_clients > 0 && s_sta_retries >= 2) {
        schedule_sta_retry(60000);
        return;
    }
    ESP_LOGI(TAG, "Retrying STA connection (attempt %d)...", s_sta_retries + 1);
    esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STACONNECTED) {
        s_ap_clients++;
        if (s_sta_retries >= 2 && s_sta_retry_timer) {
            esp_timer_stop(s_sta_retry_timer);
        }
        ESP_LOGI(TAG, "SoftAP client connected (count=%d)", s_ap_clients);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STADISCONNECTED) {
        if (s_ap_clients > 0) s_ap_clients--;
        ESP_LOGI(TAG, "SoftAP client disconnected (count=%d)", s_ap_clients);
        if (s_ap_clients == 0 && s_sta_ip[0] == '\0' && s_sta_retries >= 2) {
            schedule_sta_retry(5000);
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        s_sta_retries = 0;
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_sta_ip[0] = '\0';
        sr_engine_set_network_info(s_ap_ip, s_sta_ip, s_ap_ssid);
        s_sta_retries++;
        if (s_ap_clients > 0 && s_sta_retries >= 2) {
            ESP_LOGW(TAG, "STA disconnected; pausing scans while SoftAP client is connected");
            schedule_sta_retry(60000);
        } else {
            uint64_t delay_ms = (s_sta_retries == 1) ? 5000
                                : (s_sta_retries == 2) ? 15000
                                : (s_sta_retries == 3) ? 30000
                                : 60000;
            ESP_LOGW(TAG, "STA disconnected (attempt %d), next retry in %llus",
                     s_sta_retries, (unsigned long long)(delay_ms / 1000));
            schedule_sta_retry(delay_ms);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)data;
        s_sta_retries = 0;
        if (s_sta_retry_timer) esp_timer_stop(s_sta_retry_timer);
        snprintf(s_sta_ip, sizeof(s_sta_ip), IPSTR, IP2STR(&event->ip_info.ip));
        ESP_LOGI(TAG, "STA Connected! Web UI: http://%s", s_sta_ip);
        sr_engine_set_network_info(s_ap_ip, s_sta_ip, s_ap_ssid);
    }
}

static void wifi_init_apsta(const vs_config_t *cfg)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_ap();
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL));

    strncpy(s_ap_ssid, cfg->ap_ssid, sizeof(s_ap_ssid) - 1);

    wifi_config_t ap_cfg = {0};
    strncpy((char *)ap_cfg.ap.ssid, cfg->ap_ssid, sizeof(ap_cfg.ap.ssid) - 1);
    ap_cfg.ap.ssid_len = strlen(cfg->ap_ssid);
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.max_connection = 4;
    if (strlen(cfg->ap_pass) >= 8) {
        strncpy((char *)ap_cfg.ap.password, cfg->ap_pass, sizeof(ap_cfg.ap.password) - 1);
        ap_cfg.ap.authmode = WIFI_AUTH_WPA_WPA2_PSK;
    } else {
        ap_cfg.ap.authmode = WIFI_AUTH_OPEN;
    }

    if (cfg->sta_ssid[0] != '\0') {
        wifi_config_t sta_cfg = {0};
        strncpy((char *)sta_cfg.sta.ssid, cfg->sta_ssid, sizeof(sta_cfg.sta.ssid) - 1);
        strncpy((char *)sta_cfg.sta.password, cfg->sta_pass, sizeof(sta_cfg.sta.password) - 1);
        sta_cfg.sta.threshold.authmode = WIFI_AUTH_OPEN;

        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    } else {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    }

    if (!s_sta_retry_timer) {
        const esp_timer_create_args_t retry_args = {
            .callback = &sta_retry_timer_cb,
            .name = "vs_sta_retry",
        };
        ESP_ERROR_CHECK(esp_timer_create(&retry_args, &s_sta_retry_timer));
    }

    ESP_ERROR_CHECK(esp_wifi_start());
    // Disable Wi-Fi modem sleep to prevent 100-1000ms DTIM latency spikes on SoftAP
    esp_err_t ps_err = esp_wifi_set_ps(WIFI_PS_NONE);
    if (ps_err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_ps(WIFI_PS_NONE) returned %s", esp_err_to_name(ps_err));
    }
    sr_engine_set_network_info(s_ap_ip, s_sta_ip, s_ap_ssid);
    ESP_LOGI(TAG, "SoftAP ready: SSID='%s' PASS='%s' -> http://%s",
             cfg->ap_ssid, strlen(cfg->ap_pass) >= 8 ? cfg->ap_pass : "(open)", s_ap_ip);
}

static void on_sr_event(const char *kind, const char *text, int cmd_id, float prob)
{
    serial_bridge_emit_event(kind, text, cmd_id, prob);
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP Voice Studio v1.0.0 starting ===");

    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(config_store_init());
    ESP_ERROR_CHECK(action_engine_init());

    vs_config_t *cfg = (vs_config_t *)calloc(1, sizeof(vs_config_t));
    ESP_ERROR_CHECK(cfg ? ESP_OK : ESP_ERR_NO_MEM);
    config_store_get(cfg);

    wled_fx_state_t led_init = {
        .power = false,
        .pin = cfg->led_pin,
        .num_leds = cfg->led_count,
        .brightness = (uint8_t)cfg->led_brightness,
        .effect = (uint8_t)cfg->led_effect,
        .speed = (uint8_t)cfg->led_speed,
        .intensity = (uint8_t)cfg->led_intensity,
        .r = (uint8_t)cfg->led_r,
        .g = (uint8_t)cfg->led_g,
        .b = (uint8_t)cfg->led_b,
        .r2 = 0,
        .g2 = 100,
        .b2 = 255,
        .music_sync = cfg->led_music_sync,
        .music_gain = cfg->led_music_gain,
    };
    ESP_ERROR_CHECK(wled_fx_init(&led_init));

    wifi_init_apsta(cfg);
    free(cfg);
    ESP_ERROR_CHECK(web_server_start());
    serial_bridge_start();

    ESP_ERROR_CHECK(sr_engine_start(on_sr_event));

    // Confirm OTA firmware boot so bootloader cancels automatic rollback
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (running) {
        esp_ota_img_states_t ota_state;
        if (esp_ota_get_state_partition(running, &ota_state) == ESP_OK &&
            ota_state == ESP_OTA_IMG_PENDING_VERIFY) {
            if (esp_ota_mark_app_valid_cancel_rollback() == ESP_OK) {
                ESP_LOGI(TAG, "OTA image verified & marked valid (%s)", running->label);
            }
        }
    }

    ESP_LOGI(TAG, "=== Voice Studio ready! Say 'Hi ESP' ===");
}

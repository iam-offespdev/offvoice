#include "serial_bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_system.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "cJSON.h"

#include "config_store.h"
#include "action_engine.h"
#include "espnow_bridge.h"
#include "wled_fx.h"
#include "speaker_id.h"
#include "sr_engine.h"
#include "mic_i2s.h"

static const char *TAG = "SERIAL_BR";
#define SERIAL_PREFIX "@@VS@@"
#define RX_BUF_SIZE   24576
#define USB_DRV_RX    4096

static bool s_usb_jtag_ready = false;

static void usb_write_all(const char *data, size_t len)
{
    size_t sent = 0;
    int zero_retries = 0;
    while (sent < len) {
        size_t chunk = len - sent;
        if (chunk > 512) chunk = 512;
        int w = usb_serial_jtag_write_bytes(data + sent, chunk, pdMS_TO_TICKS(150));
        if (w > 0) {
            sent += (size_t)w;
            zero_retries = 0;
        } else {
            zero_retries++;
            if (zero_retries >= 5) break;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }
}

static void send_json_line(const char *json_str)
{
    if (!json_str) return;
    if (s_usb_jtag_ready) {
        usb_write_all(SERIAL_PREFIX, strlen(SERIAL_PREFIX));
        usb_write_all(json_str, strlen(json_str));
        usb_write_all("\n", 1);
    } else {
        printf("%s%s\n", SERIAL_PREFIX, json_str);
        fflush(stdout);
    }
}

static void send_typed_data_json(const char *type, const char *data_json)
{
    if (!type || !data_json) return;
    char head[64];
    int hlen = snprintf(head, sizeof(head), "{\"type\":\"%s\",\"data\":", type);
    if (hlen <= 0) return;
    if (s_usb_jtag_ready) {
        usb_write_all(SERIAL_PREFIX, strlen(SERIAL_PREFIX));
        usb_write_all(head, (size_t)hlen);
        usb_write_all(data_json, strlen(data_json));
        usb_write_all("}\n", 2);
    } else {
        printf("%s%s%s}\n", SERIAL_PREFIX, head, data_json);
        fflush(stdout);
    }
}

void serial_bridge_emit_event(const char *kind, const char *text, int cmd_id, float prob)
{
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "type", "event");
    cJSON_AddStringToObject(obj, "kind", kind ? kind : "info");
    cJSON_AddStringToObject(obj, "text", text ? text : "");
    cJSON_AddNumberToObject(obj, "cmd_id", cmd_id);
    cJSON_AddNumberToObject(obj, "prob", prob);
    char *s = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (s) {
        send_json_line(s);
        free(s);
    }
}

static void handle_line(const char *line)
{
    cJSON *root = cJSON_Parse(line);
    if (!root) return;

    cJSON *cmd_item = cJSON_GetObjectItem(root, "cmd");
    if (!cJSON_IsString(cmd_item)) {
        cJSON_Delete(root);
        return;
    }
    const char *cmd = cmd_item->valuestring;

    if (strcmp(cmd, "ping") == 0) {
        send_json_line("{\"type\":\"pong\",\"fw\":\"1.0.0\"}");
    } else if (strcmp(cmd, "get_status") == 0) {
        char *st = sr_engine_get_status_json_alloc();
        if (st) {
            send_typed_data_json("status", st);
            free(st);
        }
    } else if (strcmp(cmd, "get_config") == 0) {
        char *cfg_s = config_store_get_json_alloc();
        if (cfg_s) {
            send_typed_data_json("config", cfg_s);
            free(cfg_s);
        }
    } else if (strcmp(cmd, "set_config") == 0) {
        cJSON *data = cJSON_GetObjectItem(root, "data");
        char *data_s = data ? cJSON_PrintUnformatted(data) : NULL;
        bool reboot = false;
        char err_buf[128] = {0};
        esp_err_t err = data_s ? config_store_save_from_json_str(data_s, &reboot, err_buf, sizeof(err_buf)) : ESP_ERR_INVALID_ARG;
        free(data_s);

        cJSON *resp = cJSON_CreateObject();
        cJSON_AddStringToObject(resp, "type", "config_saved");
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        cJSON_AddBoolToObject(resp, "reboot_required", reboot);
        if (err != ESP_OK) {
            cJSON_AddStringToObject(resp, "error", err_buf[0] ? err_buf : esp_err_to_name(err));
        } else {
            sr_engine_request_reload();
        }
        char *out = cJSON_PrintUnformatted(resp);
        cJSON_Delete(resp);
        if (out) { send_json_line(out); free(out); }
    } else if (strcmp(cmd, "test_action") == 0) {
        cJSON *act = cJSON_GetObjectItem(root, "action");
        char *act_s = act ? cJSON_PrintUnformatted(act) : NULL;
        char err_buf[128] = {0};
        esp_err_t err = act_s ? action_engine_test_json(act_s, err_buf, sizeof(err_buf)) : ESP_ERR_INVALID_ARG;
        free(act_s);

        cJSON *resp = cJSON_CreateObject();
        cJSON_AddStringToObject(resp, "type", "test_result");
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", err_buf);
        char *out = cJSON_PrintUnformatted(resp);
        cJSON_Delete(resp);
        if (out) { send_json_line(out); free(out); }
    } else if (strcmp(cmd, "reset_config") == 0) {
        esp_err_t err = config_store_reset();
        if (err == ESP_OK) sr_engine_request_reload();
        send_json_line(err == ESP_OK ? "{\"type\":\"reset_ok\",\"ok\":true}" : "{\"type\":\"reset_ok\",\"ok\":false}");
    } else if (strcmp(cmd, "mic_test") == 0) {
        char *mt = mic_i2s_run_test_json_alloc();
        if (mt) {
            send_typed_data_json("mic_test", mt);
            free(mt);
        }
    } else if (strcmp(cmd, "get_led") == 0) {
        char *led_s = wled_fx_get_state_json_alloc();
        if (led_s) {
            send_typed_data_json("led", led_s);
            free(led_s);
        }
    } else if (strcmp(cmd, "get_nodes") == 0) {
        char *ns = espnow_bridge_get_nodes_status_json_alloc();
        if (ns) {
            send_typed_data_json("nodes", ns);
            free(ns);
        }
    } else if (strcmp(cmd, "get_speaker") == 0) {
        char *sp = speaker_id_get_status_json_alloc();
        if (sp) {
            send_typed_data_json("speaker", sp);
            free(sp);
        }
    } else if (strcmp(cmd, "set_speaker") == 0) {
        cJSON *data = cJSON_GetObjectItem(root, "data");
        char *data_s = data ? cJSON_PrintUnformatted(data) : NULL;
        char err_buf[96] = {0};
        esp_err_t err = data_s ? speaker_id_apply_json(data_s, err_buf, sizeof(err_buf)) : ESP_ERR_INVALID_ARG;
        free(data_s);
        send_json_line(err == ESP_OK ? "{\"type\":\"speaker_saved\",\"ok\":true}" : "{\"type\":\"speaker_saved\",\"ok\":false}");
    } else if (strcmp(cmd, "spk_enroll") == 0) {
        esp_err_t err = speaker_id_start_enroll();
        send_json_line(err == ESP_OK ? "{\"type\":\"speaker_enroll\",\"ok\":true,\"enrolling\":true}" : "{\"type\":\"speaker_enroll\",\"ok\":false}");
    } else if (strcmp(cmd, "spk_reset") == 0) {
        esp_err_t err = speaker_id_reset();
        send_json_line(err == ESP_OK ? "{\"type\":\"speaker_reset\",\"ok\":true}" : "{\"type\":\"speaker_reset\",\"ok\":false}");
    } else if (strcmp(cmd, "set_led") == 0) {
        cJSON *data = cJSON_GetObjectItem(root, "data");
        char *data_s = data ? cJSON_PrintUnformatted(data) : NULL;
        char err_buf[128] = {0};
        esp_err_t err = data_s ? wled_fx_apply_json(data_s, err_buf, sizeof(err_buf)) : ESP_ERR_INVALID_ARG;
        free(data_s);

        cJSON *resp = cJSON_CreateObject();
        cJSON_AddStringToObject(resp, "type", "led_saved");
        cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
        if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", err_buf);
        char *out = cJSON_PrintUnformatted(resp);
        cJSON_Delete(resp);
        if (out) { send_json_line(out); free(out); }
    } else if (strcmp(cmd, "reboot") == 0) {
        send_json_line("{\"type\":\"rebooting\"}");
        vTaskDelay(pdMS_TO_TICKS(200));
        esp_restart();
    }

    cJSON_Delete(root);
}

static void serial_rx_task(void *arg)
{
    (void)arg;
    char *line = (char *)heap_caps_malloc(RX_BUF_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!line) line = (char *)malloc(RX_BUF_SIZE);
    if (!line) {
        vTaskDelete(NULL);
        return;
    }
    size_t pos = 0;
    uint8_t ch = 0;

    while (1) {
        int n = s_usb_jtag_ready
                    ? usb_serial_jtag_read_bytes(&ch, 1, pdMS_TO_TICKS(100))
                    : uart_read_bytes(UART_NUM_0, &ch, 1, pdMS_TO_TICKS(100));
        if (n <= 0) continue;

        if (ch == '\n' || ch == '\r') {
            if (pos > 0) {
                line[pos] = '\0';
                // Only parse JSON lines starting with '{'
                if (line[0] == '{') {
                    handle_line(line);
                }
                pos = 0;
            }
        } else if (pos < RX_BUF_SIZE - 1) {
            line[pos++] = (char)ch;
        } else {
            pos = 0;
        }
    }
}

esp_err_t serial_bridge_start(void)
{
#if CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
    usb_serial_jtag_driver_config_t jtag_cfg = {
        .rx_buffer_size = USB_DRV_RX,
        .tx_buffer_size = 4096,
    };
    esp_err_t jerr = usb_serial_jtag_driver_install(&jtag_cfg);
    if (jerr == ESP_OK || jerr == ESP_ERR_INVALID_STATE) {
        usb_serial_jtag_vfs_use_driver();
        s_usb_jtag_ready = true;
        xTaskCreate(serial_rx_task, "serial_rx", 6 * 1024, NULL, 4, NULL);
        ESP_LOGI(TAG, "USB-Serial-JTAG JSON bridge ready");
        return ESP_OK;
    }
    ESP_LOGW(TAG, "USB-Serial-JTAG install failed (%s), falling back to UART0", esp_err_to_name(jerr));
#endif

    if (!uart_is_driver_installed(UART_NUM_0)) {
        esp_err_t err = uart_driver_install(UART_NUM_0, RX_BUF_SIZE, 2048, 0, NULL, 0);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "UART0 driver install failed: %s", esp_err_to_name(err));
            return err;
        }
    }
    xTaskCreate(serial_rx_task, "serial_rx", 6 * 1024, NULL, 4, NULL);
    ESP_LOGI(TAG, "UART0 JSON bridge ready");
    return ESP_OK;
}

#include "web_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"

#include "config_store.h"
#include "action_engine.h"
#include "wled_fx.h"
#include "sr_engine.h"
#include "mic_i2s.h"
#include "web_ui_html.h"

static const char *TAG = "WEB_SRV";
static httpd_handle_t s_server = NULL;

static void set_cors(httpd_req_t *req)
{
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type");
}

static esp_err_t options_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_send(req, NULL, 0);
    return ESP_OK;
}

static char *read_req_body_alloc(httpd_req_t *req, size_t max_len)
{
    if (req->content_len <= 0 || (size_t)req->content_len > max_len) {
        return NULL;
    }
    char *buf = (char *)malloc((size_t)req->content_len + 1);
    if (!buf) return NULL;
    size_t got = 0;
    while (got < (size_t)req->content_len) {
        int r = httpd_req_recv(req, buf + got, (size_t)req->content_len - got);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT) continue;
            free(buf);
            return NULL;
        }
        got += (size_t)r;
    }
    buf[got] = '\0';
    return buf;
}

static esp_err_t index_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, WEB_UI_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t status_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = sr_engine_get_status_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t events_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = sr_engine_get_events_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t get_config_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = config_store_get_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t post_config_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    char *body = read_req_body_alloc(req, 16384);
    if (!body) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid or empty request body\"}");
    }

    bool reboot = false;
    char err_buf[128] = {0};
    esp_err_t err = config_store_save_from_json_str(body, &reboot, err_buf, sizeof(err_buf));
    free(body);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
    cJSON_AddBoolToObject(resp, "reboot_required", reboot);
    if (err != ESP_OK) {
        cJSON_AddStringToObject(resp, "error", err_buf[0] ? err_buf : esp_err_to_name(err));
    } else {
        sr_engine_request_reload();
    }
    char *out = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);
    esp_err_t ret = httpd_resp_sendstr(req, out ? out : "{\"ok\":false}");
    free(out);
    return ret;
}

static esp_err_t post_test_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    char *body = read_req_body_alloc(req, 2048);
    if (!body) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid body\"}");
    }

    char err_buf[128] = {0};
    esp_err_t err = action_engine_test_json(body, err_buf, sizeof(err_buf));
    free(body);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
    if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", err_buf);
    char *out = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);
    esp_err_t ret = httpd_resp_sendstr(req, out ? out : "{\"ok\":false}");
    free(out);
    return ret;
}

static esp_err_t mic_test_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = mic_i2s_run_test_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t get_led_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = wled_fx_get_state_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t post_led_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    char *body = read_req_body_alloc(req, 2048);
    if (!body) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid body\"}");
    }

    char err_buf[128] = {0};
    esp_err_t err = wled_fx_apply_json(body, err_buf, sizeof(err_buf));
    free(body);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
    if (err != ESP_OK) cJSON_AddStringToObject(resp, "error", err_buf);
    char *out = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);
    esp_err_t ret = httpd_resp_sendstr(req, out ? out : "{\"ok\":false}");
    free(out);
    return ret;
}

static esp_err_t post_reset_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = config_store_reset();
    if (err == ESP_OK) sr_engine_request_reload();
    return httpd_resp_sendstr(req, err == ESP_OK ? "{\"ok\":true}" : "{\"ok\":false}");
}

static void reboot_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(400));
    esp_restart();
}

static esp_err_t post_reboot_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true,\"rebooting\":true}");
    xTaskCreate(reboot_task, "vs_reboot", 2048, NULL, 2, NULL);
    return ESP_OK;
}

static esp_err_t get_ota_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);

    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "supported", next != NULL);
    cJSON_AddStringToObject(resp, "fw_version", "1.0.0");
    cJSON_AddStringToObject(resp, "running_partition", running ? running->label : "unknown");
    cJSON_AddStringToObject(resp, "next_partition", next ? next->label : "");
    cJSON_AddNumberToObject(resp, "max_size", next ? (double)next->size : 0);
    char *out = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);
    esp_err_t ret = httpd_resp_sendstr(req, out ? out : "{\"supported\":false}");
    free(out);
    return ret;
}

static esp_err_t post_ota_handler(httpd_req_t *req)
{
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    const esp_partition_t *update_part = esp_ota_get_next_update_partition(NULL);
    if (!update_part) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"no OTA partition slot (reflash merged OTA image via USB once)\"}");
    }

    if (req->content_len <= 0) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"empty firmware payload\"}");
    }
    if ((size_t)req->content_len > update_part->size) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"firmware binary larger than OTA slot\"}");
    }

    const size_t chunk_size = 4096;
    char *buf = (char *)malloc(chunk_size);
    if (!buf) {
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"out of memory\"}");
    }

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
    if (err != ESP_OK) {
        free(buf);
        char err_json[160];
        snprintf(err_json, sizeof(err_json), "{\"ok\":false,\"error\":\"ota_begin failed: %s\"}", esp_err_to_name(err));
        return httpd_resp_sendstr(req, err_json);
    }

    ESP_LOGI(TAG, "OTA started -> %s (%d bytes)", update_part->label, req->content_len);
    size_t remaining = (size_t)req->content_len;
    size_t written = 0;
    bool first_chunk = true;

    while (remaining > 0) {
        size_t to_read = remaining > chunk_size ? chunk_size : remaining;
        int r = httpd_req_recv(req, buf, to_read);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            err = ESP_FAIL;
            break;
        }
        if (first_chunk) {
            // Sanity check ESP32 image magic byte (0xE9)
            if ((uint8_t)buf[0] != 0xE9) {
                esp_ota_abort(ota_handle);
                free(buf);
                return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid ESP32 app binary (missing 0xE9 header; upload esp_voice_studio.bin, not merged.bin)\"}");
            }
            first_chunk = false;
        }
        err = esp_ota_write(ota_handle, buf, (size_t)r);
        if (err != ESP_OK) {
            break;
        }
        written += (size_t)r;
        remaining -= (size_t)r;
    }

    free(buf);

    if (err != ESP_OK) {
        esp_ota_abort(ota_handle);
        char err_json[160];
        snprintf(err_json, sizeof(err_json), "{\"ok\":false,\"error\":\"ota_write failed: %s\"}", esp_err_to_name(err));
        return httpd_resp_sendstr(req, err_json);
    }

    err = esp_ota_end(ota_handle);
    if (err != ESP_OK) {
        char err_json[160];
        snprintf(err_json, sizeof(err_json), "{\"ok\":false,\"error\":\"ota_end failed: %s\"}", esp_err_to_name(err));
        return httpd_resp_sendstr(req, err_json);
    }

    err = esp_ota_set_boot_partition(update_part);
    if (err != ESP_OK) {
        char err_json[160];
        snprintf(err_json, sizeof(err_json), "{\"ok\":false,\"error\":\"set_boot_partition failed: %s\"}", esp_err_to_name(err));
        return httpd_resp_sendstr(req, err_json);
    }

    ESP_LOGI(TAG, "OTA complete! %u bytes written to %s. Rebooting...", (unsigned)written, update_part->label);
    char ok_json[192];
    snprintf(ok_json, sizeof(ok_json),
             "{\"ok\":true,\"rebooting\":true,\"partition\":\"%s\",\"bytes\":%u}",
             update_part->label, (unsigned)written);
    httpd_resp_sendstr(req, ok_json);
    xTaskCreate(reboot_task, "vs_reboot", 2048, NULL, 2, NULL);
    return ESP_OK;
}

esp_err_t web_server_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 20;
    cfg.lru_purge_enable = true;
    cfg.keep_alive_enable = true;
    cfg.keep_alive_idle = 10;
    cfg.keep_alive_interval = 3;
    cfg.keep_alive_count = 3;
    cfg.task_priority = 6;
    cfg.recv_wait_timeout = 10;
    cfg.send_wait_timeout = 5;
    cfg.stack_size = 8192;

    if (httpd_start(&s_server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start HTTP server");
        return ESP_FAIL;
    }

    const httpd_uri_t uris[] = {
        { "/",           HTTP_GET,     index_handler,       NULL },
        { "/api/status",   HTTP_GET,     status_handler,      NULL },
        { "/api/events",   HTTP_GET,     events_handler,      NULL },
        { "/api/mic_test", HTTP_GET,     mic_test_handler,    NULL },
        { "/api/config",   HTTP_GET,     get_config_handler,  NULL },
        { "/api/config", HTTP_POST,    post_config_handler, NULL },
        { "/api/led",    HTTP_GET,     get_led_handler,     NULL },
        { "/api/led",    HTTP_POST,    post_led_handler,    NULL },
        { "/api/test",   HTTP_POST,    post_test_handler,   NULL },
        { "/api/reset",  HTTP_POST,    post_reset_handler,  NULL },
        { "/api/reboot", HTTP_POST,    post_reboot_handler, NULL },
        { "/api/ota",    HTTP_GET,     get_ota_handler,     NULL },
        { "/api/ota",    HTTP_POST,    post_ota_handler,    NULL },
        { "/api/*",      HTTP_OPTIONS, options_handler,     NULL },
    };

    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }

    ESP_LOGI(TAG, "HTTP Web Studio started on port %d", cfg.server_port);
    return ESP_OK;
}

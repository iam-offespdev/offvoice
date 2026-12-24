#include "web_server.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "esp_http_server.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"

#include "config_store.h"
#include "action_engine.h"
#include "espnow_bridge.h"
#include "wled_fx.h"
#include "speaker_id.h"
#include "sr_engine.h"
#include "mic_i2s.h"
#include "web_ui_html.h"

static const char *TAG = "WEB_SRV";
static httpd_handle_t s_server = NULL;

static bool ct_eq(const char *a, const char *b)
{
    size_t la = strlen(a), lb = strlen(b);
    unsigned char diff = (unsigned char)(la != lb);
    size_t n = la < lb ? la : lb;
    for (size_t i = 0; i < n; i++) diff |= (unsigned char)(a[i] ^ b[i]);
    return diff == 0;
}

static void set_cors(httpd_req_t *req)
{
    char origin[96] = {0};
    if (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) == ESP_OK) {
        // Allow only Hub AP origin or local loopback — no wildcard "*"
        if (strcmp(origin, "http://192.168.4.1") == 0 ||
            strncmp(origin, "http://127.0.0.1", 16) == 0 ||
            strncmp(origin, "http://localhost", 16) == 0) {
            httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", origin);
            httpd_resp_set_hdr(req, "Vary", "Origin");
        }
    }
    httpd_resp_set_hdr(req, "Access-Control-Allow-Methods", "GET, POST, OPTIONS");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Headers", "Content-Type, X-OffVoice-Token");
}

static bool check_api_auth(httpd_req_t *req)
{
    char pin[24] = {0};
    config_store_get_api_pin(pin, sizeof(pin));
    if (!pin[0]) return true; // Auth disabled until user sets api_pin

    char tok[32] = {0};
    if (httpd_req_get_hdr_value_str(req, "X-OffVoice-Token", tok, sizeof(tok)) == ESP_OK) {
        if (ct_eq(tok, pin)) return true;
    }
    char q[64] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        if (httpd_query_key_value(q, "token", tok, sizeof(tok)) == ESP_OK) {
            if (ct_eq(tok, pin)) return true;
        }
    }
    set_cors(req);
    httpd_resp_set_status(req, "401 Unauthorized");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"unauthorized\"}");
    return false;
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
    char *buf = (char *)heap_caps_malloc((size_t)req->content_len + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buf) buf = (char *)malloc((size_t)req->content_len + 1);
    if (!buf) return NULL;
    size_t got = 0;
    int timeouts = 0;
    while (got < (size_t)req->content_len) {
        int r = httpd_req_recv(req, buf + got, (size_t)req->content_len - got);
        if (r <= 0) {
            if (r == HTTPD_SOCK_ERR_TIMEOUT && ++timeouts <= 3) continue;
            free(buf);
            return NULL;
        }
        timeouts = 0;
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");

    char *body = read_req_body_alloc(req, 32768);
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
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

static esp_err_t get_nodes_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = espnow_bridge_get_nodes_status_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t get_speaker_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *s = speaker_id_get_status_json_alloc();
    if (!s) return httpd_resp_send_500(req);
    esp_err_t ret = httpd_resp_sendstr(req, s);
    free(s);
    return ret;
}

static esp_err_t post_speaker_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    char *body = read_req_body_alloc(req, 1024);
    if (!body) return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"invalid body\"}");
    char err_buf[96] = {0};
    esp_err_t err = speaker_id_apply_json(body, err_buf, sizeof(err_buf));
    free(body);
    cJSON *resp = cJSON_CreateObject();
    cJSON_AddBoolToObject(resp, "ok", err == ESP_OK);
    if (err != ESP_OK && err_buf[0]) cJSON_AddStringToObject(resp, "error", err_buf);
    char *out = cJSON_PrintUnformatted(resp);
    cJSON_Delete(resp);
    esp_err_t ret = httpd_resp_sendstr(req, out ? out : "{\"ok\":false}");
    free(out);
    return ret;
}

static esp_err_t post_speaker_enroll_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = speaker_id_start_enroll();
    return httpd_resp_sendstr(req, err == ESP_OK ? "{\"ok\":true,\"enrolling\":true}" : "{\"ok\":false}");
}

static esp_err_t post_speaker_reset_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    esp_err_t err = speaker_id_reset();
    return httpd_resp_sendstr(req, err == ESP_OK ? "{\"ok\":true}" : "{\"ok\":false}");
}

static esp_err_t post_reset_handler(httpd_req_t *req)
{
    if (!check_api_auth(req)) return ESP_OK;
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
    if (!check_api_auth(req)) return ESP_OK;
    set_cors(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_sendstr(req, "{\"ok\":true,\"rebooting\":true}");
    xTaskCreate(reboot_task, "vs_reboot", 2048, NULL, 2, NULL);
    return ESP_OK;
}

esp_err_t web_server_start(void)
{
    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.max_uri_handlers = 24;
    cfg.lru_purge_enable = true;
    cfg.keep_alive_enable = true;
    cfg.keep_alive_idle = 10;
    cfg.keep_alive_interval = 3;
    cfg.keep_alive_count = 3;
    cfg.task_priority = 6;
    cfg.recv_wait_timeout = 5;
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
        { "/api/nodes",  HTTP_GET,     get_nodes_handler,   NULL },
        { "/api/speaker",        HTTP_GET,  get_speaker_handler,         NULL },
        { "/api/speaker",        HTTP_POST, post_speaker_handler,        NULL },
        { "/api/speaker/enroll", HTTP_POST, post_speaker_enroll_handler, NULL },
        { "/api/speaker/reset",  HTTP_POST, post_speaker_reset_handler,  NULL },
        { "/api/test",   HTTP_POST,    post_test_handler,   NULL },
        { "/api/reset",  HTTP_POST,    post_reset_handler,  NULL },
        { "/api/reboot", HTTP_POST,    post_reboot_handler, NULL },
        { "/api/*",      HTTP_OPTIONS, options_handler,     NULL },
    };

    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        httpd_register_uri_handler(s_server, &uris[i]);
    }

    ESP_LOGI(TAG, "HTTP Web Studio started on port %d", cfg.server_port);
    return ESP_OK;
}

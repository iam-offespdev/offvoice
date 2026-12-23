#include "sr_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_heap_caps.h"
#include "cJSON.h"

#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_mn_iface.h"
#include "esp_mn_models.h"
#include "esp_mn_speech_commands.h"
#include "model_path.h"

#include "mic_i2s.h"
#include "config_store.h"
#include "action_engine.h"
#include "espnow_bridge.h"
#include "speaker_id.h"

static const char *TAG = "SR_ENGINE";

#define MAX_EVENTS 32

typedef struct {
    int64_t ts_ms;
    char kind[16];
    char text[96];
    int cmd_id;
    float prob;
} sr_event_item_t;

static sr_event_cb_t s_event_cb = NULL;
static const esp_afe_sr_iface_t *s_afe_handle = NULL;
static esp_afe_sr_data_t *s_afe_data = NULL;
static srmodel_list_t *s_models = NULL;
static const esp_mn_iface_t *s_multinet = NULL;
static model_iface_data_t *s_mn_data = NULL;

static volatile bool s_running = false;
static volatile bool s_reload_requested = false;
static volatile bool s_listening = false;
static volatile int s_active_cmd_count = 0;

static char s_wn_name[48] = "unknown";
static char s_mn_name[48] = "unknown";

static const char *wakeword_label(const char *model_name)
{
    (void)model_name;
    return "Alexa";
}
static char s_last_cmd[64] = "";
static float s_last_prob = 0.0f;
static char s_ap_ip[24] = "192.168.4.1";
static char s_sta_ip[24] = "";
static char s_ap_ssid[36] = "VoiceStudio-S3";

static SemaphoreHandle_t s_state_mutex = NULL;
static sr_event_item_t s_events[MAX_EVENTS];
static int s_event_head = 0;
static int s_event_count = 0;
static char s_reload_errors_json[512] = "[]";

static void push_event(const char *kind, const char *text, int cmd_id, float prob)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    sr_event_item_t *ev = &s_events[s_event_head];
    ev->ts_ms = esp_timer_get_time() / 1000LL;
    strncpy(ev->kind, kind ? kind : "info", sizeof(ev->kind) - 1);
    ev->kind[sizeof(ev->kind) - 1] = '\0';
    strncpy(ev->text, text ? text : "", sizeof(ev->text) - 1);
    ev->text[sizeof(ev->text) - 1] = '\0';
    ev->cmd_id = cmd_id;
    ev->prob = prob;

    s_event_head = (s_event_head + 1) % MAX_EVENTS;
    if (s_event_count < MAX_EVENTS) s_event_count++;
    xSemaphoreGive(s_state_mutex);

    if (s_event_cb) {
        s_event_cb(kind, text, cmd_id, prob);
    }
}

static void apply_commands_locked(void)
{
    if (!s_multinet || !s_mn_data) return;

    vs_config_t *cfg = (vs_config_t *)heap_caps_calloc(1, sizeof(vs_config_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cfg) cfg = (vs_config_t *)calloc(1, sizeof(vs_config_t));
    if (!cfg) return;
    config_store_get(cfg);
    mic_i2s_set_gain_pct(cfg->mic_gain_pct);

    esp_mn_commands_clear();
    cJSON *errs = cJSON_CreateArray();
    int added = 0;

    for (int i = 0; i < cfg->command_count; i++) {
        const vs_command_t *cmd = &cfg->commands[i];
        if (!cmd->enabled || cmd->phrase[0] == '\0') continue;

        esp_err_t res = esp_mn_commands_add(cmd->id, cmd->phrase);
        if (res != ESP_OK) {
            cJSON_AddItemToArray(errs, cJSON_CreateString(cmd->phrase));
            ESP_LOGW(TAG, "Failed to add phrase '%s' (id=%d)", cmd->phrase, cmd->id);
        } else {
            added++;
        }
    }
    free(cfg);

    esp_mn_error_t *mn_err = esp_mn_commands_update();
    if (mn_err && mn_err->num > 0) {
        for (int i = 0; i < mn_err->num; i++) {
            if (mn_err->phrases[i] && mn_err->phrases[i]->string) {
                cJSON_AddItemToArray(errs, cJSON_CreateString(mn_err->phrases[i]->string));
                ESP_LOGW(TAG, "MultiNet rejected phrase: %s", mn_err->phrases[i]->string);
            }
        }
    }

    s_active_cmd_count = added;
    s_multinet->print_active_speech_commands(s_mn_data);

    char *err_str = cJSON_PrintUnformatted(errs);
    cJSON_Delete(errs);
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    if (err_str) {
        strncpy(s_reload_errors_json, err_str, sizeof(s_reload_errors_json) - 1);
        s_reload_errors_json[sizeof(s_reload_errors_json) - 1] = '\0';
        free(err_str);
    }
    xSemaphoreGive(s_state_mutex);

    char msg[64];
    snprintf(msg, sizeof(msg), "Loaded %d active voice commands", added);
    ESP_LOGI(TAG, "%s", msg);
    push_event("reload", msg, added, 1.0f);
}

static bool find_command_by_id(const vs_config_t *cfg, int cmd_id, vs_command_t *out)
{
    for (int i = 0; i < cfg->command_count; i++) {
        if (cfg->commands[i].id == cmd_id && cfg->commands[i].enabled) {
            *out = cfg->commands[i];
            return true;
        }
    }
    return false;
}

static void feed_task(void *arg)
{
    (void)arg;
    int audio_chunksize = s_afe_handle->get_feed_chunksize(s_afe_data);
    int nch = s_afe_handle->get_feed_channel_num(s_afe_data);
    int16_t *buff = (int16_t *)heap_caps_malloc(
        (size_t)audio_chunksize * (size_t)nch * sizeof(int16_t),
        MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT
    );
    if (!buff) {
        buff = (int16_t *)malloc((size_t)audio_chunksize * (size_t)nch * sizeof(int16_t));
    }
    if (!buff) {
        ESP_LOGE(TAG, "Failed to allocate feed buffer");
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "feed_task started (chunk=%d, ch=%d)", audio_chunksize, nch);
    while (s_running) {
        esp_err_t err = mic_i2s_read(buff, (size_t)audio_chunksize, 1000);
        if (err == ESP_OK) {
            s_afe_handle->feed(s_afe_data, buff);
        } else {
            ESP_LOGW(TAG, "mic_i2s_read error: %s", esp_err_to_name(err));
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    free(buff);
    vTaskDelete(NULL);
}

static void detect_task(void *arg)
{
    (void)arg;
    int afe_chunksize = s_afe_handle->get_fetch_chunksize(s_afe_data);
    char *mn_name = esp_srmodel_filter(s_models, ESP_MN_PREFIX, ESP_MN_ENGLISH);
    if (!mn_name) {
        ESP_LOGE(TAG, "No English MultiNet model found in model partition!");
        vTaskDelete(NULL);
        return;
    }
    strncpy(s_mn_name, mn_name, sizeof(s_mn_name) - 1);

    vs_config_t *cfg = (vs_config_t *)heap_caps_calloc(1, sizeof(vs_config_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cfg) cfg = (vs_config_t *)calloc(1, sizeof(vs_config_t));
    if (!cfg) {
        ESP_LOGE(TAG, "Out of memory for cfg");
        vTaskDelete(NULL);
        return;
    }
    config_store_get(cfg);

    s_multinet = esp_mn_handle_from_name(mn_name);
    s_mn_data = s_multinet->create(mn_name, cfg->listen_timeout_ms);
    if (!s_mn_data) {
        ESP_LOGE(TAG, "Failed to create MultiNet instance for %s", mn_name);
        free(cfg);
        vTaskDelete(NULL);
        return;
    }
    int mu_chunksize = s_multinet->get_samp_chunksize(s_mn_data);
    ESP_LOGI(TAG, "MultiNet ready: %s (afe_chunk=%d, mn_chunk=%d)", mn_name, afe_chunksize, mu_chunksize);

    esp_mn_commands_alloc(s_multinet, s_mn_data);
    apply_commands_locked();

    char ready_msg[64];
    snprintf(ready_msg, sizeof(ready_msg), "OffVoice SR ready - say '%s'", wakeword_label(s_wn_name));
    push_event("ready", ready_msg, 0, 1.0f);
    ESP_LOGI(TAG, "Listening for wake word: %s ('%s')", s_wn_name, wakeword_label(s_wn_name));

    int64_t listen_start_ms = 0;

    while (s_running) {
        if (s_reload_requested) {
            s_reload_requested = false;
            apply_commands_locked();
            config_store_get(cfg);
        }

        afe_fetch_result_t *res = s_afe_handle->fetch(s_afe_data);
        if (!res || res->ret_value == ESP_FAIL) {
            ESP_LOGE(TAG, "AFE fetch error");
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }

        // If Voiceprint Enrollment window is active, collect voiced PCM frames
        if (speaker_id_is_enrolling()) {
            if (res->data && res->data_size >= 512) {
                speaker_id_feed_pcm(res->data, (int)(res->data_size / sizeof(int16_t)));
            }
            bool e_ok = false;
            int e_n = 0, e_tot = SPK_TARGET_SAMPLES;
            if (speaker_id_poll_enroll(&e_ok, &e_n, &e_tot)) {
                char msg[64];
                snprintf(msg, sizeof(msg), e_ok ? "Enrolled sample %d/%d" : "Too quiet — try speaking again", e_n, e_tot);
                push_event("spk_enroll", msg, e_n, e_ok ? ((float)e_n / (float)e_tot) : 0.0f);
                action_engine_chime(e_ok ? 2 : 3);
            }
            continue;
        }

        if (res->wakeup_state == WAKENET_DETECTED) {
            ESP_LOGI(TAG, "WAKEWORD DETECTED (%s)", s_wn_name);
            config_store_get(cfg);
            s_afe_handle->disable_wakenet(s_afe_data);
            s_multinet->clean(s_mn_data);
            speaker_id_begin_utterance();
            s_listening = true;
            listen_start_ms = esp_timer_get_time() / 1000LL;
            action_engine_status_feedback(1);
            action_engine_chime(1);
            push_event("wake", s_wn_name, 0, 1.0f);
        }

        if (s_listening) {
            int64_t now_ms = esp_timer_get_time() / 1000LL;
            if ((now_ms - listen_start_ms) > cfg->listen_timeout_ms) {
                s_listening = false;
                s_afe_handle->enable_wakenet(s_afe_data);
                action_engine_status_feedback(0);
                push_event("timeout", "Listening timeout", 0, 0.0f);
                continue;
            }

            if (res->data && res->data_size >= 512) {
                speaker_id_feed_pcm(res->data, (int)(res->data_size / sizeof(int16_t)));
            }
            esp_mn_state_t mn_state = s_multinet->detect(s_mn_data, res->data);
            if (mn_state == ESP_MN_STATE_DETECTING) {
                continue;
            }

            if (mn_state == ESP_MN_STATE_DETECTED) {
                esp_mn_results_t *mn_result = s_multinet->get_results(s_mn_data);
                if (mn_result && mn_result->num > 0) {
                    int cmd_id = mn_result->command_id[0];
                    float prob = mn_result->prob[0];
                    const char *str = mn_result->string;
                    vs_command_t matched;
                    bool has_match = find_command_by_id(cfg, cmd_id, &matched);
                    const char *disp_text = has_match ? matched.phrase : str;

                    ESP_LOGI(TAG, "DETECTED id=%d prob=%.2f text=%s (raw=%s)", cmd_id, prob, disp_text, str);

                    if (prob >= cfg->min_prob) {
                        float spk_score = 1.0f;
                        bool spk_adapted = false;
                        bool spk_ok = speaker_id_verify_and_adapt(&spk_score, &spk_adapted, prob >= (cfg->min_prob + 0.15f));
                        if (!spk_ok) {
                            ESP_LOGW(TAG, "REJECTED by Speaker ID (score=%.2f) cmd=%s", spk_score, disp_text);
                            action_engine_chime(3);
                            push_event("spk_reject", disp_text, cmd_id, spk_score);
                            s_multinet->clean(s_mn_data);
                            speaker_id_begin_utterance();
                            continue;
                        }

                        xSemaphoreTake(s_state_mutex, portMAX_DELAY);
                        strncpy(s_last_cmd, disp_text, sizeof(s_last_cmd) - 1);
                        s_last_cmd[sizeof(s_last_cmd) - 1] = '\0';
                        s_last_prob = prob;
                        xSemaphoreGive(s_state_mutex);

                        if (has_match) {
                            action_engine_status_feedback(2);
                            action_engine_chime(2);
                            action_engine_execute(&matched.action);
                        }
                        push_event("command", disp_text, cmd_id, prob);

                        if (cfg->continuous) {
                            s_multinet->clean(s_mn_data);
                            speaker_id_begin_utterance();
                            listen_start_ms = esp_timer_get_time() / 1000LL;
                        } else {
                            s_listening = false;
                            s_afe_handle->enable_wakenet(s_afe_data);
                            action_engine_status_feedback(0);
                        }
                    } else {
                        action_engine_chime(3);
                        push_event("low_conf", disp_text, cmd_id, prob);
                        s_multinet->clean(s_mn_data);
                        speaker_id_begin_utterance();
                    }
                }
            } else if (mn_state == ESP_MN_STATE_TIMEOUT) {
                s_listening = false;
                s_afe_handle->enable_wakenet(s_afe_data);
                action_engine_status_feedback(0);
                push_event("timeout", "No command heard", 0, 0.0f);
            }
        }
    }

    free(cfg);
    vTaskDelete(NULL);
}

esp_err_t sr_engine_start(sr_event_cb_t cb)
{
    if (!s_state_mutex) {
        s_state_mutex = xSemaphoreCreateMutex();
    }
    s_event_cb = cb;

    vs_config_t *cfg = (vs_config_t *)heap_caps_calloc(1, sizeof(vs_config_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!cfg) cfg = (vs_config_t *)calloc(1, sizeof(vs_config_t));
    if (!cfg) return ESP_ERR_NO_MEM;
    config_store_get(cfg);
    int bclk = cfg->mic_bclk;
    int ws = cfg->mic_ws;
    int din = cfg->mic_din;
    int gain = cfg->mic_gain_pct;
    int wake_mode = cfg->wake_mode == 1 ? 1 : 0;
    free(cfg);

    s_models = esp_srmodel_init("model");
    if (!s_models || s_models->num <= 0) {
        ESP_LOGE(TAG, "Failed to load SR models from 'model' partition!");
        return ESP_FAIL;
    }
    for (int i = 0; i < s_models->num; i++) {
        ESP_LOGI(TAG, "Found model[%d]: %s", i, s_models->model_name[i]);
    }
    char *selected_wn = esp_srmodel_filter(s_models, ESP_WN_PREFIX, "alexa");
    if (!selected_wn) {
        selected_wn = esp_srmodel_filter(s_models, ESP_WN_PREFIX, NULL);
    }
    if (selected_wn) {
        strncpy(s_wn_name, selected_wn, sizeof(s_wn_name) - 1);
        s_wn_name[sizeof(s_wn_name) - 1] = '\0';
    }

    ESP_ERROR_CHECK(mic_i2s_init(bclk, ws, din));
    mic_i2s_set_gain_pct(gain);

    afe_config_t *afe_cfg = afe_config_init("M", s_models, AFE_TYPE_SR, AFE_MODE_LOW_COST);
    if (!afe_cfg) {
        ESP_LOGE(TAG, "afe_config_init failed");
        return ESP_FAIL;
    }
    afe_cfg->wakenet_init = true;
    if (selected_wn) {
        afe_cfg->wakenet_model_name = selected_wn;
    }
    afe_cfg->wakenet_mode = (wake_mode == 1) ? DET_MODE_95 : DET_MODE_90;
    // Disable WebRTC NS per ESP-SR warning: NS hurts speech/wake accuracy in quiet rooms
    afe_cfg->ns_init = false;
    afe_cfg->agc_init = true;
    afe_cfg->agc_mode = AFE_AGC_MODE_WAKENET;
    afe_cfg->memory_alloc_mode = AFE_MEMORY_ALLOC_MORE_PSRAM;
    ESP_LOGI(TAG, "AFE configured: wakeword=%s (%s), mode=%s, ns=%s, agc=WakeNet, gain=%d%%",
             s_wn_name, wakeword_label(s_wn_name),
             (wake_mode == 1) ? "DET_MODE_95(Strict)" : "DET_MODE_90(Sensitive)",
             afe_cfg->ns_init ? "ON" : "OFF", gain);
    s_afe_handle = esp_afe_handle_from_config(afe_cfg);
    s_afe_data = s_afe_handle->create_from_config(afe_cfg);
    afe_config_free(afe_cfg);

    if (!s_afe_data) {
        ESP_LOGE(TAG, "Failed to create AFE data");
        return ESP_FAIL;
    }

    s_running = true;
    xTaskCreatePinnedToCore(detect_task, "sr_detect", 10 * 1024, NULL, 5, NULL, 1);
    xTaskCreatePinnedToCore(feed_task, "sr_feed", 6 * 1024, NULL, 5, NULL, 0);
    return ESP_OK;
}

void sr_engine_request_reload(void)
{
    s_reload_requested = true;
}

void sr_engine_set_network_info(const char *ap_ip, const char *sta_ip, const char *ap_ssid)
{
    if (!s_state_mutex) {
        s_state_mutex = xSemaphoreCreateMutex();
    }
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    if (ap_ip) {
        strncpy(s_ap_ip, ap_ip, sizeof(s_ap_ip) - 1);
        s_ap_ip[sizeof(s_ap_ip) - 1] = '\0';
    }
    if (sta_ip) {
        strncpy(s_sta_ip, sta_ip, sizeof(s_sta_ip) - 1);
        s_sta_ip[sizeof(s_sta_ip) - 1] = '\0';
    }
    if (ap_ssid) {
        strncpy(s_ap_ssid, ap_ssid, sizeof(s_ap_ssid) - 1);
        s_ap_ssid[sizeof(s_ap_ssid) - 1] = '\0';
    }
    xSemaphoreGive(s_state_mutex);
}

char *sr_engine_get_status_json_alloc(void)
{
    cJSON *root = cJSON_CreateObject();
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    cJSON_AddStringToObject(root, "fw_version", "1.0.0");
    cJSON_AddBoolToObject(root, "listening", s_listening);
    cJSON_AddNumberToObject(root, "mic_rms", mic_i2s_get_rms());
    cJSON_AddStringToObject(root, "wakenet", s_wn_name);
    cJSON_AddStringToObject(root, "multinet", s_mn_name);
    cJSON_AddNumberToObject(root, "active_commands", s_active_cmd_count);
    cJSON_AddStringToObject(root, "last_command", s_last_cmd);
    cJSON_AddNumberToObject(root, "last_prob", s_last_prob);
    cJSON_AddStringToObject(root, "ap_ssid", s_ap_ssid);
    cJSON_AddStringToObject(root, "ap_ip", s_ap_ip);
    cJSON_AddStringToObject(root, "sta_ip", s_sta_ip);
    xSemaphoreGive(s_state_mutex);

    cJSON_AddNumberToObject(root, "uptime_s", (double)(esp_timer_get_time() / 1000000LL));
    cJSON_AddNumberToObject(root, "free_heap", (double)heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(root, "free_psram", (double)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    char en_mac[18] = {0};
    espnow_bridge_get_mac_str(en_mac, sizeof(en_mac));
    cJSON_AddStringToObject(root, "espnow_mac", en_mac);
    cJSON_AddNumberToObject(root, "wifi_channel", espnow_bridge_get_channel());

    cJSON *errs = cJSON_Parse(s_reload_errors_json);
    if (errs) {
        cJSON_AddItemToObject(root, "reload_errors", errs);
    }

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

char *sr_engine_get_events_json_alloc(void)
{
    cJSON *arr = cJSON_CreateArray();
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    for (int i = 0; i < s_event_count; i++) {
        int idx = (s_event_head - 1 - i + MAX_EVENTS) % MAX_EVENTS;
        const sr_event_item_t *ev = &s_events[idx];
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddNumberToObject(obj, "ts_ms", (double)ev->ts_ms);
        cJSON_AddStringToObject(obj, "kind", ev->kind);
        cJSON_AddStringToObject(obj, "text", ev->text);
        cJSON_AddNumberToObject(obj, "cmd_id", ev->cmd_id);
        cJSON_AddNumberToObject(obj, "prob", ev->prob);
        cJSON_AddItemToArray(arr, obj);
    }
    xSemaphoreGive(s_state_mutex);

    char *out = cJSON_PrintUnformatted(arr);
    cJSON_Delete(arr);
    return out;
}

char *sr_engine_get_last_reload_errors_alloc(void)
{
    xSemaphoreTake(s_state_mutex, portMAX_DELAY);
    char *out = strdup(s_reload_errors_json);
    xSemaphoreGive(s_state_mutex);
    return out;
}

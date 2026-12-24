#include "config_store.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include "esp_mac.h"

static vs_config_t *alloc_cfg_psram(void)
{
    vs_config_t *p = (vs_config_t *)heap_caps_calloc(1, sizeof(vs_config_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : (vs_config_t *)calloc(1, sizeof(vs_config_t));
}

static const char *TAG = "CFG_STORE";
static const char *NVS_NS = "voicestudio";
static const char *NVS_KEY = "cfg_json";
static const char *NVS_KEY_BLOB = "cfg_blob";

static SemaphoreHandle_t s_mutex = NULL;
static vs_config_t s_cfg;

static void safe_copy(char *dst, size_t dst_len, const char *src)
{
    if (!dst || dst_len == 0) return;
    if (!src) {
        dst[0] = '\0';
        return;
    }
    strncpy(dst, src, dst_len - 1);
    dst[dst_len - 1] = '\0';
}

bool config_store_is_safe_gpio(int pin)
{
    // ESP32-S3 valid GPIOs: 0..48; block SPI flash/Octal PSRAM pins 26..37 and UART0/USB straps warning
    if (pin < 0 || pin > 48) return false;
    if (pin >= 26 && pin <= 37) return false;
    return true;
}

bool config_store_sanitize_phrase(const char *in, char *out, size_t out_len)
{
    if (!in || !out || out_len < 2) return false;

    size_t w = 0;
    bool prev_space = true;
    for (size_t i = 0; in[i] != '\0' && w < out_len - 1; i++) {
        unsigned char c = (unsigned char)in[i];
        if (isalpha(c)) {
            out[w++] = (char)tolower(c);
            prev_space = false;
        } else if (c == ' ' || c == '\t' || c == '-' || c == '_') {
            if (!prev_space) {
                out[w++] = ' ';
                prev_space = true;
            }
        }
    }
    while (w > 0 && out[w - 1] == ' ') {
        w--;
    }
    out[w] = '\0';
    return w >= 2;
}

static void add_default_cmd(vs_config_t *c, int id, const char *phrase, const char *type,
                            int pin, int val, int angle, int freq, int dur,
                            int r, int g, int b, int nleds,
                            int effect, int speed, int intensity, bool music_sync)
{
    if (c->command_count >= VS_MAX_COMMANDS) return;
    vs_command_t *cmd = &c->commands[c->command_count++];
    cmd->id = id;
    safe_copy(cmd->phrase, sizeof(cmd->phrase), phrase);
    cmd->enabled = true;
    safe_copy(cmd->action.type, sizeof(cmd->action.type), type);
    cmd->action.pin = pin;
    cmd->action.value = val;
    cmd->action.angle = angle;
    cmd->action.freq_hz = freq;
    cmd->action.duration_ms = dur;
    cmd->action.r = r;
    cmd->action.g = g;
    cmd->action.b = b;
    cmd->action.num_leds = nleds;
    cmd->action.effect = effect;
    cmd->action.speed = speed;
    cmd->action.intensity = intensity;
    cmd->action.music_sync = music_sync;
}

static void load_defaults(vs_config_t *c)
{
    memset(c, 0, sizeof(*c));
    safe_copy(c->device_name, sizeof(c->device_name), "Voice Studio S3");

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(c->ap_ssid, sizeof(c->ap_ssid), "VoiceStudio-%02X%02X", mac[4], mac[5]);
    safe_copy(c->ap_pass, sizeof(c->ap_pass), "voicestudio");
    c->sta_ssid[0] = '\0';
    c->sta_pass[0] = '\0';
    c->api_pin[0] = '\0';

    c->mic_bclk = 4;
    c->mic_ws = 5;
    c->mic_din = 6;
    c->mic_gain_pct = 150;

    c->listen_timeout_ms = 6000;
    c->min_prob = 0.20f;
    c->continuous = true;
    c->wake_mode = 0; // DET_MODE_90 (Sensitive)
    c->status_led_pin = 48;
    safe_copy(c->status_led_type, sizeof(c->status_led_type), "ws2812");
    c->buzzer_pin = -1;
    c->chime_enabled = false;
    c->fb.rgb_en = true;
    c->fb.rgb_pin = 48;
    safe_copy(c->fb.wake_color, sizeof(c->fb.wake_color), "#00E5FF");
    safe_copy(c->fb.listen_color, sizeof(c->fb.listen_color), "#0055FF");
    safe_copy(c->fb.ok_color, sizeof(c->fb.ok_color), "#00FF66");
    safe_copy(c->fb.err_color, sizeof(c->fb.err_color), "#FF2233");
    safe_copy(c->fb.timeout_color, sizeof(c->fb.timeout_color), "#FF8800");
    c->fb.gpio_en = false;
    c->fb.gpio_pin = -1;
    c->fb.pin_wake = -1;
    c->fb.pin_listen = -1;
    c->fb.pin_ok = -1;
    c->fb.buzzer_en = false;
    c->fb.buzzer_pin = -1;
    c->fb.chime_wake = true;
    c->fb.chime_ok = true;
    c->fb.chime_err = true;
    c->fb.chime_timeout = false;
    c->fb.wake_hz = 1950;
    c->fb.ok_hz = 2200;
    c->fb.err_hz = 620;
    c->fb.timeout_hz = 900;
    c->fb.night_mode = false;

    c->led_pin = 48;
    c->led_count = 1;
    c->led_brightness = 140;
    c->led_effect = 5; // Rainbow Cycle
    c->led_speed = 128;
    c->led_intensity = 128;
    c->led_r = 0;
    c->led_g = 255;
    c->led_b = 136;
    c->led_music_sync = false;
    c->led_music_gain = 100;

    c->command_count = 0;
    add_default_cmd(c, 1,  "turn on the light",  "gpio_high",   2,  100, 0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 2,  "turn off the light", "gpio_low",    2,  0,   0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 3,  "toggle the light",   "gpio_toggle", 2,  0,   0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 4,  "turn on fan",        "gpio_high",   15, 100, 0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 5,  "turn off fan",       "gpio_low",    15, 0,   0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 6,  "open the door",      "servo",       14, 0,   120, 2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 7,  "close the door",     "servo",       14, 0,   0,   2000, 200, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 8,  "play a beep",        "buzzer",      16, 0,   0,   2000, 250, 0,   0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 9,  "turn on red",        "rgb",         48, 0,   0,   2000, 200, 255, 0,   0,   1, 0, 128, 128, false);
    add_default_cmd(c, 10, "turn on green",      "rgb",         48, 0,   0,   2000, 200, 0,   255, 0,   1, 0, 128, 128, false);
    add_default_cmd(c, 11, "turn on blue",       "rgb",         48, 0,   0,   2000, 200, 0,   0,   255, 1, 0, 128, 128, false);
    add_default_cmd(c, 12, "all lights off",     "wled",        -1, 0,   0,   2000, 200, 0,   0,   0,   0, 0, 128, 128, false);
    add_default_cmd(c, 13, "rainbow lights",     "wled",        -1, 160, 0,   2000, 200, 0,   255, 136, 0, 5, 150, 128, false);
    add_default_cmd(c, 14, "fire effect",        "wled",        -1, 180, 0,   2000, 200, 255, 80,  0,   0, 9, 140, 180, false);
    add_default_cmd(c, 15, "breathing light",    "wled",        -1, 150, 0,   2000, 200, 0,   180, 255, 0, 2, 100, 128, false);
    add_default_cmd(c, 16, "music sync on",      "wled",        -1, 200, 0,   2000, 200, 0,   255, 136, 0, 15, 150, 160, true);
    add_default_cmd(c, 17, "party mode",         "wled",        -1, 220, 0,   2000, 200, 255, 0,   180, 0, 14, 180, 200, true);
}

static cJSON *config_to_cjson_impl(const vs_config_t *c, bool slim, bool mask_secrets)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "device_name", c->device_name);

    cJSON *wifi = cJSON_AddObjectToObject(root, "wifi");
    cJSON_AddStringToObject(wifi, "ap_ssid", c->ap_ssid);
    cJSON_AddStringToObject(wifi, "ap_pass", (mask_secrets && c->ap_pass[0]) ? "********" : c->ap_pass);
    cJSON_AddBoolToObject(wifi, "ap_pass_set", c->ap_pass[0] != '\0');
    cJSON_AddStringToObject(wifi, "sta_ssid", c->sta_ssid);
    cJSON_AddStringToObject(wifi, "sta_pass", (mask_secrets && c->sta_pass[0]) ? "********" : c->sta_pass);
    cJSON_AddBoolToObject(wifi, "sta_pass_set", c->sta_pass[0] != '\0');
    if (mask_secrets) {
        cJSON_AddStringToObject(wifi, "api_pin", c->api_pin[0] ? "********" : "");
        cJSON_AddBoolToObject(wifi, "api_pin_set", c->api_pin[0] != '\0');
    } else if (c->api_pin[0]) {
        cJSON_AddStringToObject(wifi, "api_pin", c->api_pin);
    }

    cJSON *mic = cJSON_AddObjectToObject(root, "mic");
    cJSON_AddNumberToObject(mic, "bclk", c->mic_bclk);
    cJSON_AddNumberToObject(mic, "ws", c->mic_ws);
    cJSON_AddNumberToObject(mic, "din", c->mic_din);
    cJSON_AddNumberToObject(mic, "gain_pct", c->mic_gain_pct);

    cJSON *sr = cJSON_AddObjectToObject(root, "sr");
    cJSON_AddNumberToObject(sr, "listen_timeout_ms", c->listen_timeout_ms);
    cJSON_AddNumberToObject(sr, "min_prob", c->min_prob);
    cJSON_AddBoolToObject(sr, "continuous", c->continuous);
    cJSON_AddNumberToObject(sr, "wake_mode", c->wake_mode);
    cJSON_AddNumberToObject(sr, "status_led_pin", c->status_led_pin);
    cJSON_AddStringToObject(sr, "status_led_type", c->status_led_type);
    cJSON_AddNumberToObject(sr, "buzzer_pin", c->buzzer_pin);
    cJSON_AddBoolToObject(sr, "chime_enabled", c->chime_enabled);

    cJSON *fb = cJSON_AddObjectToObject(root, "fb");
    cJSON_AddBoolToObject(fb, "rgb_en", c->fb.rgb_en);
    cJSON_AddNumberToObject(fb, "rgb_pin", c->fb.rgb_pin);
    cJSON_AddStringToObject(fb, "wake_color", c->fb.wake_color);
    cJSON_AddStringToObject(fb, "listen_color", c->fb.listen_color);
    cJSON_AddStringToObject(fb, "ok_color", c->fb.ok_color);
    cJSON_AddStringToObject(fb, "err_color", c->fb.err_color);
    cJSON_AddStringToObject(fb, "timeout_color", c->fb.timeout_color);
    cJSON_AddBoolToObject(fb, "gpio_en", c->fb.gpio_en);
    cJSON_AddNumberToObject(fb, "gpio_pin", c->fb.gpio_pin);
    cJSON_AddNumberToObject(fb, "pin_wake", c->fb.pin_wake);
    cJSON_AddNumberToObject(fb, "pin_listen", c->fb.pin_listen);
    cJSON_AddNumberToObject(fb, "pin_ok", c->fb.pin_ok);
    cJSON_AddBoolToObject(fb, "buzzer_en", c->fb.buzzer_en);
    cJSON_AddNumberToObject(fb, "buzzer_pin", c->fb.buzzer_pin);
    cJSON_AddBoolToObject(fb, "chime_wake", c->fb.chime_wake);
    cJSON_AddBoolToObject(fb, "chime_ok", c->fb.chime_ok);
    cJSON_AddBoolToObject(fb, "chime_err", c->fb.chime_err);
    cJSON_AddBoolToObject(fb, "chime_timeout", c->fb.chime_timeout);
    cJSON_AddNumberToObject(fb, "wake_hz", c->fb.wake_hz);
    cJSON_AddNumberToObject(fb, "ok_hz", c->fb.ok_hz);
    cJSON_AddNumberToObject(fb, "err_hz", c->fb.err_hz);
    cJSON_AddNumberToObject(fb, "timeout_hz", c->fb.timeout_hz);
    cJSON_AddBoolToObject(fb, "night_mode", c->fb.night_mode);

    cJSON *led = cJSON_AddObjectToObject(root, "led");
    cJSON_AddNumberToObject(led, "pin", c->led_pin);
    cJSON_AddNumberToObject(led, "num_leds", c->led_count);
    cJSON_AddNumberToObject(led, "brightness", c->led_brightness);
    cJSON_AddNumberToObject(led, "effect", c->led_effect);
    cJSON_AddNumberToObject(led, "speed", c->led_speed);
    cJSON_AddNumberToObject(led, "intensity", c->led_intensity);
    cJSON_AddNumberToObject(led, "r", c->led_r);
    cJSON_AddNumberToObject(led, "g", c->led_g);
    cJSON_AddNumberToObject(led, "b", c->led_b);
    cJSON_AddBoolToObject(led, "music_sync", c->led_music_sync);
    cJSON_AddNumberToObject(led, "music_gain", c->led_music_gain);

    cJSON *nodes = cJSON_AddArrayToObject(root, "nodes");
    for (int i = 0; i < c->node_count; i++) {
        const vs_node_t *nd = &c->nodes[i];
        cJSON *no = cJSON_CreateObject();
        cJSON_AddNumberToObject(no, "id", nd->id);
        cJSON_AddStringToObject(no, "name", nd->name);
        cJSON_AddStringToObject(no, "mac", nd->mac);
        cJSON_AddNumberToObject(no, "default_pin", nd->default_pin);
        cJSON_AddBoolToObject(no, "active_low", nd->active_low);
        cJSON_AddStringToObject(no, "board", nd->board[0] ? nd->board : "esp32s3");
        const char *role = nd->role[0] ? nd->role : "relay";
        cJSON_AddStringToObject(no, "role", role);
        cJSON_AddNumberToObject(no, "boot_mode", nd->boot_mode);
        cJSON_AddNumberToObject(no, "master_btn_pin", nd->master_btn_pin);
        cJSON *chs = cJSON_AddArrayToObject(no, "channels");
        bool allow_zero = (strcmp(role, "sensor") == 0 || strcmp(role, "remote") == 0);
        int cc = nd->channel_count;
        if (cc <= 0 && !allow_zero) cc = 1;
        if (cc > VS_MAX_NODE_CHANNELS) cc = VS_MAX_NODE_CHANNELS;
        for (int k = 0; k < cc; k++) {
            const vs_node_ch_t *ch = &nd->channels[k];
            cJSON *co = cJSON_CreateObject();
            cJSON_AddNumberToObject(co, "pin", nd->channel_count > 0 ? ch->pin : nd->default_pin);
            cJSON_AddNumberToObject(co, "btn_pin", nd->channel_count > 0 ? ch->btn_pin : -1);
            cJSON_AddNumberToObject(co, "timer_s", nd->channel_count > 0 ? ch->timer_s : 0);
            cJSON_AddStringToObject(co, "label", (nd->channel_count > 0 && ch->label[0]) ? ch->label : "Relay 1");
            cJSON_AddItemToArray(chs, co);
        }
        cJSON_AddItemToArray(nodes, no);
    }

    cJSON *scenes = cJSON_AddArrayToObject(root, "scenes");
    for (int i = 0; i < c->scene_count; i++) {
        const vs_scene_t *sc = &c->scenes[i];
        cJSON *so = cJSON_CreateObject();
        cJSON_AddNumberToObject(so, "id", sc->id);
        cJSON_AddStringToObject(so, "name", sc->name);
        cJSON *st_arr = cJSON_AddArrayToObject(so, "steps");
        int sn = sc->step_count > VS_MAX_SCENE_STEPS ? VS_MAX_SCENE_STEPS : sc->step_count;
        for (int k = 0; k < sn; k++) {
            const vs_scene_step_t *st = &sc->steps[k];
            cJSON *sto = cJSON_CreateObject();
            cJSON_AddNumberToObject(sto, "node_id", st->node_id);
            cJSON_AddNumberToObject(sto, "pin", st->pin);
            cJSON_AddNumberToObject(sto, "op", st->op);
            cJSON_AddNumberToObject(sto, "val", st->val);
            cJSON_AddNumberToObject(sto, "dur", st->dur);
            cJSON_AddItemToArray(st_arr, sto);
        }
        cJSON_AddItemToArray(scenes, so);
    }

    cJSON *cmds = cJSON_AddArrayToObject(root, "commands");
    for (int i = 0; i < c->command_count; i++) {
        const vs_command_t *cmd = &c->commands[i];
        cJSON *obj = cJSON_CreateObject();
        cJSON_AddNumberToObject(obj, "id", cmd->id);
        cJSON_AddStringToObject(obj, "phrase", cmd->phrase);
        cJSON_AddBoolToObject(obj, "enabled", cmd->enabled);

        cJSON *act = cJSON_AddObjectToObject(obj, "action");
        const char *t = cmd->action.type;
        cJSON_AddStringToObject(act, "type", t);
        if (!slim) {
            cJSON_AddNumberToObject(act, "pin", cmd->action.pin);
            cJSON_AddNumberToObject(act, "value", cmd->action.value);
            cJSON_AddNumberToObject(act, "angle", cmd->action.angle);
            cJSON_AddNumberToObject(act, "freq_hz", cmd->action.freq_hz);
            cJSON_AddNumberToObject(act, "duration_ms", cmd->action.duration_ms);
            cJSON_AddNumberToObject(act, "r", cmd->action.r);
            cJSON_AddNumberToObject(act, "g", cmd->action.g);
            cJSON_AddNumberToObject(act, "b", cmd->action.b);
            cJSON_AddNumberToObject(act, "num_leds", cmd->action.num_leds);
            cJSON_AddNumberToObject(act, "effect", cmd->action.effect);
            cJSON_AddNumberToObject(act, "speed", cmd->action.speed);
            cJSON_AddNumberToObject(act, "intensity", cmd->action.intensity);
            cJSON_AddBoolToObject(act, "music_sync", cmd->action.music_sync);
            cJSON_AddNumberToObject(act, "op", cmd->action.op);
            cJSON_AddNumberToObject(act, "node_id", cmd->action.node_id);
            cJSON_AddStringToObject(act, "mac", cmd->action.mac);
        } else {
            // Slim NVS format: only persist fields used by this action type (~60% smaller!)
            if (strcmp(t, "log_only") != 0 && strcmp(t, "scene") != 0) {
                cJSON_AddNumberToObject(act, "pin", cmd->action.pin);
            }
            if (strcmp(t, "scene") == 0) {
                cJSON_AddNumberToObject(act, "value", cmd->action.value);
            } else if (strcmp(t, "pwm") == 0) {
                cJSON_AddNumberToObject(act, "value", cmd->action.value);
            } else if (strcmp(t, "servo") == 0) {
                cJSON_AddNumberToObject(act, "angle", cmd->action.angle);
            } else if (strcmp(t, "gpio_pulse") == 0) {
                cJSON_AddNumberToObject(act, "duration_ms", cmd->action.duration_ms);
            } else if (strcmp(t, "buzzer") == 0) {
                cJSON_AddNumberToObject(act, "freq_hz", cmd->action.freq_hz);
                cJSON_AddNumberToObject(act, "duration_ms", cmd->action.duration_ms);
            } else if (strcmp(t, "rgb") == 0) {
                cJSON_AddNumberToObject(act, "r", cmd->action.r);
                cJSON_AddNumberToObject(act, "g", cmd->action.g);
                cJSON_AddNumberToObject(act, "b", cmd->action.b);
                cJSON_AddNumberToObject(act, "num_leds", cmd->action.num_leds);
            } else if (strcmp(t, "wled") == 0) {
                cJSON_AddNumberToObject(act, "value", cmd->action.value);
                cJSON_AddNumberToObject(act, "r", cmd->action.r);
                cJSON_AddNumberToObject(act, "g", cmd->action.g);
                cJSON_AddNumberToObject(act, "b", cmd->action.b);
                cJSON_AddNumberToObject(act, "num_leds", cmd->action.num_leds);
                cJSON_AddNumberToObject(act, "effect", cmd->action.effect);
                cJSON_AddNumberToObject(act, "speed", cmd->action.speed);
                cJSON_AddNumberToObject(act, "intensity", cmd->action.intensity);
                cJSON_AddBoolToObject(act, "music_sync", cmd->action.music_sync);
            } else if (strcmp(t, "espnow") == 0) {
                cJSON_AddNumberToObject(act, "op", cmd->action.op);
                if (cmd->action.node_id > 0) {
                    cJSON_AddNumberToObject(act, "node_id", cmd->action.node_id);
                }
                if (cmd->action.mac[0]) {
                    cJSON_AddStringToObject(act, "mac", cmd->action.mac);
                }
                if (cmd->action.op == 4) {
                    cJSON_AddNumberToObject(act, "value", cmd->action.value);
                } else if (cmd->action.op == 5) {
                    cJSON_AddNumberToObject(act, "angle", cmd->action.angle);
                } else if (cmd->action.op == 3) {
                    cJSON_AddNumberToObject(act, "duration_ms", cmd->action.duration_ms);
                }
            }
        }
        cJSON_AddItemToArray(cmds, obj);
    }
    return root;
}

static cJSON *config_to_cjson(const vs_config_t *c)
{
    return config_to_cjson_impl(c, true, false);
}

static cJSON *config_to_cjson_public(const vs_config_t *c)
{
    return config_to_cjson_impl(c, true, true);
}

static bool parse_action_obj(cJSON *act, vs_action_t *out, char *err_buf, size_t err_len)
{
    if (!cJSON_IsObject(act)) {
        snprintf(err_buf, err_len, "missing action object");
        return false;
    }
    cJSON *type = cJSON_GetObjectItem(act, "type");
    if (!cJSON_IsString(type) || !type->valuestring[0]) {
        snprintf(err_buf, err_len, "missing action type");
        return false;
    }
    memset(out, 0, sizeof(*out));
    safe_copy(out->type, sizeof(out->type), type->valuestring);

    cJSON *pin = cJSON_GetObjectItem(act, "pin");
    out->pin = cJSON_IsNumber(pin) ? pin->valueint : -1;

    bool is_wled = (strcmp(out->type, "wled") == 0);
    bool is_espnow = (strcmp(out->type, "espnow") == 0);
    bool is_scene = (strcmp(out->type, "scene") == 0);
    if (strcmp(out->type, "log_only") != 0 && !is_espnow && !is_scene && !(is_wled && out->pin == -1) && !config_store_is_safe_gpio(out->pin)) {
        snprintf(err_buf, err_len, "unsafe or invalid GPIO pin %d (26-37 reserved for flash/PSRAM)", out->pin);
        return false;
    }
    if (is_espnow && (out->pin < 0 || out->pin > 48)) {
        snprintf(err_buf, err_len, "remote ESP-NOW pin %d out of range (0-48)", out->pin);
        return false;
    }

    cJSON *v;
    v = cJSON_GetObjectItem(act, "value");
    out->value = cJSON_IsNumber(v) ? v->valueint : (is_wled ? 160 : 100);
    if (out->value < 0) out->value = 0;
    if (out->value > (is_wled ? 255 : 100)) out->value = (is_wled ? 255 : 100);

    v = cJSON_GetObjectItem(act, "angle");
    out->angle = cJSON_IsNumber(v) ? v->valueint : 90;
    if (out->angle < 0) out->angle = 0;
    if (out->angle > 180) out->angle = 180;

    v = cJSON_GetObjectItem(act, "freq_hz");
    out->freq_hz = cJSON_IsNumber(v) ? v->valueint : 2000;
    if (out->freq_hz < 100) out->freq_hz = 100;
    if (out->freq_hz > 10000) out->freq_hz = 10000;

    v = cJSON_GetObjectItem(act, "duration_ms");
    out->duration_ms = cJSON_IsNumber(v) ? v->valueint : 200;
    if (out->duration_ms < 20) out->duration_ms = 20;
    if (out->duration_ms > 10000) out->duration_ms = 10000;

    v = cJSON_GetObjectItem(act, "r");
    out->r = cJSON_IsNumber(v) ? v->valueint : 0;
    if (out->r < 0) out->r = 0;
    if (out->r > 255) out->r = 255;

    v = cJSON_GetObjectItem(act, "g");
    out->g = cJSON_IsNumber(v) ? v->valueint : 0;
    if (out->g < 0) out->g = 0;
    if (out->g > 255) out->g = 255;

    v = cJSON_GetObjectItem(act, "b");
    out->b = cJSON_IsNumber(v) ? v->valueint : 0;
    if (out->b < 0) out->b = 0;
    if (out->b > 255) out->b = 255;

    v = cJSON_GetObjectItem(act, "num_leds");
    out->num_leds = cJSON_IsNumber(v) ? v->valueint : (is_wled ? 0 : 1);
    if (out->num_leds < 0) out->num_leds = 0;
    if (out->num_leds > 300) out->num_leds = 300;

    v = cJSON_GetObjectItem(act, "effect");
    out->effect = cJSON_IsNumber(v) ? v->valueint : 0;
    if (out->effect < 0) out->effect = 0;
    if (out->effect > 16) out->effect = 16;

    v = cJSON_GetObjectItem(act, "speed");
    out->speed = cJSON_IsNumber(v) ? v->valueint : 128;
    if (out->speed < 0) out->speed = 0;
    if (out->speed > 255) out->speed = 255;

    v = cJSON_GetObjectItem(act, "intensity");
    out->intensity = cJSON_IsNumber(v) ? v->valueint : 128;
    if (out->intensity < 0) out->intensity = 0;
    if (out->intensity > 255) out->intensity = 255;

    v = cJSON_GetObjectItem(act, "music_sync");
    out->music_sync = cJSON_IsBool(v) && cJSON_IsTrue(v);

    v = cJSON_GetObjectItem(act, "op");
    out->op = cJSON_IsNumber(v) ? v->valueint : 1;
    if (out->op < 0 || out->op > 5) out->op = 1;

    v = cJSON_GetObjectItem(act, "node_id");
    out->node_id = (cJSON_IsNumber(v) && v->valueint > 0) ? v->valueint : 0;

    v = cJSON_GetObjectItem(act, "mac");
    if (cJSON_IsString(v) && v->valuestring[0]) {
        safe_copy(out->mac, sizeof(out->mac), v->valuestring);
    } else {
        out->mac[0] = '\0';
    }

    return true;
}

static bool parse_config_json(const char *json_str, const vs_config_t *base, vs_config_t *out,
                              bool *out_reboot, char *err_buf, size_t err_len)
{
    cJSON *root = cJSON_Parse(json_str);
    if (!root) {
        snprintf(err_buf, err_len, "invalid JSON");
        return false;
    }

    *out = *base;
    bool reboot = false;
    cJSON *item;

    item = cJSON_GetObjectItem(root, "device_name");
    if (cJSON_IsString(item) && item->valuestring[0]) {
        safe_copy(out->device_name, sizeof(out->device_name), item->valuestring);
    }

    cJSON *wifi = cJSON_GetObjectItem(root, "wifi");
    if (cJSON_IsObject(wifi)) {
        item = cJSON_GetObjectItem(wifi, "ap_ssid");
        if (cJSON_IsString(item) && item->valuestring[0]) {
            if (strcmp(out->ap_ssid, item->valuestring) != 0) reboot = true;
            safe_copy(out->ap_ssid, sizeof(out->ap_ssid), item->valuestring);
        }
        item = cJSON_GetObjectItem(wifi, "ap_pass");
        if (cJSON_IsString(item) && strcmp(item->valuestring, "********") != 0) {
            if (strlen(item->valuestring) == 0 || strlen(item->valuestring) >= 8) {
                if (strcmp(out->ap_pass, item->valuestring) != 0) reboot = true;
                safe_copy(out->ap_pass, sizeof(out->ap_pass), item->valuestring);
            } else {
                cJSON_Delete(root);
                snprintf(err_buf, err_len, "AP password must be empty (open) or at least 8 characters");
                return false;
            }
        }
        item = cJSON_GetObjectItem(wifi, "sta_ssid");
        if (cJSON_IsString(item)) {
            if (strcmp(out->sta_ssid, item->valuestring) != 0) reboot = true;
            safe_copy(out->sta_ssid, sizeof(out->sta_ssid), item->valuestring);
        }
        item = cJSON_GetObjectItem(wifi, "sta_pass");
        if (cJSON_IsString(item) && strcmp(item->valuestring, "********") != 0) {
            if (strcmp(out->sta_pass, item->valuestring) != 0) reboot = true;
            safe_copy(out->sta_pass, sizeof(out->sta_pass), item->valuestring);
        }
        item = cJSON_GetObjectItem(wifi, "api_pin");
        if (cJSON_IsString(item) && strcmp(item->valuestring, "********") != 0) {
            safe_copy(out->api_pin, sizeof(out->api_pin), item->valuestring);
        }
    }

    cJSON *mic = cJSON_GetObjectItem(root, "mic");
    if (cJSON_IsObject(mic)) {
        item = cJSON_GetObjectItem(mic, "bclk");
        if (cJSON_IsNumber(item)) {
            if (!config_store_is_safe_gpio(item->valueint)) {
                cJSON_Delete(root);
                snprintf(err_buf, err_len, "invalid mic BCLK GPIO");
                return false;
            }
            if (out->mic_bclk != item->valueint) reboot = true;
            out->mic_bclk = item->valueint;
        }
        item = cJSON_GetObjectItem(mic, "ws");
        if (cJSON_IsNumber(item)) {
            if (!config_store_is_safe_gpio(item->valueint)) {
                cJSON_Delete(root);
                snprintf(err_buf, err_len, "invalid mic WS GPIO");
                return false;
            }
            if (out->mic_ws != item->valueint) reboot = true;
            out->mic_ws = item->valueint;
        }
        item = cJSON_GetObjectItem(mic, "din");
        if (cJSON_IsNumber(item)) {
            if (!config_store_is_safe_gpio(item->valueint)) {
                cJSON_Delete(root);
                snprintf(err_buf, err_len, "invalid mic DIN GPIO");
                return false;
            }
            if (out->mic_din != item->valueint) reboot = true;
            out->mic_din = item->valueint;
        }
        item = cJSON_GetObjectItem(mic, "gain_pct");
        if (cJSON_IsNumber(item)) {
            int g = item->valueint;
            if (g < 10) g = 10;
            if (g > 500) g = 500;
            out->mic_gain_pct = g;
        }
    }

    cJSON *sr = cJSON_GetObjectItem(root, "sr");
    if (cJSON_IsObject(sr)) {
        item = cJSON_GetObjectItem(sr, "listen_timeout_ms");
        if (cJSON_IsNumber(item)) {
            int t = item->valueint;
            if (t < 2000) t = 2000;
            if (t > 20000) t = 20000;
            out->listen_timeout_ms = t;
        }
        item = cJSON_GetObjectItem(sr, "min_prob");
        if (cJSON_IsNumber(item)) {
            float p = (float)item->valuedouble;
            if (p < 0.05f) p = 0.05f;
            if (p > 0.99f) p = 0.99f;
            out->min_prob = p;
        }
        item = cJSON_GetObjectItem(sr, "continuous");
        if (cJSON_IsBool(item)) {
            out->continuous = cJSON_IsTrue(item);
        }
        item = cJSON_GetObjectItem(sr, "wake_mode");
        if (cJSON_IsNumber(item)) {
            int wm = item->valueint == 1 ? 1 : 0;
            if (out->wake_mode != wm) reboot = true;
            out->wake_mode = wm;
        }
        item = cJSON_GetObjectItem(sr, "status_led_pin");
        if (cJSON_IsNumber(item)) {
            if (item->valueint == -1 || config_store_is_safe_gpio(item->valueint)) {
                out->status_led_pin = item->valueint;
            }
        }
        item = cJSON_GetObjectItem(sr, "status_led_type");
        if (cJSON_IsString(item)) {
            safe_copy(out->status_led_type, sizeof(out->status_led_type), item->valuestring);
        }
        item = cJSON_GetObjectItem(sr, "buzzer_pin");
        if (cJSON_IsNumber(item)) {
            if (item->valueint == -1 || config_store_is_safe_gpio(item->valueint)) {
                out->buzzer_pin = item->valueint;
            }
        }
        item = cJSON_GetObjectItem(sr, "chime_enabled");
        if (cJSON_IsBool(item)) {
            out->chime_enabled = cJSON_IsTrue(item);
        }
    }

    cJSON *fb = cJSON_GetObjectItem(root, "fb");
    if (cJSON_IsObject(fb)) {
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "rgb_en"))) out->fb.rgb_en = cJSON_IsTrue(item);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "rgb_pin")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.rgb_pin = item->valueint;
        if (cJSON_IsString(item = cJSON_GetObjectItem(fb, "wake_color")) && item->valuestring[0] == '#') safe_copy(out->fb.wake_color, sizeof(out->fb.wake_color), item->valuestring);
        if (cJSON_IsString(item = cJSON_GetObjectItem(fb, "listen_color")) && item->valuestring[0] == '#') safe_copy(out->fb.listen_color, sizeof(out->fb.listen_color), item->valuestring);
        if (cJSON_IsString(item = cJSON_GetObjectItem(fb, "ok_color")) && item->valuestring[0] == '#') safe_copy(out->fb.ok_color, sizeof(out->fb.ok_color), item->valuestring);
        if (cJSON_IsString(item = cJSON_GetObjectItem(fb, "err_color")) && item->valuestring[0] == '#') safe_copy(out->fb.err_color, sizeof(out->fb.err_color), item->valuestring);
        if (cJSON_IsString(item = cJSON_GetObjectItem(fb, "timeout_color")) && item->valuestring[0] == '#') safe_copy(out->fb.timeout_color, sizeof(out->fb.timeout_color), item->valuestring);
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "gpio_en"))) out->fb.gpio_en = cJSON_IsTrue(item);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "gpio_pin")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.gpio_pin = item->valueint;
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "pin_wake")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.pin_wake = item->valueint;
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "pin_listen")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.pin_listen = item->valueint;
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "pin_ok")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.pin_ok = item->valueint;
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "buzzer_en"))) out->fb.buzzer_en = cJSON_IsTrue(item);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "buzzer_pin")) && (item->valueint == -1 || config_store_is_safe_gpio(item->valueint))) out->fb.buzzer_pin = item->valueint;
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "chime_wake"))) out->fb.chime_wake = cJSON_IsTrue(item);
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "chime_ok"))) out->fb.chime_ok = cJSON_IsTrue(item);
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "chime_err"))) out->fb.chime_err = cJSON_IsTrue(item);
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "chime_timeout"))) out->fb.chime_timeout = cJSON_IsTrue(item);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "wake_hz"))) out->fb.wake_hz = item->valueint < 200 ? 200 : (item->valueint > 6000 ? 6000 : item->valueint);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "ok_hz"))) out->fb.ok_hz = item->valueint < 200 ? 200 : (item->valueint > 6000 ? 6000 : item->valueint);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "err_hz"))) out->fb.err_hz = item->valueint < 150 ? 150 : (item->valueint > 6000 ? 6000 : item->valueint);
        if (cJSON_IsNumber(item = cJSON_GetObjectItem(fb, "timeout_hz"))) out->fb.timeout_hz = item->valueint < 150 ? 150 : (item->valueint > 6000 ? 6000 : item->valueint);
        if (cJSON_IsBool(item = cJSON_GetObjectItem(fb, "night_mode"))) out->fb.night_mode = cJSON_IsTrue(item);
        // Keep legacy sr.* mirrored
        out->buzzer_pin = out->fb.buzzer_pin;
        out->chime_enabled = out->fb.buzzer_en;
        if (out->fb.rgb_en && out->fb.rgb_pin >= 0) {
            out->status_led_pin = out->fb.rgb_pin;
            safe_copy(out->status_led_type, sizeof(out->status_led_type), "ws2812");
        } else if (out->fb.gpio_en && out->fb.gpio_pin >= 0) {
            out->status_led_pin = out->fb.gpio_pin;
            safe_copy(out->status_led_type, sizeof(out->status_led_type), "gpio");
        }
    } else if (cJSON_IsObject(sr)) {
        // Legacy config migration: preserve user's existing status_led / buzzer settings cleanly!
        if (strcmp(out->status_led_type, "ws2812") == 0 && out->status_led_pin >= 0) {
            out->fb.rgb_en = true;
            out->fb.rgb_pin = out->status_led_pin;
        } else if (strcmp(out->status_led_type, "gpio") == 0 && out->status_led_pin >= 0) {
            out->fb.rgb_en = false;
            out->fb.gpio_en = true;
            out->fb.gpio_pin = out->status_led_pin;
        } else {
            out->fb.rgb_en = false;
            out->fb.gpio_en = false;
        }
        out->fb.buzzer_en = out->chime_enabled;
        out->fb.buzzer_pin = out->buzzer_pin;
    }

    cJSON *led = cJSON_GetObjectItem(root, "led");
    if (cJSON_IsObject(led)) {
        item = cJSON_GetObjectItem(led, "pin");
        if (cJSON_IsNumber(item) && config_store_is_safe_gpio(item->valueint)) {
            out->led_pin = item->valueint;
        }
        item = cJSON_GetObjectItem(led, "num_leds");
        if (cJSON_IsNumber(item)) {
            int n = item->valueint;
            if (n < 1) n = 1;
            if (n > 300) n = 300;
            out->led_count = n;
        }
        item = cJSON_GetObjectItem(led, "brightness");
        if (cJSON_IsNumber(item)) {
            int b = item->valueint;
            if (b < 0) b = 0;
            if (b > 255) b = 255;
            out->led_brightness = b;
        }
        item = cJSON_GetObjectItem(led, "effect");
        if (cJSON_IsNumber(item)) {
            int e = item->valueint;
            if (e < 0) e = 0;
            if (e > 16) e = 16;
            out->led_effect = e;
        }
        item = cJSON_GetObjectItem(led, "speed");
        if (cJSON_IsNumber(item)) {
            int s = item->valueint;
            if (s < 0) s = 0;
            if (s > 255) s = 255;
            out->led_speed = s;
        }
        item = cJSON_GetObjectItem(led, "intensity");
        if (cJSON_IsNumber(item)) {
            int it = item->valueint;
            if (it < 0) it = 0;
            if (it > 255) it = 255;
            out->led_intensity = it;
        }
        item = cJSON_GetObjectItem(led, "r");
        if (cJSON_IsNumber(item)) out->led_r = item->valueint & 0xFF;
        item = cJSON_GetObjectItem(led, "g");
        if (cJSON_IsNumber(item)) out->led_g = item->valueint & 0xFF;
        item = cJSON_GetObjectItem(led, "b");
        if (cJSON_IsNumber(item)) out->led_b = item->valueint & 0xFF;
        item = cJSON_GetObjectItem(led, "music_sync");
        if (cJSON_IsBool(item)) out->led_music_sync = cJSON_IsTrue(item);
        item = cJSON_GetObjectItem(led, "music_gain");
        if (cJSON_IsNumber(item)) {
            int mg = item->valueint;
            if (mg < 10) mg = 10;
            if (mg > 400) mg = 400;
            out->led_music_gain = mg;
        }
    }

    cJSON *nodes = cJSON_GetObjectItem(root, "nodes");
    if (cJSON_IsArray(nodes)) {
        int nn = cJSON_GetArraySize(nodes);
        if (nn > VS_MAX_NODES) nn = VS_MAX_NODES;
        out->node_count = 0;
        for (int i = 0; i < nn; i++) {
            cJSON *obj = cJSON_GetArrayItem(nodes, i);
            if (!cJSON_IsObject(obj)) continue;
            vs_node_t nd;
            memset(&nd, 0, sizeof(nd));
            cJSON *id = cJSON_GetObjectItem(obj, "id");
            nd.id = (cJSON_IsNumber(id) && id->valueint > 0) ? id->valueint : (i + 1);
            cJSON *nm = cJSON_GetObjectItem(obj, "name");
            safe_copy(nd.name, sizeof(nd.name), (cJSON_IsString(nm) && nm->valuestring[0]) ? nm->valuestring : "Node");
            cJSON *mc = cJSON_GetObjectItem(obj, "mac");
            if (cJSON_IsString(mc) && mc->valuestring[0]) {
                safe_copy(nd.mac, sizeof(nd.mac), mc->valuestring);
            }
            cJSON *dp = cJSON_GetObjectItem(obj, "default_pin");
            nd.default_pin = cJSON_IsNumber(dp) ? dp->valueint : 2;
            if (nd.default_pin < 0 || nd.default_pin > 48) nd.default_pin = 2;
            cJSON *al = cJSON_GetObjectItem(obj, "active_low");
            nd.active_low = cJSON_IsBool(al) && cJSON_IsTrue(al);
            cJSON *bd = cJSON_GetObjectItem(obj, "board");
            if (cJSON_IsString(bd) && (strcmp(bd->valuestring, "esp32") == 0 || strcmp(bd->valuestring, "esp32c3") == 0 || strcmp(bd->valuestring, "esp32s3") == 0 || strcmp(bd->valuestring, "esp8266") == 0)) {
                safe_copy(nd.board, sizeof(nd.board), bd->valuestring);
            } else {
                safe_copy(nd.board, sizeof(nd.board), "esp32s3");
            }
            bool is_classic = (strcmp(nd.board, "esp32") == 0);
            bool is_c3 = (strcmp(nd.board, "esp32c3") == 0);
            bool is_8266 = (strcmp(nd.board, "esp8266") == 0);
            cJSON *rl = cJSON_GetObjectItem(obj, "role");
            if (cJSON_IsString(rl) && (strcmp(rl->valuestring, "relay") == 0 || strcmp(rl->valuestring, "sensor") == 0 ||
                                       strcmp(rl->valuestring, "remote") == 0 || strcmp(rl->valuestring, "multi") == 0)) {
                safe_copy(nd.role, sizeof(nd.role), rl->valuestring);
            } else {
                safe_copy(nd.role, sizeof(nd.role), "relay");
            }
            bool allow_zero_ch = (strcmp(nd.role, "sensor") == 0 || strcmp(nd.role, "remote") == 0);
            cJSON *bm = cJSON_GetObjectItem(obj, "boot_mode");
            nd.boot_mode = (cJSON_IsNumber(bm) && bm->valueint >= 0 && bm->valueint <= 2) ? bm->valueint : 0;
            cJSON *mb = cJSON_GetObjectItem(obj, "master_btn_pin");
            nd.master_btn_pin = cJSON_IsNumber(mb) ? mb->valueint : -1;

            // Parse multi-channel relays + optional push buttons + timer (board-aware GPIO conflict check!)
            cJSON *chs = cJSON_GetObjectItem(obj, "channels");
            if (cJSON_IsArray(chs) && cJSON_GetArraySize(chs) > 0) {
                int nc = cJSON_GetArraySize(chs);
                if (nc > VS_MAX_NODE_CHANNELS) nc = VS_MAX_NODE_CHANNELS;
                int used_pins[VS_MAX_NODE_CHANNELS * 2 + 1];
                int used_n = 0;
                for (int k = 0; k < nc; k++) {
                    cJSON *co = cJSON_GetArrayItem(chs, k);
                    if (!cJSON_IsObject(co)) continue;
                    vs_node_ch_t ch;
                    memset(&ch, 0, sizeof(ch));
                    cJSON *cp = cJSON_GetObjectItem(co, "pin");
                    ch.pin = cJSON_IsNumber(cp) ? cp->valueint : -1;
                    cJSON *cb = cJSON_GetObjectItem(co, "btn_pin");
                    ch.btn_pin = cJSON_IsNumber(cb) ? cb->valueint : -1;
                    cJSON *ct = cJSON_GetObjectItem(co, "timer_s");
                    ch.timer_s = (cJSON_IsNumber(ct) && ct->valueint > 0) ? (ct->valueint > 86400 ? 86400 : ct->valueint) : 0;
                    cJSON *cl = cJSON_GetObjectItem(co, "label");
                    if (cJSON_IsString(cl) && cl->valuestring[0]) {
                        safe_copy(ch.label, sizeof(ch.label), cl->valuestring);
                    } else {
                        snprintf(ch.label, sizeof(ch.label), "Relay %u", (unsigned)((k + 1) % 10));
                    }

                    int max_gpio = is_8266 ? 16 : (is_c3 ? 21 : (is_classic ? 39 : 48));
                    if (ch.pin < 0 || ch.pin > max_gpio) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' CH%d invalid output GPIO %d for %s", nd.name, k + 1, ch.pin, nd.board);
                        return false;
                    }
                    if (!is_classic && !is_c3 && !is_8266 && ch.pin >= 26 && ch.pin <= 37) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' CH%d GPIO %d reserved (26-37)", nd.name, k + 1, ch.pin);
                        return false;
                    }
                    if (is_8266 && ch.pin >= 6 && ch.pin <= 11) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' CH%d GPIO %d flash (6-11) on ESP8266", nd.name, k + 1, ch.pin);
                        return false;
                    }
                    if (is_classic && ((ch.pin >= 6 && ch.pin <= 11) || (ch.pin >= 34 && ch.pin <= 39))) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' CH%d GPIO %d unusable as output on ESP32", nd.name, k + 1, ch.pin);
                        return false;
                    }
                    if (is_c3 && ch.pin >= 12 && ch.pin <= 17) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' CH%d GPIO %d reserved on ESP32-C3 (12-17)", nd.name, k + 1, ch.pin);
                        return false;
                    }
                    for (int u = 0; u < used_n; u++) {
                        if (used_pins[u] == ch.pin) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "GPIO conflict on node '%s': GPIO %d used twice", nd.name, ch.pin);
                            return false;
                        }
                    }
                    used_pins[used_n++] = ch.pin;

                    if (ch.btn_pin != -1) {
                        if (ch.btn_pin < 0 || ch.btn_pin > max_gpio) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "node '%s' CH%d invalid button GPIO %d", nd.name, k + 1, ch.btn_pin);
                            return false;
                        }
                        if (!is_classic && !is_c3 && !is_8266 && ch.btn_pin >= 26 && ch.btn_pin <= 37) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "node '%s' CH%d button GPIO %d reserved (26-37)", nd.name, k + 1, ch.btn_pin);
                            return false;
                        }
                        if ((is_classic || is_8266) && ch.btn_pin >= 6 && ch.btn_pin <= 11) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "node '%s' CH%d button GPIO %d flash (6-11)", nd.name, k + 1, ch.btn_pin);
                            return false;
                        }
                        if (is_c3 && ch.btn_pin >= 12 && ch.btn_pin <= 17) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "node '%s' CH%d button GPIO %d reserved (12-17)", nd.name, k + 1, ch.btn_pin);
                            return false;
                        }
                        for (int u = 0; u < used_n; u++) {
                            if (used_pins[u] == ch.btn_pin) {
                                cJSON_Delete(root);
                                snprintf(err_buf, err_len, "GPIO conflict on node '%s': button GPIO %d already assigned", nd.name, ch.btn_pin);
                                return false;
                            }
                        }
                        used_pins[used_n++] = ch.btn_pin;
                    }
                    nd.channels[nd.channel_count++] = ch;
                }
                if (nd.master_btn_pin != -1) {
                    int max_gpio = is_8266 ? 16 : (is_c3 ? 21 : (is_classic ? 39 : 48));
                    if (nd.master_btn_pin < 0 || nd.master_btn_pin > max_gpio ||
                        (!is_classic && !is_c3 && !is_8266 && nd.master_btn_pin >= 26 && nd.master_btn_pin <= 37) ||
                        ((is_classic || is_8266) && nd.master_btn_pin >= 6 && nd.master_btn_pin <= 11) ||
                        (is_c3 && nd.master_btn_pin >= 12 && nd.master_btn_pin <= 17)) {
                        cJSON_Delete(root);
                        snprintf(err_buf, err_len, "node '%s' invalid/reserved master button GPIO %d", nd.name, nd.master_btn_pin);
                        return false;
                    }
                    for (int u = 0; u < used_n; u++) {
                        if (used_pins[u] == nd.master_btn_pin) {
                            cJSON_Delete(root);
                            snprintf(err_buf, err_len, "GPIO conflict on node '%s': master button GPIO %d already assigned", nd.name, nd.master_btn_pin);
                            return false;
                        }
                    }
                }
                if (nd.channel_count > 0) {
                    nd.default_pin = nd.channels[0].pin;
                }
            } else if (allow_zero_ch) {
                nd.channel_count = 0;
            } else {
                // Legacy single-pin fallback
                nd.channel_count = 1;
                nd.channels[0].pin = nd.default_pin;
                nd.channels[0].btn_pin = -1;
                nd.channels[0].timer_s = 0;
                safe_copy(nd.channels[0].label, sizeof(nd.channels[0].label), "Relay 1");
            }
            out->nodes[out->node_count++] = nd;
        }
    }

    cJSON *scenes = cJSON_GetObjectItem(root, "scenes");
    if (cJSON_IsArray(scenes)) {
        int sn = cJSON_GetArraySize(scenes);
        if (sn > VS_MAX_SCENES) sn = VS_MAX_SCENES;
        out->scene_count = 0;
        for (int i = 0; i < sn; i++) {
            cJSON *so = cJSON_GetArrayItem(scenes, i);
            if (!cJSON_IsObject(so)) continue;
            vs_scene_t sc;
            memset(&sc, 0, sizeof(sc));
            cJSON *sid = cJSON_GetObjectItem(so, "id");
            sc.id = (cJSON_IsNumber(sid) && sid->valueint > 0) ? sid->valueint : (i + 1);
            cJSON *snm = cJSON_GetObjectItem(so, "name");
            safe_copy(sc.name, sizeof(sc.name), (cJSON_IsString(snm) && snm->valuestring[0]) ? snm->valuestring : "Scene");
            cJSON *st_arr = cJSON_GetObjectItem(so, "steps");
            if (cJSON_IsArray(st_arr)) {
                int kn = cJSON_GetArraySize(st_arr);
                if (kn > VS_MAX_SCENE_STEPS) kn = VS_MAX_SCENE_STEPS;
                for (int k = 0; k < kn; k++) {
                    cJSON *sto = cJSON_GetArrayItem(st_arr, k);
                    if (!cJSON_IsObject(sto)) continue;
                    vs_scene_step_t st;
                    memset(&st, 0, sizeof(st));
                    cJSON *f;
                    st.node_id = cJSON_IsNumber(f = cJSON_GetObjectItem(sto, "node_id")) ? f->valueint : 0;
                    if (st.node_id < -1) st.node_id = -1;
                    st.pin = cJSON_IsNumber(f = cJSON_GetObjectItem(sto, "pin")) ? f->valueint : 4;
                    if (st.pin < 0) st.pin = 0;
                    if (st.pin > 48) st.pin = 48;
                    st.op = cJSON_IsNumber(f = cJSON_GetObjectItem(sto, "op")) ? f->valueint : 0;
                    if (st.op < 0 || st.op > 8) st.op = 0;
                    st.val = cJSON_IsNumber(f = cJSON_GetObjectItem(sto, "val")) ? f->valueint : 0;
                    if (st.val < 0) st.val = 0;
                    if (st.val > 10000) st.val = 10000;
                    st.dur = cJSON_IsNumber(f = cJSON_GetObjectItem(sto, "dur")) ? f->valueint : 200;
                    if (st.dur < 20) st.dur = 20;
                    if (st.dur > 10000) st.dur = 10000;
                    sc.steps[sc.step_count++] = st;
                }
            }
            out->scenes[out->scene_count++] = sc;
        }
    }

    cJSON *cmds = cJSON_GetObjectItem(root, "commands");
    if (cJSON_IsArray(cmds)) {
        int n = cJSON_GetArraySize(cmds);
        if (n > VS_MAX_COMMANDS) n = VS_MAX_COMMANDS;
        out->command_count = 0;

        for (int i = 0; i < n; i++) {
            cJSON *obj = cJSON_GetArrayItem(cmds, i);
            if (!cJSON_IsObject(obj)) continue;

            vs_command_t cmd;
            memset(&cmd, 0, sizeof(cmd));

            cJSON *id = cJSON_GetObjectItem(obj, "id");
            cmd.id = (cJSON_IsNumber(id) && id->valueint > 0) ? id->valueint : (i + 1);

            cJSON *phrase = cJSON_GetObjectItem(obj, "phrase");
            if (!cJSON_IsString(phrase) || !config_store_sanitize_phrase(phrase->valuestring, cmd.phrase, sizeof(cmd.phrase))) {
                cJSON_Delete(root);
                snprintf(err_buf, err_len, "command #%d has invalid phrase (use English letters/spaces)", i + 1);
                return false;
            }

            cJSON *en = cJSON_GetObjectItem(obj, "enabled");
            cmd.enabled = cJSON_IsBool(en) ? cJSON_IsTrue(en) : true;

            cJSON *act = cJSON_GetObjectItem(obj, "action");
            if (!parse_action_obj(act, &cmd.action, err_buf, err_len)) {
                cJSON_Delete(root);
                return false;
            }

            // Ensure unique command id
            for (int j = 0; j < out->command_count; j++) {
                if (out->commands[j].id == cmd.id) {
                    cmd.id = out->command_count + 100;
                    break;
                }
            }

            out->commands[out->command_count++] = cmd;
        }
    }

    cJSON_Delete(root);
    if (out_reboot) *out_reboot = reboot;
    return true;
}

static esp_err_t save_to_nvs(const vs_config_t *c)
{
    cJSON *root = config_to_cjson(c);
    char *json_str = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!json_str) return ESP_ERR_NO_MEM;

    size_t len = strlen(json_str) + 1; // include null terminator
    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &h);
    if (err == ESP_OK) {
        // Use NVS blob (supports multi-page values >> 4000 byte nvs_set_str limit)
        err = nvs_set_blob(h, NVS_KEY_BLOB, json_str, len);
        if (err == ESP_OK) {
            // Clean up legacy string key if present to reclaim NVS space
            nvs_erase_key(h, NVS_KEY);
            err = nvs_commit(h);
        }
        nvs_close(h);
    }
    free(json_str);
    return err;
}

esp_err_t config_store_init(void)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }

    load_defaults(&s_cfg);

    nvs_handle_t h;
    esp_err_t err = nvs_open(NVS_NS, NVS_READONLY, &h);
    if (err == ESP_OK) {
        bool loaded = false;
        size_t len = 0;

        // 1) Try new multi-page blob key first
        if (nvs_get_blob(h, NVS_KEY_BLOB, NULL, &len) == ESP_OK && len > 2 && len < 32768) {
            char *buf = (char *)heap_caps_malloc(len + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
            if (!buf) buf = (char *)malloc(len + 1);
            if (buf && nvs_get_blob(h, NVS_KEY_BLOB, buf, &len) == ESP_OK) {
                buf[len] = '\0';
                vs_config_t *parsed = alloc_cfg_psram();
                char err_buf[128] = {0};
                if (parsed && parse_config_json(buf, &s_cfg, parsed, NULL, err_buf, sizeof(err_buf))) {
                    s_cfg = *parsed;
                    loaded = true;
                    ESP_LOGI(TAG, "Loaded config blob from NVS (%d commands, %u bytes)", s_cfg.command_count, (unsigned)len);
                } else {
                    ESP_LOGW(TAG, "Stored config blob invalid (%s), using defaults", err_buf);
                }
                free(parsed);
            }
            free(buf);
        }

        // 2) Fallback to legacy string key (seamless migration from older firmware)
        if (!loaded) {
            len = 0;
            if (nvs_get_str(h, NVS_KEY, NULL, &len) == ESP_OK && len > 2 && len < 16384) {
                char *buf = (char *)malloc(len);
                if (buf && nvs_get_str(h, NVS_KEY, buf, &len) == ESP_OK) {
                    vs_config_t *parsed = alloc_cfg_psram();
                    char err_buf[128] = {0};
                    if (parsed && parse_config_json(buf, &s_cfg, parsed, NULL, err_buf, sizeof(err_buf))) {
                        s_cfg = *parsed;
                        loaded = true;
                        ESP_LOGI(TAG, "Migrated legacy config string from NVS (%d commands)", s_cfg.command_count);
                    } else {
                        ESP_LOGW(TAG, "Stored legacy config invalid (%s), using defaults", err_buf);
                    }
                    free(parsed);
                }
                free(buf);
            }
        }
        nvs_close(h);
    } else {
        ESP_LOGI(TAG, "No saved config found, initializing defaults (%d commands)", s_cfg.command_count);
        save_to_nvs(&s_cfg);
    }

    return ESP_OK;
}

void config_store_get(vs_config_t *out_cfg)
{
    if (!out_cfg) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out_cfg = s_cfg;
    xSemaphoreGive(s_mutex);
}

void config_store_get_status_led(int *out_pin, char *out_type, size_t out_type_len)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (out_pin) *out_pin = s_cfg.status_led_pin;
    if (out_type && out_type_len > 0) {
        safe_copy(out_type, out_type_len, s_cfg.status_led_type);
    }
    xSemaphoreGive(s_mutex);
}

void config_store_get_buzzer(int *out_pin, bool *out_enabled)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    if (out_pin) *out_pin = s_cfg.fb.buzzer_en ? s_cfg.fb.buzzer_pin : s_cfg.buzzer_pin;
    if (out_enabled) *out_enabled = s_cfg.fb.buzzer_en || s_cfg.chime_enabled;
    xSemaphoreGive(s_mutex);
}

void config_store_get_feedback(vs_feedback_t *out_fb)
{
    if (!out_fb) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out_fb = s_cfg.fb;
    xSemaphoreGive(s_mutex);
}

bool config_store_get_scene(int scene_id, vs_scene_t *out_scene)
{
    if (scene_id <= 0 || !out_scene) return false;
    bool found = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (int i = 0; i < s_cfg.scene_count; i++) {
        if (s_cfg.scenes[i].id == scene_id) {
            *out_scene = s_cfg.scenes[i];
            found = true;
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return found;
}

bool config_store_resolve_node(int node_id, char *out_mac, size_t out_mac_len, char *out_name, size_t out_name_len)
{
    if (node_id <= 0) return false;
    bool found = false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    for (int i = 0; i < s_cfg.node_count; i++) {
        if (s_cfg.nodes[i].id == node_id) {
            if (out_mac && out_mac_len > 0) safe_copy(out_mac, out_mac_len, s_cfg.nodes[i].mac);
            if (out_name && out_name_len > 0) safe_copy(out_name, out_name_len, s_cfg.nodes[i].name);
            found = true;
            break;
        }
    }
    xSemaphoreGive(s_mutex);
    return found;
}

void config_store_get_api_pin(char *out_pin, size_t out_len)
{
    if (!out_pin || out_len == 0) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    safe_copy(out_pin, out_len, s_cfg.api_pin);
    xSemaphoreGive(s_mutex);
}

char *config_store_get_json_alloc(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    cJSON *root = config_to_cjson_public(&s_cfg);
    xSemaphoreGive(s_mutex);

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

esp_err_t config_store_save_from_json_str(const char *json_str, bool *out_reboot_required, char *err_buf, size_t err_buf_len)
{
    if (!json_str) return ESP_ERR_INVALID_ARG;
    char local_err[128] = {0};
    if (!err_buf || err_buf_len == 0) {
        err_buf = local_err;
        err_buf_len = sizeof(local_err);
    }

    vs_config_t *next_cfg = alloc_cfg_psram();
    if (!next_cfg) {
        snprintf(err_buf, err_buf_len, "out of memory");
        return ESP_ERR_NO_MEM;
    }

    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool reboot = false;
    bool ok = parse_config_json(json_str, &s_cfg, next_cfg, &reboot, err_buf, err_buf_len);
    if (!ok) {
        xSemaphoreGive(s_mutex);
        free(next_cfg);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = save_to_nvs(next_cfg);
    if (err == ESP_OK) {
        s_cfg = *next_cfg;
        if (out_reboot_required) *out_reboot_required = reboot;
    } else {
        snprintf(err_buf, err_buf_len, "NVS save failed: %s", esp_err_to_name(err));
    }
    xSemaphoreGive(s_mutex);
    free(next_cfg);
    return err;
}

esp_err_t config_store_reset(void)
{
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    load_defaults(&s_cfg);
    esp_err_t err = save_to_nvs(&s_cfg);
    xSemaphoreGive(s_mutex);
    return err;
}

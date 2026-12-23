#include "action_engine.h"

#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_timer.h"
#include "esp_log.h"
#include "led_strip.h"
#include "espnow_bridge.h"
#include "wled_fx.h"

static const char *TAG = "ACTION_ENG";

#define MAX_GPIO_SLOTS 24
#define MAX_LEDC_CH    8
#define MAX_STRIP_SLOTS 4

typedef struct {
    int pin;
    bool initialized;
    bool state;
    esp_timer_handle_t pulse_timer;
} gpio_slot_t;

typedef struct {
    int pin;
    bool used;
    ledc_timer_t timer;
    ledc_channel_t channel;
    int kind; // 1=pwm, 2=servo, 3=buzzer
} ledc_slot_t;

typedef struct {
    int pin;
    int num_leds;
    led_strip_handle_t handle;
} strip_slot_t;

static SemaphoreHandle_t s_mutex = NULL;
static gpio_slot_t s_gpios[MAX_GPIO_SLOTS];
static ledc_slot_t s_ledc[MAX_LEDC_CH];
static strip_slot_t s_strips[MAX_STRIP_SLOTS];
static esp_timer_handle_t s_buzzer_timer = NULL;
static int s_buzzer_ch = -1;

static void pulse_timer_cb(void *arg)
{
    gpio_slot_t *slot = (gpio_slot_t *)arg;
    if (slot && slot->initialized) {
        gpio_set_level((gpio_num_t)slot->pin, 0);
        slot->state = false;
    }
}

static void buzzer_timer_cb(void *arg)
{
    (void)arg;
    if (s_buzzer_ch >= 0) {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)s_buzzer_ch, 0);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)s_buzzer_ch);
    }
}

static gpio_slot_t *get_gpio_slot(int pin)
{
    for (int i = 0; i < MAX_GPIO_SLOTS; i++) {
        if (s_gpios[i].initialized && s_gpios[i].pin == pin) {
            return &s_gpios[i];
        }
    }
    for (int i = 0; i < MAX_GPIO_SLOTS; i++) {
        if (!s_gpios[i].initialized) {
            gpio_config_t io = {
                .pin_bit_mask = 1ULL << pin,
                .mode = GPIO_MODE_OUTPUT,
                .pull_up_en = GPIO_PULLUP_DISABLE,
                .pull_down_en = GPIO_PULLDOWN_DISABLE,
                .intr_type = GPIO_INTR_DISABLE,
            };
            if (gpio_config(&io) != ESP_OK) return NULL;
            s_gpios[i].pin = pin;
            s_gpios[i].initialized = true;
            s_gpios[i].state = false;
            return &s_gpios[i];
        }
    }
    return NULL;
}

static esp_err_t ensure_ledc_timer(ledc_timer_t timer, uint32_t freq_hz, ledc_timer_bit_t res)
{
    ledc_timer_config_t cfg = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .timer_num = timer,
        .duty_resolution = res,
        .freq_hz = freq_hz,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    return ledc_timer_config(&cfg);
}

static ledc_slot_t *get_ledc_slot(int pin, int kind, uint32_t freq_hz)
{
    ledc_timer_t timer = (kind == 1) ? LEDC_TIMER_0 : (kind == 2 ? LEDC_TIMER_1 : LEDC_TIMER_2);
    ledc_timer_bit_t res = (kind == 1) ? LEDC_TIMER_10_BIT : (kind == 2 ? LEDC_TIMER_14_BIT : LEDC_TIMER_10_BIT);

    for (int i = 0; i < MAX_LEDC_CH; i++) {
        if (s_ledc[i].used && s_ledc[i].pin == pin && s_ledc[i].kind == kind) {
            if (kind == 3) {
                ledc_set_freq(LEDC_LOW_SPEED_MODE, timer, freq_hz);
            }
            return &s_ledc[i];
        }
    }

    // Reuse slot if pin was previously configured with a different kind
    int free_idx = -1;
    for (int i = 0; i < MAX_LEDC_CH; i++) {
        if (s_ledc[i].used && s_ledc[i].pin == pin) {
            free_idx = i;
            break;
        }
        if (!s_ledc[i].used && free_idx < 0) {
            free_idx = i;
        }
    }
    if (free_idx < 0) return NULL;

    if (ensure_ledc_timer(timer, freq_hz, res) != ESP_OK) return NULL;

    ledc_channel_config_t ch_cfg = {
        .gpio_num = pin,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = (ledc_channel_t)free_idx,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = timer,
        .duty = 0,
        .hpoint = 0,
    };
    if (ledc_channel_config(&ch_cfg) != ESP_OK) return NULL;

    s_ledc[free_idx].pin = pin;
    s_ledc[free_idx].used = true;
    s_ledc[free_idx].timer = timer;
    s_ledc[free_idx].channel = (ledc_channel_t)free_idx;
    s_ledc[free_idx].kind = kind;
    return &s_ledc[free_idx];
}

static led_strip_handle_t get_strip_handle(int pin, int num_leds)
{
    if (num_leds < 1) num_leds = 1;
    if (num_leds > 64) num_leds = 64;

    for (int i = 0; i < MAX_STRIP_SLOTS; i++) {
        if (s_strips[i].handle && s_strips[i].pin == pin && s_strips[i].num_leds == num_leds) {
            return s_strips[i].handle;
        }
    }
    for (int i = 0; i < MAX_STRIP_SLOTS; i++) {
        if (s_strips[i].handle && s_strips[i].pin == pin && s_strips[i].num_leds != num_leds) {
            led_strip_del(s_strips[i].handle);
            s_strips[i].handle = NULL;
        }
        if (!s_strips[i].handle) {
            led_strip_config_t strip_cfg = {
                .strip_gpio_num = pin,
                .max_leds = (uint32_t)num_leds,
                .color_component_format = LED_STRIP_COLOR_COMPONENT_FMT_GRB,
                .led_model = LED_MODEL_WS2812,
            };
            led_strip_rmt_config_t rmt_cfg = {
                .clk_src = RMT_CLK_SRC_DEFAULT,
                .resolution_hz = 10 * 1000 * 1000,
                .flags.with_dma = false,
            };
            led_strip_handle_t handle = NULL;
            if (led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &handle) != ESP_OK) {
                return NULL;
            }
            s_strips[i].pin = pin;
            s_strips[i].num_leds = num_leds;
            s_strips[i].handle = handle;
            return handle;
        }
    }
    return NULL;
}

esp_err_t action_engine_init(void)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }
    memset(s_gpios, 0, sizeof(s_gpios));
    memset(s_ledc, 0, sizeof(s_ledc));
    memset(s_strips, 0, sizeof(s_strips));

    const esp_timer_create_args_t bz_args = {
        .callback = &buzzer_timer_cb,
        .name = "vs_buzzer",
    };
    esp_timer_create(&bz_args, &s_buzzer_timer);
    return ESP_OK;
}

esp_err_t action_engine_execute(const vs_action_t *a)
{
    if (!a) return ESP_ERR_INVALID_ARG;
    if (strcmp(a->type, "log_only") == 0) {
        ESP_LOGI(TAG, "Action: log_only");
        return ESP_OK;
    }
    if (strcmp(a->type, "espnow") == 0) {
        return espnow_bridge_send_action(a);
    }
    if (strcmp(a->type, "feedback") == 0) {
        action_engine_feedback(a->value);
        return ESP_OK;
    }
    if (strcmp(a->type, "scene") == 0) {
        vs_scene_t sc;
        if (!config_store_get_scene(a->value, &sc)) {
            ESP_LOGW(TAG, "Scene #%d not found", a->value);
            return ESP_ERR_NOT_FOUND;
        }
        ESP_LOGI(TAG, "Executing scene #%d '%s' (%d steps)", sc.id, sc.name, sc.step_count);
        for (int i = 0; i < sc.step_count; i++) {
            const vs_scene_step_t *st = &sc.steps[i];
            vs_action_t sub;
            memset(&sub, 0, sizeof(sub));
            if (st->node_id >= 0) {
                strcpy(sub.type, "espnow");
                sub.node_id = st->node_id;
                sub.pin = st->pin;
                sub.op = (st->op >= 0 && st->op <= 5) ? st->op : 0;
                sub.value = st->val;
                sub.angle = st->val;
                sub.duration_ms = st->dur > 0 ? st->dur : 250;
                espnow_bridge_send_action(&sub);
                if (i + 1 < sc.step_count) vTaskDelay(pdMS_TO_TICKS(35));
            } else {
                // Local hub action
                if (st->op == 6) { // WLED OFF
                    strcpy(sub.type, "wled"); sub.pin = -1; sub.value = 0;
                } else if (st->op == 7) { // WLED ON
                    strcpy(sub.type, "wled"); sub.pin = -1; sub.value = st->val > 0 ? st->val : 160;
                } else if (st->op == 8) { // Beep
                    strcpy(sub.type, "buzzer"); sub.pin = st->pin; sub.freq_hz = st->val > 100 ? st->val : 2000; sub.duration_ms = st->dur > 0 ? st->dur : 150;
                } else if (st->op == 0) {
                    strcpy(sub.type, "gpio_low"); sub.pin = st->pin;
                } else if (st->op == 1) {
                    strcpy(sub.type, "gpio_high"); sub.pin = st->pin;
                } else if (st->op == 2) {
                    strcpy(sub.type, "gpio_toggle"); sub.pin = st->pin;
                } else if (st->op == 3) {
                    strcpy(sub.type, "gpio_pulse"); sub.pin = st->pin; sub.duration_ms = st->dur > 0 ? st->dur : 300;
                } else if (st->op == 4) {
                    strcpy(sub.type, "pwm"); sub.pin = st->pin; sub.value = st->val;
                } else if (st->op == 5) {
                    strcpy(sub.type, "servo"); sub.pin = st->pin; sub.angle = st->val;
                } else {
                    continue;
                }
                action_engine_execute(&sub);
            }
        }
        return ESP_OK;
    }
    bool is_wled = (strcmp(a->type, "wled") == 0);
    if (!(is_wled && a->pin < 0) && !config_store_is_safe_gpio(a->pin)) {
        ESP_LOGW(TAG, "Refused unsafe GPIO %d", a->pin);
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t ret = ESP_OK;
    xSemaphoreTake(s_mutex, portMAX_DELAY);

    if (strcmp(a->type, "gpio_high") == 0 || strcmp(a->type, "gpio_low") == 0 ||
        strcmp(a->type, "gpio_toggle") == 0 || strcmp(a->type, "gpio_pulse") == 0) {
        gpio_slot_t *slot = get_gpio_slot(a->pin);
        if (!slot) {
            ret = ESP_FAIL;
        } else if (strcmp(a->type, "gpio_high") == 0) {
            slot->state = true;
            ret = gpio_set_level((gpio_num_t)a->pin, 1);
            ESP_LOGI(TAG, "GPIO %d -> HIGH", a->pin);
        } else if (strcmp(a->type, "gpio_low") == 0) {
            slot->state = false;
            ret = gpio_set_level((gpio_num_t)a->pin, 0);
            ESP_LOGI(TAG, "GPIO %d -> LOW", a->pin);
        } else if (strcmp(a->type, "gpio_toggle") == 0) {
            slot->state = !slot->state;
            ret = gpio_set_level((gpio_num_t)a->pin, slot->state ? 1 : 0);
            ESP_LOGI(TAG, "GPIO %d -> TOGGLE (%d)", a->pin, slot->state ? 1 : 0);
        } else {
            if (!slot->pulse_timer) {
                esp_timer_create_args_t args = {
                    .callback = &pulse_timer_cb,
                    .arg = slot,
                    .name = "vs_pulse",
                };
                esp_timer_create(&args, &slot->pulse_timer);
            }
            esp_timer_stop(slot->pulse_timer);
            slot->state = true;
            ret = gpio_set_level((gpio_num_t)a->pin, 1);
            int dur = a->duration_ms > 0 ? a->duration_ms : 300;
            esp_timer_start_once(slot->pulse_timer, (uint64_t)dur * 1000ULL);
            ESP_LOGI(TAG, "GPIO %d -> PULSE %dms", a->pin, dur);
        }
    } else if (strcmp(a->type, "pwm") == 0) {
        ledc_slot_t *slot = get_ledc_slot(a->pin, 1, 5000);
        if (!slot) {
            ret = ESP_FAIL;
        } else {
            uint32_t duty = (uint32_t)((a->value * 1023) / 100);
            ledc_set_duty(LEDC_LOW_SPEED_MODE, slot->channel, duty);
            ret = ledc_update_duty(LEDC_LOW_SPEED_MODE, slot->channel);
            ESP_LOGI(TAG, "PWM GPIO %d -> %d%% (duty=%lu)", a->pin, a->value, (unsigned long)duty);
        }
    } else if (strcmp(a->type, "servo") == 0) {
        ledc_slot_t *slot = get_ledc_slot(a->pin, 2, 50);
        if (!slot) {
            ret = ESP_FAIL;
        } else {
            int ang = a->angle < 0 ? 0 : (a->angle > 180 ? 180 : a->angle);
            // 50Hz = 20000us period, 14-bit = 16383 ticks. Map 0..180 deg -> 500..2500 us
            uint32_t pulse_us = 500 + (uint32_t)((ang * 2000) / 180);
            uint32_t duty = (pulse_us * 16383) / 20000;
            ledc_set_duty(LEDC_LOW_SPEED_MODE, slot->channel, duty);
            ret = ledc_update_duty(LEDC_LOW_SPEED_MODE, slot->channel);
            ESP_LOGI(TAG, "SERVO GPIO %d -> %d deg (pulse=%luus)", a->pin, ang, (unsigned long)pulse_us);
        }
    } else if (strcmp(a->type, "buzzer") == 0) {
        int freq = a->freq_hz > 0 ? a->freq_hz : 2000;
        int dur = a->duration_ms > 0 ? a->duration_ms : 200;
        ledc_slot_t *slot = get_ledc_slot(a->pin, 3, (uint32_t)freq);
        if (!slot) {
            ret = ESP_FAIL;
        } else {
            s_buzzer_ch = (int)slot->channel;
            if (s_buzzer_timer) esp_timer_stop(s_buzzer_timer);
            ledc_set_duty(LEDC_LOW_SPEED_MODE, slot->channel, 512);
            ret = ledc_update_duty(LEDC_LOW_SPEED_MODE, slot->channel);
            if (s_buzzer_timer) esp_timer_start_once(s_buzzer_timer, (uint64_t)dur * 1000ULL);
            ESP_LOGI(TAG, "BUZZER GPIO %d -> %dHz %dms", a->pin, freq, dur);
        }
    } else if (strcmp(a->type, "rgb") == 0) {
        wled_fx_state_t st;
        wled_fx_get_state(&st);
        if (a->pin == st.pin) {
            // Route through wled_fx so only one RMT owner uses this GPIO
            st.power = (a->r > 0 || a->g > 0 || a->b > 0);
            st.effect = WLED_FX_SOLID;
            st.brightness = 255;
            st.r = (uint8_t)a->r;
            st.g = (uint8_t)a->g;
            st.b = (uint8_t)a->b;
            if (a->num_leds > 0) st.num_leds = a->num_leds;
            st.music_sync = false;
            wled_fx_set_state(&st);
            ESP_LOGI(TAG, "RGB(WLED) GPIO %d -> #%02X%02X%02X", st.pin, a->r, a->g, a->b);
        } else {
            int n = a->num_leds > 0 ? a->num_leds : 1;
            led_strip_handle_t strip = get_strip_handle(a->pin, n);
            if (!strip) {
                ret = ESP_FAIL;
            } else {
                for (int i = 0; i < n; i++) {
                    led_strip_set_pixel(strip, (uint32_t)i, (uint32_t)a->r, (uint32_t)a->g, (uint32_t)a->b);
                }
                ret = led_strip_refresh(strip);
                ESP_LOGI(TAG, "RGB GPIO %d (%d LEDs) -> #%02X%02X%02X", a->pin, n, a->r, a->g, a->b);
            }
        }
    } else if (is_wled) {
        wled_fx_state_t st;
        wled_fx_get_state(&st);
        if (a->pin >= 0) st.pin = a->pin;
        if (a->num_leds > 0) st.num_leds = a->num_leds;
        st.power = (a->value > 0);
        if (a->value > 0) {
            st.brightness = (uint8_t)(a->value > 255 ? 255 : a->value);
        }
        st.effect = (uint8_t)(a->effect >= 0 && a->effect < WLED_FX_COUNT ? a->effect : 0);
        st.speed = (uint8_t)(a->speed > 0 ? a->speed : 128);
        st.intensity = (uint8_t)(a->intensity > 0 ? a->intensity : 128);
        if (a->r > 0 || a->g > 0 || a->b > 0) {
            st.r = (uint8_t)a->r;
            st.g = (uint8_t)a->g;
            st.b = (uint8_t)a->b;
        }
        st.music_sync = a->music_sync;
        wled_fx_set_state(&st);
        ESP_LOGI(TAG, "WLED GPIO %d (%d LEDs) -> fx=%s bri=%d music=%d",
                 st.pin, st.num_leds, wled_fx_effect_name(st.effect), st.brightness, st.music_sync ? 1 : 0);
    } else {
        ESP_LOGW(TAG, "Unknown action type: %s", a->type);
        ret = ESP_ERR_NOT_SUPPORTED;
    }

    xSemaphoreGive(s_mutex);
    return ret;
}

esp_err_t action_engine_test_json(const char *action_json, char *err_buf, size_t err_buf_len)
{
    cJSON *act = cJSON_Parse(action_json);
    if (!act) {
        if (err_buf) snprintf(err_buf, err_buf_len, "invalid action JSON");
        return ESP_ERR_INVALID_ARG;
    }
    vs_action_t a;
    memset(&a, 0, sizeof(a));
    cJSON *t = cJSON_GetObjectItem(act, "type");
    if (!cJSON_IsString(t)) {
        cJSON_Delete(act);
        if (err_buf) snprintf(err_buf, err_buf_len, "missing action type");
        return ESP_ERR_INVALID_ARG;
    }
    strncpy(a.type, t->valuestring, sizeof(a.type) - 1);
    bool is_wled = (strcmp(a.type, "wled") == 0);
    cJSON *v;
    a.pin = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "pin")) ? v->valueint : -1;
    a.value = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "value")) ? v->valueint : (is_wled ? 160 : 100);
    a.angle = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "angle")) ? v->valueint : 90;
    a.freq_hz = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "freq_hz")) ? v->valueint : 2000;
    a.duration_ms = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "duration_ms")) ? v->valueint : 200;
    a.r = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "r")) ? v->valueint : 0;
    a.g = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "g")) ? v->valueint : 0;
    a.b = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "b")) ? v->valueint : 0;
    a.num_leds = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "num_leds")) ? v->valueint : (is_wled ? 0 : 1);
    a.effect = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "effect")) ? v->valueint : 0;
    a.speed = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "speed")) ? v->valueint : 128;
    a.intensity = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "intensity")) ? v->valueint : 128;
    a.music_sync = cJSON_IsBool(v = cJSON_GetObjectItem(act, "music_sync")) && cJSON_IsTrue(v);
    a.op = cJSON_IsNumber(v = cJSON_GetObjectItem(act, "op")) ? v->valueint : 1;
    a.node_id = (cJSON_IsNumber(v = cJSON_GetObjectItem(act, "node_id")) && v->valueint > 0) ? v->valueint : 0;
    if (cJSON_IsString(v = cJSON_GetObjectItem(act, "mac")) && v->valuestring[0]) {
        strncpy(a.mac, v->valuestring, sizeof(a.mac) - 1);
    }
    cJSON_Delete(act);

    esp_err_t err = action_engine_execute(&a);
    if (err != ESP_OK && err_buf) {
        snprintf(err_buf, err_buf_len, "action failed: %s", esp_err_to_name(err));
    }
    return err;
}

static volatile bool s_chime_busy = false;

static void chime_task(void *arg)
{
    int packed = (int)(intptr_t)arg;
    int pattern = packed & 0xFF;
    int pin = (packed >> 8) & 0xFF;
    vs_action_t b;
    memset(&b, 0, sizeof(b));
    strcpy(b.type, "buzzer");
    b.pin = pin;
    if (pattern == 1) { // wake: single crisp high chirp
        b.freq_hz = 1950; b.duration_ms = 65;
        action_engine_execute(&b);
    } else if (pattern == 2) { // command OK: rising double beep
        b.freq_hz = 1900; b.duration_ms = 55;
        action_engine_execute(&b);
        vTaskDelay(pdMS_TO_TICKS(80));
        b.freq_hz = 2500; b.duration_ms = 65;
        action_engine_execute(&b);
    } else if (pattern == 3) { // error / low_conf: short low tone
        b.freq_hz = 620; b.duration_ms = 110;
        action_engine_execute(&b);
    }
    s_chime_busy = false;
    vTaskDelete(NULL);
}

void action_engine_chime(int pattern)
{
    int bpin = -1;
    bool en = false;
    config_store_get_buzzer(&bpin, &en);
    if (!en || bpin < 0 || !config_store_is_safe_gpio(bpin)) return;
    if (s_chime_busy) return;
    s_chime_busy = true;
    int packed = ((bpin & 0xFF) << 8) | (pattern & 0xFF);
    if (xTaskCreate(chime_task, "vs_chime", 3072, (void *)(intptr_t)packed, 3, NULL) != pdPASS) {
        s_chime_busy = false;
    }
}

static volatile uint32_t s_fb_seq = 0;

static void parse_hex_rgb(const char *hex, bool night, uint8_t *r, uint8_t *g, uint8_t *b)
{
    unsigned int rv = 0, gv = 0, bv = 0;
    if (hex && hex[0] == '#' && strlen(hex) >= 7) {
        sscanf(hex + 1, "%2x%2x%2x", &rv, &gv, &bv);
    }
    float scale = night ? 0.20f : 0.45f;
    *r = (uint8_t)((float)rv * scale);
    *g = (uint8_t)((float)gv * scale);
    *b = (uint8_t)((float)bv * scale);
}

static void fb_set_rgb(const vs_feedback_t *fb, const char *hex)
{
    if (!fb->rgb_en || fb->rgb_pin < 0 || !config_store_is_safe_gpio(fb->rgb_pin)) return;
    if (wled_fx_is_pin_active(fb->rgb_pin)) return;
    vs_action_t a;
    memset(&a, 0, sizeof(a));
    strcpy(a.type, "rgb");
    a.pin = fb->rgb_pin;
    a.num_leds = 1;
    if (hex) parse_hex_rgb(hex, fb->night_mode, (uint8_t *)&a.r, (uint8_t *)&a.g, (uint8_t *)&a.b);
    action_engine_execute(&a);
}

static void fb_set_gpio(int pin, bool on)
{
    if (pin < 0 || !config_store_is_safe_gpio(pin)) return;
    vs_action_t a;
    memset(&a, 0, sizeof(a));
    strcpy(a.type, on ? "gpio_high" : "gpio_low");
    a.pin = pin;
    action_engine_execute(&a);
}

static void fb_beep(const vs_feedback_t *fb, int freq_hz, int dur_ms)
{
    if (!fb->buzzer_en || fb->night_mode || fb->buzzer_pin < 0 || !config_store_is_safe_gpio(fb->buzzer_pin)) return;
    vs_action_t b;
    memset(&b, 0, sizeof(b));
    strcpy(b.type, "buzzer");
    b.pin = fb->buzzer_pin;
    b.freq_hz = freq_hz;
    b.duration_ms = dur_ms;
    action_engine_execute(&b);
}

static void feedback_task(void *arg)
{
    uint32_t packed = (uint32_t)(uintptr_t)arg;
    int state = (int)(packed & 0xFF);
    uint32_t my_seq = (packed >> 8);
    vs_feedback_t fb;
    config_store_get_feedback(&fb);

    bool g_en = fb.gpio_en && fb.gpio_pin >= 0;

    if (state == FB_IDLE) {
        fb_set_rgb(&fb, NULL);
        if (g_en) fb_set_gpio(fb.gpio_pin, false);
        fb_set_gpio(fb.pin_wake, false);
        fb_set_gpio(fb.pin_listen, false);
        fb_set_gpio(fb.pin_ok, false);
    } else if (state == FB_WAKE) {
        fb_set_rgb(&fb, fb.wake_color);
        if (g_en) fb_set_gpio(fb.gpio_pin, true);
        fb_set_gpio(fb.pin_wake, true);
        fb_set_gpio(fb.pin_listen, false);
        fb_set_gpio(fb.pin_ok, false);
        if (fb.chime_wake) fb_beep(&fb, fb.wake_hz, 65);
        vTaskDelay(pdMS_TO_TICKS(180));
        if ((s_fb_seq & 0xFFFFFFU) == my_seq) {
            // Transition smoothly to Listening state!
            fb_set_rgb(&fb, fb.listen_color);
            fb_set_gpio(fb.pin_wake, false);
            fb_set_gpio(fb.pin_listen, true);
        }
    } else if (state == FB_LISTEN) {
        fb_set_rgb(&fb, fb.listen_color);
        if (g_en) fb_set_gpio(fb.gpio_pin, true);
        fb_set_gpio(fb.pin_wake, false);
        fb_set_gpio(fb.pin_listen, true);
        fb_set_gpio(fb.pin_ok, false);
    } else if (state == FB_OK) {
        fb_set_rgb(&fb, fb.ok_color);
        if (g_en) fb_set_gpio(fb.gpio_pin, true);
        fb_set_gpio(fb.pin_ok, true);
        if (fb.chime_ok) {
            fb_beep(&fb, fb.ok_hz, 55);
            vTaskDelay(pdMS_TO_TICKS(75));
            if ((s_fb_seq & 0xFFFFFFU) == my_seq) fb_beep(&fb, fb.ok_hz + 350, 65);
        }
        vTaskDelay(pdMS_TO_TICKS(320));
        if ((s_fb_seq & 0xFFFFFFU) == my_seq) {
            fb_set_gpio(fb.pin_ok, false);
        }
    } else if (state == FB_ERROR) {
        fb_set_rgb(&fb, fb.err_color);
        if (fb.chime_err) fb_beep(&fb, fb.err_hz, 110);
        for (int k = 0; k < 3; k++) {
            if ((s_fb_seq & 0xFFFFFFU) != my_seq) break;
            if (g_en) fb_set_gpio(fb.gpio_pin, (k % 2) == 0);
            fb_set_rgb(&fb, (k % 2) == 0 ? fb.err_color : NULL);
            vTaskDelay(pdMS_TO_TICKS(90));
        }
        if ((s_fb_seq & 0xFFFFFFU) == my_seq) {
            fb_set_rgb(&fb, fb.listen_color);
            if (g_en) fb_set_gpio(fb.gpio_pin, true);
        }
    } else if (state == FB_TIMEOUT) {
        fb_set_rgb(&fb, fb.timeout_color);
        if (fb.chime_timeout) fb_beep(&fb, fb.timeout_hz, 100);
        vTaskDelay(pdMS_TO_TICKS(350));
        if ((s_fb_seq & 0xFFFFFFU) == my_seq) {
            fb_set_rgb(&fb, NULL);
            if (g_en) fb_set_gpio(fb.gpio_pin, false);
            fb_set_gpio(fb.pin_wake, false);
            fb_set_gpio(fb.pin_listen, false);
            fb_set_gpio(fb.pin_ok, false);
        }
    }
    vTaskDelete(NULL);
}

void action_engine_feedback(int state)
{
    uint32_t seq = (++s_fb_seq) & 0xFFFFFFU;
    uint32_t packed = (seq << 8) | ((uint32_t)state & 0xFFU);
    xTaskCreate(feedback_task, "vs_fb", 3584, (void *)(uintptr_t)packed, 3, NULL);
}

void action_engine_status_feedback(int mode)
{
    int mapped = (mode == 1) ? FB_LISTEN : (mode == 2 ? FB_OK : FB_IDLE);
    action_engine_feedback(mapped);
}

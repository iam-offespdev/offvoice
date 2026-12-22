#include "wled_fx.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "led_strip.h"
#include "cJSON.h"

#include "config_store.h"
#include "mic_i2s.h"

static const char *TAG = "WLED_FX";

static const char *s_effect_names[WLED_FX_COUNT] = {
    "Solid",
    "Blink",
    "Breathe",
    "Color Wipe",
    "Rainbow",
    "Rainbow Cycle",
    "Theater Chase",
    "Scanner",
    "Comet",
    "Fire 2012",
    "Sparkle",
    "Twinkle",
    "Color Waves",
    "Music: VU Meter",
    "Music: Bass Pulse",
    "Music: Freq Spectrum",
    "Music: Beat Strobe"
};

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} rgb_t;

static SemaphoreHandle_t s_mutex = NULL;
static wled_fx_state_t s_state = {
    .power = false,
    .pin = 48,
    .num_leds = 1,
    .brightness = 128,
    .effect = WLED_FX_RAINBOW,
    .speed = 128,
    .intensity = 128,
    .r = 0,
    .g = 255,
    .b = 136,
    .r2 = 0,
    .g2 = 100,
    .b2 = 255,
    .music_sync = false,
    .music_gain = 100,
};

static led_strip_handle_t s_strip = NULL;
static int s_hw_pin = -1;
static int s_hw_leds = 0;

static rgb_t s_pixels[WLED_FX_MAX_LEDS];
static uint8_t s_heat[WLED_FX_MAX_LEDS];
static uint32_t s_step = 0;
static int s_vu_peak = 0;
static int s_vu_peak_hold = 0;
static uint8_t s_beat_flash = 0;

// Fast 8-bit sine approximation (0..255 -> 0..255)
static uint8_t sin8(uint8_t x)
{
    float rad = ((float)x / 255.0f) * 6.2831853f;
    float s = (sinf(rad) + 1.0f) * 127.5f;
    if (s < 0.0f) s = 0.0f;
    if (s > 255.0f) s = 255.0f;
    return (uint8_t)s;
}

static uint8_t scale8(uint8_t v, uint8_t scale)
{
    return (uint8_t)(((uint16_t)v * (uint16_t)scale) >> 8);
}

static rgb_t color_wheel(uint8_t pos)
{
    rgb_t c;
    pos = 255 - pos;
    if (pos < 85) {
        c.r = 255 - pos * 3;
        c.g = 0;
        c.b = pos * 3;
    } else if (pos < 170) {
        pos -= 85;
        c.r = 0;
        c.g = pos * 3;
        c.b = 255 - pos * 3;
    } else {
        pos -= 170;
        c.r = pos * 3;
        c.g = 255 - pos * 3;
        c.b = 0;
    }
    return c;
}

static rgb_t color_blend(rgb_t a, rgb_t b, uint8_t mix)
{
    rgb_t out;
    uint16_t inv = 255 - mix;
    out.r = (uint8_t)(((uint16_t)a.r * inv + (uint16_t)b.r * mix) >> 8);
    out.g = (uint8_t)(((uint16_t)a.g * inv + (uint16_t)b.g * mix) >> 8);
    out.b = (uint8_t)(((uint16_t)a.b * inv + (uint16_t)b.b * mix) >> 8);
    return out;
}

static rgb_t heat_color(uint8_t temp)
{
    rgb_t c;
    uint8_t t192 = (uint8_t)(((uint16_t)temp * 191) / 255);
    uint8_t heatramp = (t192 & 0x3F) << 2;
    if (t192 > 0x80) {
        c.r = 255;
        c.g = 255;
        c.b = heatramp;
    } else if (t192 > 0x40) {
        c.r = 255;
        c.g = heatramp;
        c.b = 0;
    } else {
        c.r = heatramp;
        c.g = 0;
        c.b = 0;
    }
    return c;
}

static void fade_all(int n, uint8_t fade_by)
{
    uint8_t keep = 255 - fade_by;
    for (int i = 0; i < n; i++) {
        s_pixels[i].r = scale8(s_pixels[i].r, keep);
        s_pixels[i].g = scale8(s_pixels[i].g, keep);
        s_pixels[i].b = scale8(s_pixels[i].b, keep);
    }
}

static void fill_solid(int n, rgb_t c)
{
    for (int i = 0; i < n; i++) {
        s_pixels[i] = c;
    }
}

static void ensure_strip_hw(int pin, int num_leds)
{
    if (!config_store_is_safe_gpio(pin)) return;
    if (num_leds < 1) num_leds = 1;
    if (num_leds > WLED_FX_MAX_LEDS) num_leds = WLED_FX_MAX_LEDS;

    if (s_strip && s_hw_pin == pin && s_hw_leds == num_leds) {
        return;
    }

    if (s_strip) {
        led_strip_clear(s_strip);
        led_strip_refresh(s_strip);
        led_strip_del(s_strip);
        s_strip = NULL;
        s_hw_pin = -1;
        s_hw_leds = 0;
    }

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
    if (led_strip_new_rmt_device(&strip_cfg, &rmt_cfg, &s_strip) == ESP_OK) {
        s_hw_pin = pin;
        s_hw_leds = num_leds;
        memset(s_pixels, 0, sizeof(s_pixels));
        memset(s_heat, 0, sizeof(s_heat));
        ESP_LOGI(TAG, "LED strip configured on GPIO %d (%d LEDs)", pin, num_leds);
    } else {
        ESP_LOGE(TAG, "Failed to create RMT strip on GPIO %d", pin);
    }
}

static uint8_t apply_music_gain(uint8_t val, int gain_pct)
{
    int scaled = ((int)val * gain_pct) / 100;
    if (scaled < 0) scaled = 0;
    if (scaled > 255) scaled = 255;
    return (uint8_t)scaled;
}

static void render_frame(const wled_fx_state_t *st)
{
    int n = st->num_leds;
    if (n < 1) n = 1;
    if (n > WLED_FX_MAX_LEDS) n = WLED_FX_MAX_LEDS;

    if (!st->power || st->brightness == 0) {
        fill_solid(n, (rgb_t){0, 0, 0});
        return;
    }

    mic_audio_bands_t bands = {0};
    mic_i2s_get_audio_bands(&bands);
    uint8_t vol = apply_music_gain(bands.vol, st->music_gain);
    uint8_t bass = apply_music_gain(bands.bass, st->music_gain);
    uint8_t mid = apply_music_gain(bands.mid, st->music_gain);
    uint8_t treb = apply_music_gain(bands.treble, st->music_gain);
    if (bands.beat) {
        s_beat_flash = 255;
    } else if (s_beat_flash > 18) {
        s_beat_flash -= 18;
    } else {
        s_beat_flash = 0;
    }

    rgb_t c1 = {st->r, st->g, st->b};
    rgb_t c2 = {st->r2, st->g2, st->b2};
    uint32_t speed_step = 1 + ((uint32_t)st->speed >> 4);
    s_step += speed_step;

    switch (st->effect) {
    case WLED_FX_SOLID:
        fill_solid(n, c1);
        break;

    case WLED_FX_BLINK: {
        bool on = ((s_step >> 6) & 1) == 0;
        fill_solid(n, on ? c1 : (rgb_t){0, 0, 0});
        break;
    }

    case WLED_FX_BREATHE: {
        uint8_t b = sin8((uint8_t)(s_step >> 2));
        rgb_t c = {scale8(c1.r, b), scale8(c1.g, b), scale8(c1.b, b)};
        fill_solid(n, c);
        break;
    }

    case WLED_FX_WIPE: {
        int cycle = n * 2;
        int pos = (int)((s_step >> 3) % (uint32_t)cycle);
        for (int i = 0; i < n; i++) {
            if (pos < n) {
                s_pixels[i] = (i <= pos) ? c1 : c2;
            } else {
                s_pixels[i] = (i <= (pos - n)) ? c2 : c1;
            }
        }
        break;
    }

    case WLED_FX_RAINBOW: {
        rgb_t c = color_wheel((uint8_t)(s_step >> 2));
        fill_solid(n, c);
        break;
    }

    case WLED_FX_RAINBOW_CYCLE: {
        uint8_t base = (uint8_t)(s_step >> 2);
        for (int i = 0; i < n; i++) {
            uint8_t hue = (uint8_t)(base + (i * 256) / n);
            s_pixels[i] = color_wheel(hue);
        }
        break;
    }

    case WLED_FX_THEATER_CHASE: {
        int q = (int)((s_step >> 4) % 3);
        for (int i = 0; i < n; i++) {
            s_pixels[i] = ((i % 3) == q) ? c1 : (rgb_t){0, 0, 0};
        }
        break;
    }

    case WLED_FX_SCANNER: {
        fade_all(n, 36 + (st->intensity >> 3));
        if (n == 1) {
            s_pixels[0] = c1;
        } else {
            int span = (n - 1) * 2;
            int p = (int)((s_step >> 3) % (uint32_t)span);
            int idx = (p < n) ? p : (span - p);
            s_pixels[idx] = c1;
        }
        break;
    }

    case WLED_FX_COMET: {
        fade_all(n, 48);
        int idx = (int)((s_step >> 3) % (uint32_t)n);
        s_pixels[idx] = c1;
        if (idx > 0) s_pixels[idx - 1] = color_blend(s_pixels[idx - 1], c2, 160);
        break;
    }

    case WLED_FX_FIRE2012: {
        int cooling = 20 + (st->intensity / 4);
        int sparking = 50 + (st->intensity / 2);
        for (int i = 0; i < n; i++) {
            int cooldown = (int)(esp_random() % (uint32_t)(((cooling * 10) / n) + 2));
            s_heat[i] = (s_heat[i] > cooldown) ? (s_heat[i] - (uint8_t)cooldown) : 0;
        }
        for (int k = n - 1; k >= 2; k--) {
            s_heat[k] = (uint8_t)((s_heat[k - 1] + s_heat[k - 2] + s_heat[k - 2]) / 3);
        }
        if ((int)(esp_random() & 0xFF) < sparking) {
            int y = (int)(esp_random() % (uint32_t)(n < 7 ? n : 7));
            int nh = s_heat[y] + 160 + (int)(esp_random() % 95);
            s_heat[y] = (nh > 255) ? 255 : (uint8_t)nh;
        }
        for (int j = 0; j < n; j++) {
            s_pixels[j] = heat_color(s_heat[j]);
        }
        break;
    }

    case WLED_FX_SPARKLE: {
        fade_all(n, 40);
        if ((esp_random() & 0xFF) < (80 + (st->intensity >> 1))) {
            int idx = (int)(esp_random() % (uint32_t)n);
            s_pixels[idx] = (rgb_t){255, 255, 255};
        }
        break;
    }

    case WLED_FX_TWINKLE: {
        fade_all(n, 20);
        if ((esp_random() & 0xFF) < (45 + (st->intensity >> 2))) {
            int idx = (int)(esp_random() % (uint32_t)n);
            s_pixels[idx] = color_wheel((uint8_t)(esp_random() & 0xFF));
        }
        break;
    }

    case WLED_FX_COLOR_WAVES: {
        uint8_t t = (uint8_t)(s_step >> 2);
        for (int i = 0; i < n; i++) {
            uint8_t w = sin8((uint8_t)(t + i * (16 + (st->intensity >> 4))));
            s_pixels[i] = color_blend(c1, c2, w);
        }
        break;
    }

    case WLED_FX_MUSIC_VU: {
        int lit = (vol * n) / 255;
        if (lit > s_vu_peak) {
            s_vu_peak = lit;
            s_vu_peak_hold = 18;
        } else if (s_vu_peak_hold > 0) {
            s_vu_peak_hold--;
        } else if (s_vu_peak > 0) {
            s_vu_peak--;
        }
        for (int i = 0; i < n; i++) {
            if (i < lit) {
                uint8_t ratio = (uint8_t)((i * 255) / (n > 1 ? n - 1 : 1));
                if (ratio < 140) {
                    s_pixels[i] = (rgb_t){0, 255, 80};
                } else if (ratio < 210) {
                    s_pixels[i] = (rgb_t){255, 190, 0};
                } else {
                    s_pixels[i] = (rgb_t){255, 30, 30};
                }
            } else {
                s_pixels[i] = (rgb_t){0, 0, 0};
            }
        }
        if (s_vu_peak > 0 && s_vu_peak <= n) {
            s_pixels[s_vu_peak - 1] = (rgb_t){255, 255, 255};
        }
        break;
    }

    case WLED_FX_MUSIC_BASS_PULSE: {
        fade_all(n, 32);
        uint8_t lvl = bass > s_beat_flash ? bass : s_beat_flash;
        rgb_t base = color_wheel((uint8_t)((s_step >> 3) + (bass >> 1)));
        rgb_t pulse = {scale8(base.r, lvl), scale8(base.g, lvl), scale8(base.b, lvl)};
        int mid_idx = n / 2;
        int spread = (lvl * (n + 1)) / 510;
        for (int i = 0; i < n; i++) {
            int d = abs(i - mid_idx);
            if (d <= spread) {
                s_pixels[i] = pulse;
            }
        }
        break;
    }

    case WLED_FX_MUSIC_SPECTRUM: {
        int third = n / 3;
        if (third < 1) third = 1;
        for (int i = 0; i < n; i++) {
            if (i < third) {
                s_pixels[i] = (rgb_t){bass, scale8(bass, 40), 0};
            } else if (i < third * 2) {
                s_pixels[i] = (rgb_t){0, mid, scale8(mid, 120)};
            } else {
                s_pixels[i] = (rgb_t){scale8(treb, 80), scale8(treb, 120), treb};
            }
        }
        break;
    }

    case WLED_FX_MUSIC_BEAT_STROBE: {
        rgb_t c = {scale8(c1.r, s_beat_flash), scale8(c1.g, s_beat_flash), scale8(c1.b, s_beat_flash)};
        fill_solid(n, c);
        break;
    }

    default:
        fill_solid(n, c1);
        break;
    }

    // If music_sync is enabled on a standard non-music effect, modulate with audio energy
    if (st->music_sync && st->effect < WLED_FX_MUSIC_VU) {
        uint8_t mod = (uint8_t)(48 + ((uint16_t)vol * 207) / 255);
        for (int i = 0; i < n; i++) {
            s_pixels[i].r = scale8(s_pixels[i].r, mod);
            s_pixels[i].g = scale8(s_pixels[i].g, mod);
            s_pixels[i].b = scale8(s_pixels[i].b, mod);
        }
        if (bands.beat) {
            s_step += 8;
        }
    }
}

static void wled_fx_task(void *arg)
{
    (void)arg;
    while (1) {
        wled_fx_state_t st;
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        st = s_state;
        xSemaphoreGive(s_mutex);

        ensure_strip_hw(st.pin, st.num_leds);
        render_frame(&st);

        if (s_strip && s_hw_leds > 0) {
            int n = st.num_leds < s_hw_leds ? st.num_leds : s_hw_leds;
            uint8_t bri = st.power ? st.brightness : 0;
            for (int i = 0; i < n; i++) {
                uint8_t r = scale8(s_pixels[i].r, bri);
                uint8_t g = scale8(s_pixels[i].g, bri);
                uint8_t b = scale8(s_pixels[i].b, bri);
                led_strip_set_pixel(s_strip, (uint32_t)i, r, g, b);
            }
            led_strip_refresh(s_strip);
        }

        vTaskDelay(pdMS_TO_TICKS(25)); // ~40 FPS
    }
}

esp_err_t wled_fx_init(const wled_fx_state_t *initial_state)
{
    if (!s_mutex) {
        s_mutex = xSemaphoreCreateMutex();
    }
    if (initial_state) {
        xSemaphoreTake(s_mutex, portMAX_DELAY);
        s_state = *initial_state;
        if (s_state.num_leds < 1) s_state.num_leds = 1;
        if (s_state.num_leds > WLED_FX_MAX_LEDS) s_state.num_leds = WLED_FX_MAX_LEDS;
        if (s_state.effect >= WLED_FX_COUNT) s_state.effect = WLED_FX_SOLID;
        xSemaphoreGive(s_mutex);
    }

    BaseType_t ok = xTaskCreatePinnedToCore(wled_fx_task, "wled_fx", 4096, NULL, 3, NULL, 0);
    if (ok != pdPASS) {
        ESP_LOGE(TAG, "Failed to start wled_fx task");
        return ESP_FAIL;
    }
    ESP_LOGI(TAG, "WLED FX engine started (GPIO=%d, LEDs=%d, power=%d)", s_state.pin, s_state.num_leds, s_state.power);
    return ESP_OK;
}

void wled_fx_set_state(const wled_fx_state_t *state)
{
    if (!state || !s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_state = *state;
    if (s_state.num_leds < 1) s_state.num_leds = 1;
    if (s_state.num_leds > WLED_FX_MAX_LEDS) s_state.num_leds = WLED_FX_MAX_LEDS;
    if (s_state.effect >= WLED_FX_COUNT) s_state.effect = WLED_FX_SOLID;
    if (s_state.music_gain < 10) s_state.music_gain = 10;
    if (s_state.music_gain > 400) s_state.music_gain = 400;
    xSemaphoreGive(s_mutex);
}

void wled_fx_get_state(wled_fx_state_t *out)
{
    if (!out || !s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    *out = s_state;
    xSemaphoreGive(s_mutex);
}

void wled_fx_set_power(bool power)
{
    if (!s_mutex) return;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    s_state.power = power;
    xSemaphoreGive(s_mutex);
}

bool wled_fx_is_pin_active(int pin)
{
    if (!s_mutex) return false;
    xSemaphoreTake(s_mutex, portMAX_DELAY);
    bool active = s_state.power && (s_state.pin == pin);
    xSemaphoreGive(s_mutex);
    return active;
}

const char *wled_fx_effect_name(int effect_id)
{
    if (effect_id < 0 || effect_id >= WLED_FX_COUNT) return "Unknown";
    return s_effect_names[effect_id];
}

char *wled_fx_get_state_json_alloc(void)
{
    wled_fx_state_t st;
    wled_fx_get_state(&st);
    mic_audio_bands_t bands = {0};
    mic_i2s_get_audio_bands(&bands);

    cJSON *root = cJSON_CreateObject();
    cJSON_AddBoolToObject(root, "power", st.power);
    cJSON_AddNumberToObject(root, "pin", st.pin);
    cJSON_AddNumberToObject(root, "num_leds", st.num_leds);
    cJSON_AddNumberToObject(root, "brightness", st.brightness);
    cJSON_AddNumberToObject(root, "effect", st.effect);
    cJSON_AddStringToObject(root, "effect_name", wled_fx_effect_name(st.effect));
    cJSON_AddNumberToObject(root, "speed", st.speed);
    cJSON_AddNumberToObject(root, "intensity", st.intensity);
    cJSON_AddNumberToObject(root, "r", st.r);
    cJSON_AddNumberToObject(root, "g", st.g);
    cJSON_AddNumberToObject(root, "b", st.b);
    cJSON_AddNumberToObject(root, "r2", st.r2);
    cJSON_AddNumberToObject(root, "g2", st.g2);
    cJSON_AddNumberToObject(root, "b2", st.b2);
    cJSON_AddBoolToObject(root, "music_sync", st.music_sync);
    cJSON_AddNumberToObject(root, "music_gain", st.music_gain);

    cJSON *audio = cJSON_AddObjectToObject(root, "audio");
    cJSON_AddNumberToObject(audio, "vol", bands.vol);
    cJSON_AddNumberToObject(audio, "bass", bands.bass);
    cJSON_AddNumberToObject(audio, "mid", bands.mid);
    cJSON_AddNumberToObject(audio, "treble", bands.treble);

    cJSON *fx_list = cJSON_AddArrayToObject(root, "effects");
    for (int i = 0; i < WLED_FX_COUNT; i++) {
        cJSON_AddItemToArray(fx_list, cJSON_CreateString(s_effect_names[i]));
    }

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

esp_err_t wled_fx_apply_json(const char *json_str, char *err_buf, size_t err_len)
{
    cJSON *root = cJSON_Parse(json_str);
    if (!root) {
        if (err_buf) snprintf(err_buf, err_len, "invalid JSON");
        return ESP_ERR_INVALID_ARG;
    }

    wled_fx_state_t st;
    wled_fx_get_state(&st);

    cJSON *v;
    if (cJSON_IsBool(v = cJSON_GetObjectItem(root, "power"))) st.power = cJSON_IsTrue(v);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "pin"))) {
        if (!config_store_is_safe_gpio(v->valueint)) {
            cJSON_Delete(root);
            if (err_buf) snprintf(err_buf, err_len, "unsafe GPIO pin %d", v->valueint);
            return ESP_ERR_INVALID_ARG;
        }
        st.pin = v->valueint;
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "num_leds"))) {
        int n = v->valueint;
        if (n < 1) n = 1;
        if (n > WLED_FX_MAX_LEDS) n = WLED_FX_MAX_LEDS;
        st.num_leds = n;
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "brightness"))) {
        int b = v->valueint;
        st.brightness = (uint8_t)(b < 0 ? 0 : (b > 255 ? 255 : b));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "effect"))) {
        int e = v->valueint;
        if (e < 0) e = 0;
        if (e >= WLED_FX_COUNT) e = WLED_FX_COUNT - 1;
        st.effect = (uint8_t)e;
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "speed"))) {
        int s = v->valueint;
        st.speed = (uint8_t)(s < 0 ? 0 : (s > 255 ? 255 : s));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "intensity"))) {
        int it = v->valueint;
        st.intensity = (uint8_t)(it < 0 ? 0 : (it > 255 ? 255 : it));
    }
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "r"))) st.r = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "g"))) st.g = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "b"))) st.b = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "r2"))) st.r2 = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "g2"))) st.g2 = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "b2"))) st.b2 = (uint8_t)(v->valueint & 0xFF);
    if (cJSON_IsBool(v = cJSON_GetObjectItem(root, "music_sync"))) st.music_sync = cJSON_IsTrue(v);
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "music_gain"))) {
        int mg = v->valueint;
        if (mg < 10) mg = 10;
        if (mg > 400) mg = 400;
        st.music_gain = mg;
    }

    cJSON_Delete(root);
    wled_fx_set_state(&st);
    return ESP_OK;
}

#include "mic_i2s.h"

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "driver/i2s_std.h"
#include "driver/gpio.h"
#include "cJSON.h"

static const char *TAG = "MIC_I2S";

static i2s_chan_handle_t rx_handle = NULL;
static SemaphoreHandle_t s_io_mutex = NULL;
static int32_t *raw_buffer = NULL;
static size_t raw_capacity = 0;

static int s_bclk_pin = 4;
static int s_ws_pin = 5;
static int s_din_pin = 6;
static volatile int s_gain_pct = 120;
static volatile float s_last_rms = 0.0f;
static mic_diag_t s_last_diag;
static mic_audio_bands_t s_audio_bands = {0};
static portMUX_TYPE s_bands_spinlock = portMUX_INITIALIZER_UNLOCKED;

static i2s_std_slot_config_t make_slot_cfg(i2s_std_slot_mask_t mask)
{
    i2s_std_slot_config_t slot_cfg = {
        .data_bit_width = I2S_DATA_BIT_WIDTH_32BIT,
        .slot_bit_width = I2S_SLOT_BIT_WIDTH_32BIT,
        .slot_mode = I2S_SLOT_MODE_MONO,
        .slot_mask = mask,
        .ws_width = 32,
        .ws_pol = false,
        .bit_shift = true,
        .left_align = true,
        .big_endian = false,
        .bit_order_lsb = false,
    };
    return slot_cfg;
}

esp_err_t mic_i2s_init(int bclk_pin, int ws_pin, int din_pin)
{
    if (!s_io_mutex) {
        s_io_mutex = xSemaphoreCreateMutex();
    }
    if (rx_handle != NULL) {
        return ESP_OK;
    }

    s_bclk_pin = bclk_pin;
    s_ws_pin = ws_pin;
    s_din_pin = din_pin;

    i2s_chan_config_t chan_cfg = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
    chan_cfg.dma_desc_num = 6;
    chan_cfg.dma_frame_num = 256;

    ESP_RETURN_ON_ERROR(i2s_new_channel(&chan_cfg, NULL, &rx_handle), TAG, "I2S channel creation failed");

    i2s_std_config_t std_cfg = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(16000),
        .slot_cfg = make_slot_cfg(I2S_STD_SLOT_LEFT),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = (gpio_num_t)bclk_pin,
            .ws = (gpio_num_t)ws_pin,
            .dout = I2S_GPIO_UNUSED,
            .din = (gpio_num_t)din_pin,
            .invert_flags = {
                .mclk_inv = false,
                .bclk_inv = false,
                .ws_inv = false,
            },
        },
    };

    ESP_RETURN_ON_ERROR(i2s_channel_init_std_mode(rx_handle, &std_cfg), TAG, "I2S init failed");
    ESP_RETURN_ON_ERROR(i2s_channel_enable(rx_handle), TAG, "I2S enable failed");

    ESP_LOGI(TAG, "I2S mic initialized (BCLK=%d, WS=%d, DIN=%d, 16kHz 32-bit mono LEFT)", bclk_pin, ws_pin, din_pin);
    return ESP_OK;
}

void mic_i2s_set_gain_pct(int gain_pct)
{
    if (gain_pct < 10) gain_pct = 10;
    if (gain_pct > 500) gain_pct = 500;
    s_gain_pct = gain_pct;
}

float mic_i2s_get_rms(void)
{
    return s_last_rms;
}

void mic_i2s_get_audio_bands(mic_audio_bands_t *out)
{
    if (!out) return;
    portENTER_CRITICAL(&s_bands_spinlock);
    *out = s_audio_bands;
    s_audio_bands.beat = false; // consume beat pulse on read
    portEXIT_CRITICAL(&s_bands_spinlock);
}

void mic_i2s_get_pins(int *bclk_pin, int *ws_pin, int *din_pin)
{
    if (bclk_pin) *bclk_pin = s_bclk_pin;
    if (ws_pin) *ws_pin = s_ws_pin;
    if (din_pin) *din_pin = s_din_pin;
}

void mic_i2s_get_diag(mic_diag_t *out)
{
    if (!out) return;
    *out = s_last_diag;
}

static esp_err_t read_raw_locked(int32_t *dst, size_t samples, uint32_t timeout_ms)
{
    size_t total_bytes = 0;
    size_t required_bytes = samples * sizeof(int32_t);
    while (total_bytes < required_bytes) {
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(
            rx_handle,
            (uint8_t *)dst + total_bytes,
            required_bytes - total_bytes,
            &bytes_read,
            timeout_ms
        );
        if (err != ESP_OK) return err;
        if (bytes_read == 0) return ESP_ERR_TIMEOUT;
        total_bytes += bytes_read;
    }
    return ESP_OK;
}

static void compute_stats(const int32_t *raw, size_t samples, int gain, mic_diag_t *d)
{
    int32_t rmin = INT32_MAX, rmax = INT32_MIN;
    int16_t pmin = INT16_MAX, pmax = INT16_MIN;
    double sum_sq = 0.0;
    int zeros = 0;
    float hp_x = 0.0f, hp_y = 0.0f;

    for (size_t i = 0; i < samples; i++) {
        int32_t r = raw[i];
        if (r == 0) zeros++;
        if (r < rmin) rmin = r;
        if (r > rmax) rmax = r;

        // First-order IIR DC-blocker / high-pass (~90 Hz at 16 kHz)
        float raw_s = (float)(r >> 15);
        hp_y = raw_s - hp_x + 0.965f * hp_y;
        hp_x = raw_s;

        int32_t s = (int32_t)hp_y;
        if (gain != 100) s = (s * gain) / 100;
        if (s > INT16_MAX) s = INT16_MAX;
        if (s < INT16_MIN) s = INT16_MIN;
        int16_t p = (int16_t)s;
        if (p < pmin) pmin = p;
        if (p > pmax) pmax = p;
        sum_sq += (double)p * (double)p;
    }

    d->raw_min = rmin;
    d->raw_max = rmax;
    d->pcm_min = pmin;
    d->pcm_max = pmax;
    d->rms = (float)sqrt(sum_sq / (double)samples);
    d->zero_pct = (int)((zeros * 100) / (int)samples);
    d->sample_count = (int)samples;
}

esp_err_t mic_i2s_read(int16_t *pcm, size_t samples, uint32_t timeout_ms)
{
    if (!pcm || samples == 0 || !rx_handle) {
        return ESP_ERR_INVALID_ARG;
    }

    xSemaphoreTake(s_io_mutex, portMAX_DELAY);

    if (samples > raw_capacity) {
        int32_t *new_buf = (int32_t *)realloc(raw_buffer, samples * sizeof(int32_t));
        if (!new_buf) {
            xSemaphoreGive(s_io_mutex);
            return ESP_ERR_NO_MEM;
        }
        raw_buffer = new_buf;
        raw_capacity = samples;
    }

    esp_err_t err = read_raw_locked(raw_buffer, samples, timeout_ms);
    if (err != ESP_OK) {
        xSemaphoreGive(s_io_mutex);
        return err;
    }

    const int gain = s_gain_pct;
    int32_t rmin = INT32_MAX, rmax = INT32_MIN;
    int16_t pmin = INT16_MAX, pmax = INT16_MIN;
    double sum_sq = 0.0;
    double bass_sq = 0.0, mid_sq = 0.0, treb_sq = 0.0;
    static float hp_x = 0.0f, hp_y = 0.0f;
    static float lp1 = 0.0f, lp2 = 0.0f;
    static float bass_avg = 120.0f, env_peak = 300.0f;
    static int64_t last_beat_us = 0;
    int zeros = 0;

    for (size_t i = 0; i < samples; i++) {
        int32_t r = raw_buffer[i];
        if (r == 0) zeros++;
        if (r < rmin) rmin = r;
        if (r > rmax) rmax = r;

        // First-order IIR DC-blocker / high-pass (~90 Hz at 16 kHz)
        // Strips INMP441 DC bias & 50/60Hz rumble that swamps WakeNet/MultiNet
        float raw_s = (float)(r >> 15);
        hp_y = raw_s - hp_x + 0.965f * hp_y;
        hp_x = raw_s;

        int32_t sample = (int32_t)hp_y;
        if (gain != 100) {
            sample = (sample * gain) / 100;
        }
        if (sample > INT16_MAX) sample = INT16_MAX;
        if (sample < INT16_MIN) sample = INT16_MIN;
        pcm[i] = (int16_t)sample;

        if (pcm[i] < pmin) pmin = pcm[i];
        if (pcm[i] > pmax) pmax = pcm[i];
        float xf = (float)sample;
        sum_sq += (double)xf * (double)xf;

        // 16kHz 3-band split: lp1 (~250Hz), lp2 (~2500Hz)
        lp1 += 0.09f * (xf - lp1);
        lp2 += 0.625f * (xf - lp2);
        float bass_s = lp1;
        float mid_s = lp2 - lp1;
        float treb_s = xf - lp2;
        bass_sq += (double)bass_s * (double)bass_s;
        mid_sq += (double)mid_s * (double)mid_s;
        treb_sq += (double)treb_s * (double)treb_s;
    }

    float rms = (float)sqrt(sum_sq / (double)samples);
    float bass_rms = (float)sqrt(bass_sq / (double)samples);
    float mid_rms = (float)sqrt(mid_sq / (double)samples);
    float treb_rms = (float)sqrt(treb_sq / (double)samples);

    // Adaptive AGC peak follower for 0..255 normalization
    if (rms > env_peak) {
        env_peak = env_peak * 0.6f + rms * 0.4f;
    } else {
        env_peak = env_peak * 0.992f + rms * 0.008f;
    }
    if (env_peak < 250.0f) env_peak = 250.0f;

    float inv_scale = 255.0f / env_peak;
    int v_vol = (int)(rms * inv_scale);
    int v_bass = (int)(bass_rms * inv_scale * 1.35f);
    int v_mid = (int)(mid_rms * inv_scale * 1.25f);
    int v_treb = (int)(treb_rms * inv_scale * 1.50f);
    if (v_vol > 255) v_vol = 255;
    if (v_bass > 255) v_bass = 255;
    if (v_mid > 255) v_mid = 255;
    if (v_treb > 255) v_treb = 255;

    // Beat detector with 130ms refractory period
    bass_avg = bass_avg * 0.92f + bass_rms * 0.08f;
    int64_t now_us = esp_timer_get_time();
    bool beat = false;
    if (bass_rms > bass_avg * 1.45f && bass_rms > 160.0f && (now_us - last_beat_us) > 130000LL) {
        beat = true;
        last_beat_us = now_us;
    }

    portENTER_CRITICAL(&s_bands_spinlock);
    s_audio_bands.vol = (uint8_t)v_vol;
    s_audio_bands.bass = (uint8_t)v_bass;
    s_audio_bands.mid = (uint8_t)v_mid;
    s_audio_bands.treble = (uint8_t)v_treb;
    if (beat) s_audio_bands.beat = true;
    s_audio_bands.raw_rms = rms;
    portEXIT_CRITICAL(&s_bands_spinlock);

    s_last_rms = rms;
    s_last_diag.raw_min = rmin;
    s_last_diag.raw_max = rmax;
    s_last_diag.pcm_min = pmin;
    s_last_diag.pcm_max = pmax;
    s_last_diag.rms = rms;
    s_last_diag.zero_pct = (int)((zeros * 100) / (int)samples);
    s_last_diag.sample_count = (int)samples;

    xSemaphoreGive(s_io_mutex);
    return ESP_OK;
}

static void add_diag_obj(cJSON *parent, const char *key, const mic_diag_t *d)
{
    cJSON *o = cJSON_AddObjectToObject(parent, key);
    cJSON_AddNumberToObject(o, "rms", d->rms);
    cJSON_AddNumberToObject(o, "pcm_min", d->pcm_min);
    cJSON_AddNumberToObject(o, "pcm_max", d->pcm_max);
    cJSON_AddNumberToObject(o, "raw_min", (double)d->raw_min);
    cJSON_AddNumberToObject(o, "raw_max", (double)d->raw_max);
    cJSON_AddNumberToObject(o, "zero_pct", d->zero_pct);
}

static int sample_din_high_pct(int pin, gpio_pull_mode_t pull)
{
    gpio_set_pull_mode((gpio_num_t)pin, pull);
    esp_rom_delay_us(50);
    int highs = 0;
    for (int i = 0; i < 400; i++) {
        highs += gpio_get_level((gpio_num_t)pin) ? 1 : 0;
        esp_rom_delay_us(5);
    }
    return (highs * 100) / 400;
}

char *mic_i2s_run_test_json_alloc(void)
{
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "bclk", s_bclk_pin);
    cJSON_AddNumberToObject(root, "ws", s_ws_pin);
    cJSON_AddNumberToObject(root, "din", s_din_pin);
    cJSON_AddNumberToObject(root, "gain_pct", s_gain_pct);

    const size_t n = 512;
    int32_t *buf = (int32_t *)malloc(n * sizeof(int32_t));
    mic_diag_t left = {0}, right = {0};
    int pu_pct = -1, pd_pct = -1;

    if (rx_handle && buf && s_io_mutex) {
        xSemaphoreTake(s_io_mutex, portMAX_DELAY);
        // Probe current LEFT channel
        if (read_raw_locked(buf, n, 500) == ESP_OK) {
            compute_stats(buf, n, s_gain_pct, &left);
        }
        // Electrical check on DIN pin while I2S clocks run
        pu_pct = sample_din_high_pct(s_din_pin, GPIO_PULLUP_ONLY);
        pd_pct = sample_din_high_pct(s_din_pin, GPIO_PULLDOWN_ONLY);
        gpio_set_pull_mode((gpio_num_t)s_din_pin, GPIO_FLOATING);

        // Temporarily switch to RIGHT channel to catch L/R wired to 3V3
        i2s_channel_disable(rx_handle);
        i2s_std_slot_config_t rslot = make_slot_cfg(I2S_STD_SLOT_RIGHT);
        if (i2s_channel_reconfig_std_slot(rx_handle, &rslot) == ESP_OK) {
            i2s_channel_enable(rx_handle);
            // Discard first DMA frame after switch
            read_raw_locked(buf, n, 300);
            if (read_raw_locked(buf, n, 500) == ESP_OK) {
                compute_stats(buf, n, s_gain_pct, &right);
            }
            i2s_channel_disable(rx_handle);
        }
        // Restore LEFT channel
        i2s_std_slot_config_t lslot = make_slot_cfg(I2S_STD_SLOT_LEFT);
        i2s_channel_reconfig_std_slot(rx_handle, &lslot);
        i2s_channel_enable(rx_handle);
        xSemaphoreGive(s_io_mutex);
    }
    free(buf);

    cJSON_AddNumberToObject(root, "din_pullup_high_pct", pu_pct);
    cJSON_AddNumberToObject(root, "din_pulldown_high_pct", pd_pct);
    add_diag_obj(root, "left", &left);
    add_diag_obj(root, "right", &right);

    const char *verdict = "unknown";
    const char *hint = "";
    int l_span = left.pcm_max - left.pcm_min;
    int r_span = right.pcm_max - right.pcm_min;

    if (left.raw_min == 0 && left.raw_max == 0 && right.raw_min == 0 && right.raw_max == 0) {
        verdict = "NO_SIGNAL";
        if (pu_pct > 90 && pd_pct < 10) {
            hint = "DIN (GPIO6) is FLOATING (no mic connected or loose/wrong SD wire or no 3V3 power on mic!).";
        } else if (pu_pct < 5 && pd_pct < 5) {
            hint = "DIN (GPIO6) is STUCK LOW (shorted to GND or mic not receiving BCLK/WS clocks).";
        } else if (pu_pct > 95 && pd_pct > 95) {
            hint = "DIN (GPIO6) is STUCK HIGH (check short to 3V3).";
        } else {
            hint = "Both LEFT & RIGHT are all zeros. Check wiring: VDD=3V3, GND=GND, SCK(BCLK)=GPIO4, WS(LRC)=GPIO5, SD(DOUT)=GPIO6.";
        }
    } else if (l_span < 5 && r_span > 20) {
        verdict = "WRONG_CHANNEL";
        hint = "Signal detected on RIGHT channel only! Connect INMP441 L/R pin to GND (currently high/3V3).";
    } else if (left.pcm_max >= 32700 || left.pcm_min <= -32700) {
        verdict = "CLIPPING";
        hint = "Audio is clipping! Lower Mic Gain (%) in settings.";
    } else if (left.rms < 25.0f) {
        verdict = "TOO_QUIET";
        hint = "Weak signal detected on LEFT. Speak closer or increase Mic Gain (%) to 200-300%.";
    } else {
        verdict = "OK";
        hint = "Microphone signal looks healthy on LEFT channel! Say 'Alexa' clearly 15-30cm from mic.";
    }

    cJSON_AddStringToObject(root, "verdict", verdict);
    cJSON_AddStringToObject(root, "hint", hint);

    char *out = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    return out;
}

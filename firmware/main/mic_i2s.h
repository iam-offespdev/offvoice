#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t raw_min;
    int32_t raw_max;
    int16_t pcm_min;
    int16_t pcm_max;
    float rms;
    int zero_pct;
    int sample_count;
} mic_diag_t;

typedef struct {
    uint8_t vol;     // 0..255 normalized overall volume
    uint8_t bass;    // 0..255 (<250 Hz)
    uint8_t mid;     // 0..255 (250-2500 Hz)
    uint8_t treble;  // 0..255 (>2500 Hz)
    bool beat;       // true on transient beat/kick
    float raw_rms;   // raw PCM RMS
} mic_audio_bands_t;

esp_err_t mic_i2s_init(int bclk_pin, int ws_pin, int din_pin);
esp_err_t mic_i2s_read(int16_t *pcm, size_t samples, uint32_t timeout_ms);
void mic_i2s_set_gain_pct(int gain_pct);
float mic_i2s_get_rms(void);
void mic_i2s_get_audio_bands(mic_audio_bands_t *out);
void mic_i2s_get_pins(int *bclk_pin, int *ws_pin, int *din_pin);
void mic_i2s_get_diag(mic_diag_t *out);
char *mic_i2s_run_test_json_alloc(void);

#ifdef __cplusplus
}
#endif

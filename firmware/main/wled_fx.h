#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define WLED_FX_MAX_LEDS 300

typedef enum {
    WLED_FX_SOLID = 0,
    WLED_FX_BLINK,
    WLED_FX_BREATHE,
    WLED_FX_WIPE,
    WLED_FX_RAINBOW,
    WLED_FX_RAINBOW_CYCLE,
    WLED_FX_THEATER_CHASE,
    WLED_FX_SCANNER,
    WLED_FX_COMET,
    WLED_FX_FIRE2012,
    WLED_FX_SPARKLE,
    WLED_FX_TWINKLE,
    WLED_FX_COLOR_WAVES,
    WLED_FX_MUSIC_VU,
    WLED_FX_MUSIC_BASS_PULSE,
    WLED_FX_MUSIC_SPECTRUM,
    WLED_FX_MUSIC_BEAT_STROBE,
    WLED_FX_COUNT
} wled_fx_mode_t;

typedef struct {
    bool power;
    int pin;
    int num_leds;
    uint8_t brightness;
    uint8_t effect;
    uint8_t speed;
    uint8_t intensity;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t r2;
    uint8_t g2;
    uint8_t b2;
    bool music_sync;
    int music_gain; // 10..400 (%)
} wled_fx_state_t;

esp_err_t wled_fx_init(const wled_fx_state_t *initial_state);
void wled_fx_set_state(const wled_fx_state_t *state);
void wled_fx_get_state(wled_fx_state_t *out);
void wled_fx_set_power(bool power);
bool wled_fx_is_pin_active(int pin);
const char *wled_fx_effect_name(int effect_id);
char *wled_fx_get_state_json_alloc(void);
esp_err_t wled_fx_apply_json(const char *json_str, char *err_buf, size_t err_len);

#ifdef __cplusplus
}
#endif

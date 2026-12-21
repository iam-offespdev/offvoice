#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VS_MAX_COMMANDS 32
#define VS_MAX_PHRASE_LEN 64

typedef struct {
    char type[24];       // gpio_high, gpio_low, gpio_toggle, gpio_pulse, pwm, servo, buzzer, rgb, log_only
    int pin;
    int value;           // pwm 0..100
    int angle;           // servo 0..180
    int freq_hz;         // buzzer Hz
    int duration_ms;     // gpio_pulse / buzzer ms
    int r;
    int g;
    int b;
    int num_leds;
} vs_action_t;

typedef struct {
    int id;
    char phrase[VS_MAX_PHRASE_LEN];
    bool enabled;
    vs_action_t action;
} vs_command_t;

typedef struct {
    char device_name[32];
    char ap_ssid[33];
    char ap_pass[65];
    char sta_ssid[33];
    char sta_pass[65];
    int mic_bclk;
    int mic_ws;
    int mic_din;
    int mic_gain_pct;
    int listen_timeout_ms;
    float min_prob;
    bool continuous;
    int status_led_pin;
    char status_led_type[16]; // "ws2812", "gpio", "none"
    int command_count;
    vs_command_t commands[VS_MAX_COMMANDS];
} vs_config_t;

esp_err_t config_store_init(void);
void config_store_get(vs_config_t *out_cfg);
void config_store_get_status_led(int *out_pin, char *out_type, size_t out_type_len);
char *config_store_get_json_alloc(void);
esp_err_t config_store_save_from_json_str(const char *json_str, bool *out_reboot_required, char *err_buf, size_t err_buf_len);
esp_err_t config_store_reset(void);
bool config_store_sanitize_phrase(const char *in, char *out, size_t out_len);
bool config_store_is_safe_gpio(int pin);

#ifdef __cplusplus
}
#endif

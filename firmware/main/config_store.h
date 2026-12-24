#pragma once

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "cJSON.h"

#ifdef __cplusplus
extern "C" {
#endif

#define VS_MAX_COMMANDS 80
#define VS_MAX_NODES 16
#define VS_MAX_NODE_CHANNELS 8
#define VS_MAX_SCENES 12
#define VS_MAX_SCENE_STEPS 6
#define VS_MAX_PHRASE_LEN 64

#define FB_IDLE    0
#define FB_WAKE    1
#define FB_LISTEN  2
#define FB_OK      3
#define FB_ERROR   4
#define FB_TIMEOUT 5

typedef struct {
    bool rgb_en;
    int rgb_pin;
    char wake_color[8];
    char listen_color[8];
    char ok_color[8];
    char err_color[8];
    char timeout_color[8];
    bool gpio_en;
    int gpio_pin;          // single status LED blink patterns
    int pin_wake;          // optional dedicated Wake LED (-1 off)
    int pin_listen;        // optional dedicated Listening LED (-1 off)
    int pin_ok;            // optional dedicated Cmd OK LED (-1 off)
    bool buzzer_en;
    int buzzer_pin;
    bool chime_wake;
    bool chime_ok;
    bool chime_err;
    bool chime_timeout;
    int wake_hz;
    int ok_hz;
    int err_hz;
    int timeout_hz;
    bool night_mode;       // dims WS2812 to 20% and mutes buzzer
} vs_feedback_t;

typedef struct {
    int pin;             // remote relay/output GPIO (0..48)
    int btn_pin;         // optional physical push button GPIO (-1 = none, INPUT_PULLUP to GND)
    int timer_s;         // optional offline auto-off countdown seconds (0 = disabled, max 86400)
    char label[16];      // e.g. "Light", "Fan", "Plug"
} vs_node_ch_t;

typedef struct {
    int id;
    char name[24];
    char mac[18];        // "" = auto/broadcast, or "AA:BB:CC:DD:EE:FF"
    char board[16];      // "esp32s3", "esp32", "esp32c3", "esp8266"
    char role[12];       // "relay" (default), "sensor", "remote", "multi"
    int default_pin;     // primary/first GPIO (kept synced with channels[0].pin)
    bool active_low;     // relay polarity (true = LOW turns relay ON)
    int boot_mode;       // 0 = ALL OFF (safe), 1 = ALL ON, 2 = Restore Last State (NVS)
    int master_btn_pin;  // optional master button (-1=none; dbl-click toggle CH1, long-press 3s ALL OFF)
    int channel_count;
    vs_node_ch_t channels[VS_MAX_NODE_CHANNELS];
} vs_node_t;

typedef struct {
    int node_id;         // -1 = local hub, 0 = ESP-NOW broadcast, 1..N = node
    int pin;             // GPIO pin (ignored for wled_off/wled_on)
    int op;              // 0=off,1=on,2=toggle,3=pulse,4=pwm,5=servo,6=wled_off,7=wled_on,8=beep
    int val;             // pwm 0..100 / servo 0..180 / wled brightness 0..255
    int dur;             // pulse/beep ms
} vs_scene_step_t;

typedef struct {
    int id;
    char name[24];
    int step_count;
    vs_scene_step_t steps[VS_MAX_SCENE_STEPS];
} vs_scene_t;

typedef struct {
    char type[24];       // gpio_high, gpio_low, gpio_toggle, gpio_pulse, pwm, servo, buzzer, rgb, wled, espnow, scene, feedback, log_only
    int pin;             // -1 = use configured LED strip pin for wled; remote GPIO for espnow
    int value;           // pwm 0..100, or wled brightness 0..255 (0 = power off), or scene id
    int angle;           // servo 0..180 (local or espnow servo)
    int freq_hz;         // buzzer Hz
    int duration_ms;     // gpio_pulse / buzzer / espnow pulse ms
    int r;
    int g;
    int b;
    int num_leds;        // 0 = use configured LED count for wled
    int effect;          // wled effect id (0..16)
    int speed;           // wled speed (0..255)
    int intensity;       // wled intensity (0..255)
    bool music_sync;     // wled music sync toggle
    int op;              // espnow op: 0=off, 1=on, 2=toggle, 3=pulse, 4=pwm, 5=servo
    int node_id;         // espnow node ID (0 = broadcast ALL, 1..N = named node)
    char mac[18];        // optional explicit MAC override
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
    char api_pin[24];         // optional HTTP API auth token/PIN (empty = disabled)
    int mic_bclk;
    int mic_ws;
    int mic_din;
    int mic_gain_pct;
    int listen_timeout_ms;
    float min_prob;
    bool continuous;
    int wake_mode;            // 0 = DET_MODE_90 (Sensitive), 1 = DET_MODE_95 (Strict)
    int status_led_pin;
    char status_led_type[16]; // "ws2812", "gpio", "none"
    int buzzer_pin;           // -1 = disabled
    bool chime_enabled;       // hub confirmation chimes (wake/command/error)
    vs_feedback_t fb;         // multi-output customizable feedback (WS2812 + GPIO + 3-LED + Buzzer)
    int led_pin;
    int led_count;
    int led_brightness;
    int led_effect;
    int led_speed;
    int led_intensity;
    int led_r;
    int led_g;
    int led_b;
    bool led_music_sync;
    int led_music_gain;
    int node_count;
    vs_node_t nodes[VS_MAX_NODES];
    int scene_count;
    vs_scene_t scenes[VS_MAX_SCENES];
    int command_count;
    vs_command_t commands[VS_MAX_COMMANDS];
} vs_config_t;

esp_err_t config_store_init(void);
void config_store_get(vs_config_t *out_cfg);
void config_store_get_status_led(int *out_pin, char *out_type, size_t out_type_len);
void config_store_get_buzzer(int *out_pin, bool *out_enabled);
void config_store_get_feedback(vs_feedback_t *out_fb);
void config_store_get_api_pin(char *out_pin, size_t out_len);
bool config_store_get_scene(int scene_id, vs_scene_t *out_scene);
bool config_store_resolve_node(int node_id, char *out_mac, size_t out_mac_len, char *out_name, size_t out_name_len);
char *config_store_get_json_alloc(void);
esp_err_t config_store_save_from_json_str(const char *json_str, bool *out_reboot_required, char *err_buf, size_t err_buf_len);
esp_err_t config_store_reset(void);
bool config_store_sanitize_phrase(const char *in, char *out, size_t out_len);
bool config_store_is_safe_gpio(int pin);

#ifdef __cplusplus
}
#endif

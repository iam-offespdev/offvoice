#pragma once

#include "esp_err.h"
#include "config_store.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t action_engine_init(void);
esp_err_t action_engine_execute(const vs_action_t *action);
esp_err_t action_engine_test_json(const char *action_json, char *err_buf, size_t err_buf_len);
void action_engine_status_feedback(int mode); // 0=idle, 1=listening, 2=matched
void action_engine_feedback(int state);       // FB_IDLE..FB_TIMEOUT (multi-output RGB + GPIO + 3-LED + Buzzer)
void action_engine_chime(int pattern);        // 1=wake, 2=command ok, 3=error/low_conf

#ifdef __cplusplus
}
#endif

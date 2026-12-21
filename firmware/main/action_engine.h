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

#ifdef __cplusplus
}
#endif

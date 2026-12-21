#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t serial_bridge_start(void);
void serial_bridge_emit_event(const char *kind, const char *text, int cmd_id, float prob);

#ifdef __cplusplus
}
#endif

#pragma once

#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*sr_event_cb_t)(const char *kind, const char *text, int cmd_id, float prob);

esp_err_t sr_engine_start(sr_event_cb_t cb);
void sr_engine_request_reload(void);
void sr_engine_set_network_info(const char *ap_ip, const char *sta_ip, const char *ap_ssid);
char *sr_engine_get_status_json_alloc(void);
char *sr_engine_get_events_json_alloc(void);
char *sr_engine_get_last_reload_errors_alloc(void);

#ifdef __cplusplus
}
#endif

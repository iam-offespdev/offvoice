#pragma once

#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "config_store.h"

#ifdef __cplusplus
extern "C" {
#endif

// ESP-NOW action opcodes (stored in vs_action_t.op)
#define ESPNOW_OP_OFF    0
#define ESPNOW_OP_ON     1
#define ESPNOW_OP_TOGGLE 2
#define ESPNOW_OP_PULSE  3
#define ESPNOW_OP_PWM    4
#define ESPNOW_OP_SERVO  5

esp_err_t espnow_bridge_init(void);
esp_err_t espnow_bridge_send_action(const vs_action_t *a);
bool espnow_bridge_parse_mac(const char *mac_str, uint8_t out_mac[6]);
void espnow_bridge_get_mac_str(char *out, size_t len);
int espnow_bridge_get_channel(void);
char *espnow_bridge_get_nodes_status_json_alloc(void);

#ifdef __cplusplus
}
#endif

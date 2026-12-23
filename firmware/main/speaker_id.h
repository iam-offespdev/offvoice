#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SPK_MODE_OFF    0  // Guest Mode (allow everyone)
#define SPK_MODE_MEDIUM 1  // Balanced owner check (threshold ~0.72)
#define SPK_MODE_STRICT 2  // Strict owner check (threshold ~0.82)
#define SPK_TARGET_SAMPLES 5

esp_err_t speaker_id_init(void);

// Feed PCM chunk (16kHz int16 mono) whenever listening or enrolling.
void speaker_id_begin_utterance(void);
void speaker_id_feed_pcm(const int16_t *samples, int count);

// Returns true if command should execute (always true when mode==OFF or not enrolled).
// Fills out_score (0..1) and performs safe EMA auto-adaptation when very high match & unlocked.
bool speaker_id_verify_and_adapt(float *out_score, bool *out_adapted, bool cmd_high_conf);

// Enrollment helpers (captures voiced speech over a 2.8s window directly from mic feed).
esp_err_t speaker_id_start_enroll(void);
bool speaker_id_is_enrolling(void);
// Call periodically from sr_engine fetch loop; returns true when an enroll sample just finished.
bool speaker_id_poll_enroll(bool *out_ok, int *out_samples, int *out_target);

// Settings & persistence
esp_err_t speaker_id_apply_json(const char *json_str, char *err_buf, size_t err_buf_len);
esp_err_t speaker_id_reset(void);
char *speaker_id_get_status_json_alloc(void);

#ifdef __cplusplus
}
#endif

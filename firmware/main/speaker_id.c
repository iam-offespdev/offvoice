#include "speaker_id.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"

static const char *TAG = "SPK_ID";
static const char *NVS_NS = "vs_spk";
static const char *NVS_KEY = "profile";

#define FFT_N       256
#define HALF_N      (FFT_N / 2)
#define NUM_BANDS   16
#define NUM_MFCC    12
#define FEAT_DIM    (NUM_MFCC + 4) // 12 MFCC (C1..C12) + centroid + rolloff + ZCR + F0
#define MIN_VOICED_FRAMES 6
#define ENROLL_WINDOW_MS  2800LL
#define ADAPT_MIN_SCORE   0.86f
#define ADAPT_ALPHA       0.05f
#define SAMPLE_RATE_HZ    16000.0f
#define PI_F              3.14159265359f

typedef struct {
    uint32_t magic;
    uint32_t version;
    int32_t mode;          // 0=off, 1=medium, 2=strict
    int32_t sample_count;  // 0..SPK_TARGET_SAMPLES
    int32_t adapt_count;
    uint8_t enrolled;
    uint8_t auto_learn;
    uint8_t locked;
    uint8_t reserved;
    float voiceprint[FEAT_DIM];
} spk_profile_t;

#define SPK_MAGIC   0x53504B31U
#define SPK_VERSION 1U

static SemaphoreHandle_t s_lock = NULL;
static spk_profile_t s_prof;
static bool s_enrolling = false;
static int64_t s_enroll_start_ms = 0;

// Running accumulator for the current utterance (protected by s_lock)
static float s_acc_feat[FEAT_DIM];
static int s_acc_frames = 0;
static float s_last_score = 0.0f;
static bool s_last_ok = true;
static int s_unsaved_adapts = 0;

// Scratch buffers for FFT (kept static to save stack)
static float s_hann[FFT_N];
static float s_re[FFT_N];
static float s_im[FFT_N];
static float s_mag[HALF_N];
static bool s_tables_ready = false;

static void init_tables(void)
{
    if (s_tables_ready) return;
    for (int i = 0; i < FFT_N; i++) {
        s_hann[i] = 0.5f * (1.0f - cosf((2.0f * PI_F * (float)i) / (float)(FFT_N - 1)));
    }
    s_tables_ready = true;
}

static void fft_radix2(float *re, float *im, int n)
{
    // Bit-reversal permutation
    int j = 0;
    for (int i = 0; i < n; i++) {
        if (i < j) {
            float tr = re[i]; re[i] = re[j]; re[j] = tr;
            float ti = im[i]; im[i] = im[j]; im[j] = ti;
        }
        int m = n >> 1;
        while (m >= 1 && j >= m) { j -= m; m >>= 1; }
        j += m;
    }
    for (int len = 2; len <= n; len <<= 1) {
        float ang = -2.0f * PI_F / (float)len;
        float wlen_r = cosf(ang);
        float wlen_i = sinf(ang);
        for (int i = 0; i < n; i += len) {
            float wr = 1.0f, wi = 0.0f;
            int half = len >> 1;
            for (int k = 0; k < half; k++) {
                int u = i + k;
                int v = u + half;
                float tr = wr * re[v] - wi * im[v];
                float ti = wr * im[v] + wi * re[v];
                re[v] = re[u] - tr;
                im[v] = im[u] - ti;
                re[u] += tr;
                im[u] += ti;
                float nwr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = nwr;
            }
        }
    }
}

static float hz_to_mel(float hz) { return 2595.0f * log10f(1.0f + hz / 700.0f); }
static float mel_to_hz(float mel) { return 700.0f * (powf(10.0f, mel / 2595.0f) - 1.0f); }

static float mode_threshold(int mode)
{
    if (mode == SPK_MODE_STRICT) return 0.82f;
    if (mode == SPK_MODE_MEDIUM) return 0.72f;
    return 0.0f;
}

static void save_profile_locked(void)
{
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return;
    s_prof.magic = SPK_MAGIC;
    s_prof.version = SPK_VERSION;
    nvs_set_blob(h, NVS_KEY, &s_prof, sizeof(s_prof));
    nvs_commit(h);
    nvs_close(h);
}

static void reset_profile_locked(void)
{
    memset(&s_prof, 0, sizeof(s_prof));
    s_prof.magic = SPK_MAGIC;
    s_prof.version = SPK_VERSION;
    s_prof.mode = SPK_MODE_OFF;
    s_prof.auto_learn = 1;
    s_prof.locked = 0;
    s_last_score = 0.0f;
    s_last_ok = true;
    s_unsaved_adapts = 0;
}

static void normalize_vec(float *v, int n)
{
    float sum_sq = 0.0f;
    for (int i = 0; i < n; i++) sum_sq += v[i] * v[i];
    if (sum_sq > 1e-8f) {
        float inv = 1.0f / sqrtf(sum_sq);
        for (int i = 0; i < n; i++) v[i] *= inv;
    }
}

static float compute_similarity(const float *a, const float *b)
{
    // MFCC cosine similarity (indices 0..11)
    float dot = 0.0f, na = 0.0f, nb = 0.0f;
    for (int i = 0; i < NUM_MFCC; i++) {
        dot += a[i] * b[i];
        na += a[i] * a[i];
        nb += b[i] * b[i];
    }
    float mfcc_sim = (na > 1e-8f && nb > 1e-8f) ? (dot / sqrtf(na * nb)) : 0.0f;
    if (mfcc_sim < 0.0f) mfcc_sim = 0.0f;
    if (mfcc_sim > 1.0f) mfcc_sim = 1.0f;

    // Spectral + Pitch distance similarity (indices 12..15, each scaled ~0..1)
    float d_cent = fabsf(a[NUM_MFCC + 0] - b[NUM_MFCC + 0]);
    float d_roll = fabsf(a[NUM_MFCC + 1] - b[NUM_MFCC + 1]);
    float d_zcr  = fabsf(a[NUM_MFCC + 2] - b[NUM_MFCC + 2]);
    float d_f0   = fabsf(a[NUM_MFCC + 3] - b[NUM_MFCC + 3]);
    float spec_dist = 0.25f * d_cent + 0.25f * d_roll + 0.20f * d_zcr + 0.30f * d_f0;
    float spec_sim = expf(-3.2f * spec_dist);
    if (spec_sim < 0.0f) spec_sim = 0.0f;
    if (spec_sim > 1.0f) spec_sim = 1.0f;

    return 0.68f * mfcc_sim + 0.32f * spec_sim;
}

static void extract_frame_features(const int16_t *pcm, float out_feat[FEAT_DIM])
{
    // Normalize & apply Hann window + ZCR
    float zc = 0.0f;
    float x_buf[FFT_N];
    for (int i = 0; i < FFT_N; i++) {
        float x = (float)pcm[i] / 32768.0f;
        x_buf[i] = x;
        if (i > 0 && ((x >= 0.0f) != (x_buf[i - 1] >= 0.0f))) zc += 1.0f;
        s_re[i] = x * s_hann[i];
        s_im[i] = 0.0f;
    }
    float zcr = zc / (float)(FFT_N - 1); // ~0..0.5

    fft_radix2(s_re, s_im, FFT_N);

    float mag_sum = 0.0f, freq_weighted = 0.0f;
    for (int k = 1; k < HALF_N; k++) {
        float m = sqrtf(s_re[k] * s_re[k] + s_im[k] * s_im[k]) + 1e-7f;
        s_mag[k] = m;
        mag_sum += m;
        freq_weighted += m * (float)k;
    }
    s_mag[0] = 0.0f;
    float centroid = (mag_sum > 1e-6f) ? ((freq_weighted / mag_sum) / (float)HALF_N) : 0.0f;

    float cum = 0.0f, target = mag_sum * 0.85f;
    int roll_bin = HALF_N - 1;
    for (int k = 1; k < HALF_N; k++) {
        cum += s_mag[k];
        if (cum >= target) { roll_bin = k; break; }
    }
    float rolloff = (float)roll_bin / (float)HALF_N;

    // 16 Mel-spaced log band energies (100Hz..7200Hz)
    float mel_min = hz_to_mel(100.0f);
    float mel_max = hz_to_mel(7200.0f);
    float mel_pts[NUM_BANDS + 2];
    for (int b = 0; b < NUM_BANDS + 2; b++) {
        float m = mel_min + ((mel_max - mel_min) * (float)b) / (float)(NUM_BANDS + 1);
        float hz = mel_to_hz(m);
        float bin = (hz * (float)FFT_N) / SAMPLE_RATE_HZ;
        if (bin < 1.0f) bin = 1.0f;
        if (bin > (float)(HALF_N - 1)) bin = (float)(HALF_N - 1);
        mel_pts[b] = bin;
    }

    float log_e[NUM_BANDS];
    float log_mean = 0.0f;
    for (int b = 0; b < NUM_BANDS; b++) {
        int start = (int)floorf(mel_pts[b]);
        int mid = (int)roundf(mel_pts[b + 1]);
        int end = (int)ceilf(mel_pts[b + 2]);
        float e = 1e-7f;
        for (int k = start; k <= end && k < HALF_N; k++) {
            float w = 0.0f;
            if (k <= mid && mid > start) w = (float)(k - start) / (float)(mid - start);
            else if (k > mid && end > mid) w = (float)(end - k) / (float)(end - mid);
            if (w > 0.0f) e += s_mag[k] * s_mag[k] * w;
        }
        log_e[b] = logf(e);
        log_mean += log_e[b];
    }
    log_mean /= (float)NUM_BANDS;
    for (int b = 0; b < NUM_BANDS; b++) log_e[b] -= log_mean; // volume-invariant CMN

    // DCT-II -> 12 MFCCs (C1..C12)
    for (int c = 1; c <= NUM_MFCC; c++) {
        float s = 0.0f;
        for (int b = 0; b < NUM_BANDS; b++) {
            s += log_e[b] * cosf((PI_F * (float)c * ((float)b + 0.5f)) / (float)NUM_BANDS);
        }
        out_feat[c - 1] = s;
    }
    normalize_vec(out_feat, NUM_MFCC);

    // Rough pitch estimate via autocorrelation (lags 40..200 => ~80..400 Hz)
    float best_r = 0.0f;
    int best_lag = 100;
    float e0 = 1e-7f;
    for (int i = 0; i < FFT_N; i++) e0 += x_buf[i] * x_buf[i];
    for (int lag = 40; lag <= 200; lag += 2) {
        float r = 0.0f;
        for (int i = 0; i < FFT_N - lag; i += 2) {
            r += x_buf[i] * x_buf[i + lag];
        }
        r = (2.0f * r) / e0;
        if (r > best_r) { best_r = r; best_lag = lag; }
    }
    float f0_norm = (best_r > 0.25f) ? ((float)(best_lag - 40) / 160.0f) : 0.5f;
    if (f0_norm < 0.0f) f0_norm = 0.0f;
    if (f0_norm > 1.0f) f0_norm = 1.0f;

    out_feat[NUM_MFCC + 0] = centroid * 2.0f;
    out_feat[NUM_MFCC + 1] = rolloff;
    out_feat[NUM_MFCC + 2] = zcr * 3.0f;
    out_feat[NUM_MFCC + 3] = f0_norm;
}

esp_err_t speaker_id_init(void)
{
    if (!s_lock) s_lock = xSemaphoreCreateMutex();
    init_tables();

    xSemaphoreTake(s_lock, portMAX_DELAY);
    reset_profile_locked();
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READONLY, &h) == ESP_OK) {
        size_t sz = sizeof(s_prof);
        spk_profile_t tmp;
        if (nvs_get_blob(h, NVS_KEY, &tmp, &sz) == ESP_OK &&
            sz == sizeof(tmp) && tmp.magic == SPK_MAGIC && tmp.version == SPK_VERSION) {
            s_prof = tmp;
        }
        nvs_close(h);
    }
    ESP_LOGI(TAG, "Speaker ID ready: enrolled=%d (%d/%d) mode=%d auto=%d lock=%d adapts=%ld",
             s_prof.enrolled, (int)s_prof.sample_count, SPK_TARGET_SAMPLES,
             (int)s_prof.mode, s_prof.auto_learn, s_prof.locked, (long)s_prof.adapt_count);
    xSemaphoreGive(s_lock);
    return ESP_OK;
}

void speaker_id_begin_utterance(void)
{
    if (!s_lock) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(s_acc_feat, 0, sizeof(s_acc_feat));
    s_acc_frames = 0;
    xSemaphoreGive(s_lock);
}

void speaker_id_feed_pcm(const int16_t *samples, int count)
{
    if (!s_lock || !samples || count < FFT_N) return;
    // Fast-path: skip FFT/MFCC DSP completely when not enrolling and Speaker ID is OFF
    if (!s_enrolling && (!s_prof.enrolled || s_prof.mode == SPK_MODE_OFF)) return;

    // Quick RMS energy VAD gate to ignore silence / fan noise
    double sum_sq = 0.0;
    for (int i = 0; i < FFT_N; i++) {
        double v = (double)samples[i];
        sum_sq += v * v;
    }
    float rms = (float)sqrt(sum_sq / (double)FFT_N);
    if (rms < 320.0f) return;

    float feat[FEAT_DIM];
    extract_frame_features(samples, feat);

    xSemaphoreTake(s_lock, portMAX_DELAY);
    for (int i = 0; i < FEAT_DIM; i++) s_acc_feat[i] += feat[i];
    s_acc_frames++;
    xSemaphoreGive(s_lock);
}

bool speaker_id_verify_and_adapt(float *out_score, bool *out_adapted, bool cmd_high_conf)
{
    if (out_score) *out_score = 1.0f;
    if (out_adapted) *out_adapted = false;
    if (!s_lock) return true;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!s_prof.enrolled || s_prof.mode == SPK_MODE_OFF) {
        s_last_ok = true;
        xSemaphoreGive(s_lock);
        return true;
    }
    if (s_acc_frames < MIN_VOICED_FRAMES) {
        // Not enough voiced frames captured — fail-open only in Medium? No, reject softly in Strict.
        bool allow = (s_prof.mode != SPK_MODE_STRICT);
        s_last_score = 0.0f;
        s_last_ok = allow;
        if (out_score) *out_score = 0.0f;
        xSemaphoreGive(s_lock);
        return allow;
    }

    float cur[FEAT_DIM];
    float inv_f = 1.0f / (float)s_acc_frames;
    for (int i = 0; i < FEAT_DIM; i++) cur[i] = s_acc_feat[i] * inv_f;
    normalize_vec(cur, NUM_MFCC);

    float score = compute_similarity(s_prof.voiceprint, cur);
    float thr = mode_threshold(s_prof.mode);
    bool ok = (score >= thr);
    s_last_score = score;
    s_last_ok = ok;
    if (out_score) *out_score = score;

    // Safe EMA auto-adaptation: ONLY when unlocked, auto_learn enabled, very high match & good command prob!
    if (ok && s_prof.auto_learn && !s_prof.locked && cmd_high_conf && score >= ADAPT_MIN_SCORE) {
        for (int i = 0; i < FEAT_DIM; i++) {
            s_prof.voiceprint[i] = (1.0f - ADAPT_ALPHA) * s_prof.voiceprint[i] + ADAPT_ALPHA * cur[i];
        }
        normalize_vec(s_prof.voiceprint, NUM_MFCC);
        s_prof.adapt_count++;
        s_unsaved_adapts++;
        if (out_adapted) *out_adapted = true;
        if (s_unsaved_adapts >= 5) {
            save_profile_locked();
            s_unsaved_adapts = 0;
        }
        ESP_LOGI(TAG, "Auto-adapted voiceprint (#%ld, score=%.2f)", (long)s_prof.adapt_count, score);
    }

    memset(s_acc_feat, 0, sizeof(s_acc_feat));
    s_acc_frames = 0;
    xSemaphoreGive(s_lock);
    return ok;
}

esp_err_t speaker_id_start_enroll(void)
{
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memset(s_acc_feat, 0, sizeof(s_acc_feat));
    s_acc_frames = 0;
    s_enrolling = true;
    s_enroll_start_ms = esp_timer_get_time() / 1000LL;
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "Voiceprint enroll capture started (%.1fs) — speak normally!", ENROLL_WINDOW_MS / 1000.0f);
    return ESP_OK;
}

bool speaker_id_is_enrolling(void)
{
    return s_enrolling;
}

bool speaker_id_poll_enroll(bool *out_ok, int *out_samples, int *out_target)
{
    if (!s_enrolling || !s_lock) return false;
    int64_t now_ms = esp_timer_get_time() / 1000LL;
    if ((now_ms - s_enroll_start_ms) < ENROLL_WINDOW_MS) return false;

    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_enrolling = false;
    bool ok = (s_acc_frames >= MIN_VOICED_FRAMES);
    if (ok) {
        float cur[FEAT_DIM];
        float inv_f = 1.0f / (float)s_acc_frames;
        for (int i = 0; i < FEAT_DIM; i++) cur[i] = s_acc_feat[i] * inv_f;
        normalize_vec(cur, NUM_MFCC);

        int prev_n = s_prof.sample_count;
        if (prev_n == 0) {
            memcpy(s_prof.voiceprint, cur, sizeof(cur));
        } else {
            float w = 1.0f / (float)(prev_n + 1);
            for (int i = 0; i < FEAT_DIM; i++) {
                s_prof.voiceprint[i] = (1.0f - w) * s_prof.voiceprint[i] + w * cur[i];
            }
            normalize_vec(s_prof.voiceprint, NUM_MFCC);
        }
        if (s_prof.sample_count < SPK_TARGET_SAMPLES) s_prof.sample_count++;
        if (s_prof.sample_count >= 2) s_prof.enrolled = 1;
        save_profile_locked();
        ESP_LOGI(TAG, "Enrolled voice sample %d/%d (frames=%d)", (int)s_prof.sample_count, SPK_TARGET_SAMPLES, s_acc_frames);
    } else {
        ESP_LOGW(TAG, "Enroll failed: too few voiced frames (%d < %d)", s_acc_frames, MIN_VOICED_FRAMES);
    }
    if (out_ok) *out_ok = ok;
    if (out_samples) *out_samples = s_prof.sample_count;
    if (out_target) *out_target = SPK_TARGET_SAMPLES;
    memset(s_acc_feat, 0, sizeof(s_acc_feat));
    s_acc_frames = 0;
    xSemaphoreGive(s_lock);
    return true;
}

esp_err_t speaker_id_apply_json(const char *json_str, char *err_buf, size_t err_buf_len)
{
    cJSON *root = cJSON_Parse(json_str);
    if (!root) {
        if (err_buf) snprintf(err_buf, err_buf_len, "invalid JSON");
        return ESP_ERR_INVALID_ARG;
    }
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cJSON *v;
    if (cJSON_IsNumber(v = cJSON_GetObjectItem(root, "mode"))) {
        int m = v->valueint;
        if (m < 0) m = 0;
        if (m > 2) m = 2;
        s_prof.mode = m;
    }
    if (cJSON_IsBool(v = cJSON_GetObjectItem(root, "auto_learn"))) {
        s_prof.auto_learn = cJSON_IsTrue(v) ? 1 : 0;
    }
    if (cJSON_IsBool(v = cJSON_GetObjectItem(root, "locked"))) {
        s_prof.locked = cJSON_IsTrue(v) ? 1 : 0;
    }
    save_profile_locked();
    xSemaphoreGive(s_lock);
    cJSON_Delete(root);
    return ESP_OK;
}

esp_err_t speaker_id_reset(void)
{
    if (!s_lock) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_enrolling = false;
    reset_profile_locked();
    save_profile_locked();
    xSemaphoreGive(s_lock);
    ESP_LOGI(TAG, "Voiceprint reset to empty (Guest mode)");
    return ESP_OK;
}

char *speaker_id_get_status_json_alloc(void)
{
    cJSON *o = cJSON_CreateObject();
    xSemaphoreTake(s_lock, portMAX_DELAY);
    cJSON_AddBoolToObject(o, "enrolled", s_prof.enrolled != 0);
    cJSON_AddNumberToObject(o, "samples", s_prof.sample_count);
    cJSON_AddNumberToObject(o, "target_samples", SPK_TARGET_SAMPLES);
    cJSON_AddNumberToObject(o, "mode", s_prof.mode);
    cJSON_AddNumberToObject(o, "threshold", mode_threshold(s_prof.mode));
    cJSON_AddBoolToObject(o, "auto_learn", s_prof.auto_learn != 0);
    cJSON_AddBoolToObject(o, "locked", s_prof.locked != 0);
    cJSON_AddNumberToObject(o, "adapt_count", s_prof.adapt_count);
    cJSON_AddNumberToObject(o, "last_score", s_last_score);
    cJSON_AddBoolToObject(o, "last_ok", s_last_ok);
    cJSON_AddBoolToObject(o, "enrolling", s_enrolling);
    xSemaphoreGive(s_lock);
    char *s = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return s;
}

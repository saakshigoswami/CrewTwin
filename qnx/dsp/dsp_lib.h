#ifndef CREWTWIN_DSP_LIB_H
#define CREWTWIN_DSP_LIB_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DSP_MAX_CHANNELS       4U
#define DSP_MAX_RATE_HZ        500U
#define DSP_WINDOW_SEC         2U
#define DSP_HOP_SEC            1U
#define DSP_MAX_WIN_SAMPLES    (DSP_MAX_RATE_HZ * DSP_WINDOW_SEC)
#define DSP_MAX_FFT_SIZE       1024U
#define DSP_MAD_BUF_LEN        256U
#define DSP_RECENT_BLINKS_MAX  64U
#define DSP_EYE_CLOSURE_SLOTS  750U /* 30 s at 25 Hz decimated rate */

typedef struct dsp_biquad {
    float b0, b1, b2;
    float a1, a2;
    float z1, z2;
} dsp_biquad_t;

typedef struct dsp_quality_cfg {
    float line_noise_ratio_max;
    float hf_noise_ratio_max;
    float flat_std_min_uv;
    float sat_abs_max_uv;
    float long_blink_ms;
} dsp_quality_cfg_t;

typedef struct dsp_features {
    uint64_t hop_index;
    double   timestamp_s;
    uint32_t sample_rate_hz;
    uint32_t channel_count;

    /* Per-channel band powers (uV^2) */
    float theta[DSP_MAX_CHANNELS];
    float alpha[DSP_MAX_CHANNELS];
    float beta[DSP_MAX_CHANNELS];
    float gamma[DSP_MAX_CHANNELS];

    /* Blink features from Fp1 / Fp2 */
    uint32_t blink_count;
    float    blink_rate_per_min;
    float    last_blink_duration_ms;
    bool     long_blink_flag;
    uint32_t long_blink_count_60s;
    /* Note: Sustained eye closure is not reliably detectable from frontal EEG alone. */
    float    eye_closure_fraction_30s;

    /* Signal quality metrics */
    float line_noise_ratio;
    float hf_noise_ratio;
    bool  flat_or_saturated;
    bool  signal_poor;
} dsp_features_t;

typedef struct dsp_blink_record {
    uint64_t end_sample;
    float    duration_ms;
} dsp_blink_record_t;

typedef struct dsp_ctx {
    uint32_t sample_rate_hz;
    uint32_t channel_count;
    uint32_t win_samples;
    uint32_t hop_samples;
    uint32_t fft_size;
    dsp_quality_cfg_t qcfg;

    /* Per-channel filter cascade: 0.5 Hz HP -> 40 Hz LP -> 50 Hz Notch */
    dsp_biquad_t hp[DSP_MAX_CHANNELS];
    dsp_biquad_t lp[DSP_MAX_CHANNELS];
    dsp_biquad_t notch[DSP_MAX_CHANNELS];

    /* Dedicated 0.1 Hz HP -> 40 Hz LP for Fp1/Fp2 blink duration preservation */
    dsp_biquad_t blink_hp[2];
    dsp_biquad_t blink_lp[2];

    /* 2-second circular buffers for raw and filtered samples */
    float    raw_ring[DSP_MAX_CHANNELS][DSP_MAX_WIN_SAMPLES];
    float    filt_ring[DSP_MAX_CHANNELS][DSP_MAX_WIN_SAMPLES];
    uint32_t ring_pos;
    uint64_t total_samples;
    uint64_t hop_index;
    uint32_t samples_since_hop;

    /* Blink detector state */
    uint32_t decim_factor;
    float    mad_buf[DSP_MAD_BUF_LEN];
    uint32_t mad_pos;
    uint32_t mad_count;
    float    blink_thresh_uv;

    bool     in_blink;
    uint32_t cur_blink_samples;
    uint32_t blink_count;
    float    last_blink_duration_ms;
    bool     long_blink_in_hop;

    dsp_blink_record_t recent_blinks[DSP_RECENT_BLINKS_MAX];
    uint32_t recent_blink_pos;
    uint32_t recent_blink_count;

    uint8_t  eye_closure_ring[DSP_EYE_CLOSURE_SLOTS];
    uint32_t eye_closure_pos;
    uint32_t eye_closure_count;
    uint32_t eye_closure_sum;
} dsp_ctx_t;

/* Biquad filter helpers */
void dsp_biquad_reset(dsp_biquad_t *bq);
void dsp_biquad_highpass(dsp_biquad_t *bq, float sample_rate_hz, float cutoff_hz, float q);
void dsp_biquad_lowpass(dsp_biquad_t *bq, float sample_rate_hz, float cutoff_hz, float q);
void dsp_biquad_notch(dsp_biquad_t *bq, float sample_rate_hz, float center_hz, float q);
float dsp_biquad_step(dsp_biquad_t *bq, float x);

/* Radix-2 in-place FFT (n must be a power of 2 <= DSP_MAX_FFT_SIZE) */
void dsp_fft_radix2(float *real, float *imag, uint32_t n);

/* Band power helper on a real signal segment using Hann window + zero-padded FFT */
float dsp_band_power(
    const float *samples,
    uint32_t win_len,
    uint32_t fft_size,
    float sample_rate_hz,
    float f_low_hz,
    float f_high_hz
);

/* DSP pipeline lifecycle */
void dsp_quality_cfg_defaults(dsp_quality_cfg_t *cfg);
int dsp_init(
    dsp_ctx_t *ctx,
    uint32_t sample_rate_hz,
    uint32_t channel_count,
    const dsp_quality_cfg_t *qcfg
);

/*
 * Feed one multi-channel sample (length = ctx->channel_count).
 * Returns 1 when a 1-second hop completes (and populates *out_features),
 * 0 otherwise, or -1 on invalid input.
 */
int dsp_process_sample(
    dsp_ctx_t *ctx,
    const float *sample_uv,
    dsp_features_t *out_features
);

#ifdef __cplusplus
}
#endif

#endif /* CREWTWIN_DSP_LIB_H */

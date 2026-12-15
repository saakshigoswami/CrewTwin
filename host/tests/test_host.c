#include "../../qnx/dsp/dsp_lib.h"
#include "../../qnx/state/state_lib.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void test_biquad_responses(void)
{
    const float fs = 250.0f;
    dsp_biquad_t hp, lp, notch;
    dsp_biquad_highpass(&hp, fs, 0.5f, 0.70710678f);
    dsp_biquad_lowpass(&lp, fs, 40.0f, 0.70710678f);
    dsp_biquad_notch(&notch, fs, 50.0f, 15.0f);

    /* 1. High-pass rejects DC */
    float y_dc = 0.0f;
    for (int i = 0; i < 2000; ++i) {
        y_dc = dsp_biquad_step(&hp, 100.0f);
    }
    assert(fabsf(y_dc) < 0.5f);

    /* 2. Low-pass attenuates 80 Hz vs 10 Hz */
    float rms_10 = 0.0f, rms_80 = 0.0f;
    dsp_biquad_reset(&lp);
    for (int i = 0; i < 500; ++i) {
        float x = sinf(2.0f * (float)M_PI * 10.0f * (float)i / fs);
        float y = dsp_biquad_step(&lp, x);
        if (i >= 250) rms_10 += y * y;
    }
    dsp_biquad_reset(&lp);
    for (int i = 0; i < 500; ++i) {
        float x = sinf(2.0f * (float)M_PI * 80.0f * (float)i / fs);
        float y = dsp_biquad_step(&lp, x);
        if (i >= 250) rms_80 += y * y;
    }
    assert(rms_80 < rms_10 * 0.05f);

    /* 3. 50 Hz notch attenuates 50 Hz while passing 10 Hz */
    float rms_n50 = 0.0f, rms_n10 = 0.0f;
    dsp_biquad_reset(&notch);
    for (int i = 0; i < 1000; ++i) {
        float x = sinf(2.0f * (float)M_PI * 50.0f * (float)i / fs);
        float y = dsp_biquad_step(&notch, x);
        if (i >= 500) rms_n50 += y * y;
    }
    dsp_biquad_reset(&notch);
    for (int i = 0; i < 1000; ++i) {
        float x = sinf(2.0f * (float)M_PI * 10.0f * (float)i / fs);
        float y = dsp_biquad_step(&notch, x);
        if (i >= 500) rms_n10 += y * y;
    }
    assert(rms_n50 < rms_n10 * 0.02f);
    printf("  [PASS] test_biquad_responses\n");
}

static void test_fft_known_sine(void)
{
    const uint32_t n = 256U;
    const float fs = 256.0f;
    float real[256];
    float imag[256];

    for (uint32_t i = 0U; i < n; ++i) {
        real[i] = 10.0f * sinf(2.0f * (float)M_PI * 10.0f * (float)i / fs);
        imag[i] = 0.0f;
    }
    dsp_fft_radix2(real, imag, n);

    uint32_t peak_bin = 0U;
    float peak_mag = 0.0f;
    for (uint32_t k = 1U; k < n / 2U; ++k) {
        float mag = sqrtf(real[k] * real[k] + imag[k] * imag[k]);
        if (mag > peak_mag) {
            peak_mag = mag;
            peak_bin = k;
        }
    }
    assert(peak_bin == 10U);
    assert(peak_mag > 1200.0f);
    printf("  [PASS] test_fft_known_sine\n");
}

static void test_band_power_tones(void)
{
    const uint32_t fs = 250U;
    const uint32_t win = 500U;
    const uint32_t fft_n = 512U;
    float sig[500];

    /* 10 Hz alpha tone */
    for (uint32_t i = 0U; i < win; ++i) {
        sig[i] = 20.0f * sinf(2.0f * (float)M_PI * 10.0f * (float)i / (float)fs);
    }
    float p_theta = dsp_band_power(sig, win, fft_n, (float)fs, 4.0f, 8.0f);
    float p_alpha = dsp_band_power(sig, win, fft_n, (float)fs, 8.0f, 12.0f);
    float p_beta  = dsp_band_power(sig, win, fft_n, (float)fs, 13.0f, 30.0f);
    assert(p_alpha > p_theta * 10.0f);
    assert(p_alpha > p_beta * 10.0f);

    /* 6 Hz theta tone */
    for (uint32_t i = 0U; i < win; ++i) {
        sig[i] = 20.0f * sinf(2.0f * (float)M_PI * 6.0f * (float)i / (float)fs);
    }
    p_theta = dsp_band_power(sig, win, fft_n, (float)fs, 4.0f, 8.0f);
    p_alpha = dsp_band_power(sig, win, fft_n, (float)fs, 8.0f, 12.0f);
    assert(p_theta > p_alpha * 10.0f);
    printf("  [PASS] test_band_power_tones\n");
}

static void test_blink_detector(void)
{
    dsp_ctx_t ctx;
    assert(dsp_init(&ctx, 250U, 4U, NULL) == 0);

    dsp_features_t feat;
    int got_hop = 0;

    /* Feed 6 seconds: one 300ms blink at t=2.0s, one 1100ms long blink at t=4.2s */
    for (int i = 0; i < 6 * 250; ++i) {
        float t = (float)i / 250.0f;
        float blink = 0.0f;
        if (t >= 2.0f && t <= 2.30f) {
            float u = (t - 2.0f) / 0.30f;
            blink = 160.0f * 0.5f * (1.0f - cosf(2.0f * (float)M_PI * u));
        } else if (t >= 4.2f && t <= 5.30f) {
            float u = (t - 4.2f) / 1.10f;
            blink = 160.0f * 0.5f * (1.0f - cosf(2.0f * (float)M_PI * u));
        }
        float sample[4] = {blink, blink, 0.0f, 0.0f};
        if (dsp_process_sample(&ctx, sample, &feat) == 1) {
            got_hop = 1;
        }
    }
    assert(got_hop == 1);
    assert(feat.blink_count >= 2U);
    assert(feat.long_blink_count_60s >= 1U);
    printf("  [PASS] test_blink_detector (blinks=%u, long=%u, last=%.1fms)\n",
           feat.blink_count, feat.long_blink_count_60s, feat.last_blink_duration_ms);
}

static dsp_features_t make_feat(double ts, float theta_fz, float alpha_pz, float beta_fz_pz, bool poor)
{
    dsp_features_t f;
    memset(&f, 0, sizeof(f));
    f.timestamp_s = ts;
    f.sample_rate_hz = 250U;
    f.channel_count = 4U;
    f.theta[2] = theta_fz;
    f.theta[3] = theta_fz * 0.5f;
    f.alpha[2] = alpha_pz;
    f.alpha[3] = alpha_pz;
    f.beta[2]  = beta_fz_pz;
    f.beta[3]  = beta_fz_pz;
    f.signal_poor = poor;
    return f;
}

static void test_state_machine_and_hysteresis(void)
{
    crewt_config_t cfg;
    state_config_defaults(&cfg);
    cfg.baseline_seconds = 10U;
    cfg.confirm_seconds = 3U;
    cfg.clear_seconds = 2U;

    crewt_state_ctx_t sctx;
    state_init(&sctx, &cfg);
    crewt_state_out_t out;

    /* 1. Calibration phase (9 hops -> CALIBRATING, then OK) */
    for (int t = 1; t <= 9; ++t) {
        float jitter = (t % 2 == 0) ? 1.0f : -1.0f;
        dsp_features_t f = make_feat((double)t, 10.0f + jitter, 20.0f, 20.0f, false);
        state_update(&sctx, &f, &out);
        assert(out.state == CREWT_STATE_CALIBRATING);
    }

    /* Next normal hop -> OK */
    dsp_features_t f_ok = make_feat(10.0, 10.0f, 20.0f, 20.0f, false);
    state_update(&sctx, &f_ok, &out);
    assert(out.state == CREWT_STATE_OK);

    /* 2. Signal poor overrides state */
    dsp_features_t f_poor = make_feat(11.0, 10.0f, 20.0f, 20.0f, true);
    state_update(&sctx, &f_poor, &out);
    assert(out.state == CREWT_STATE_SIGNAL_POOR);
    assert(out.confidence == 0.0f);

    /* 3. High D -> ALERT_DROWSY after confirm_seconds (3s) */
    for (int t = 12; t <= 14; ++t) {
        dsp_features_t f_drowsy = make_feat((double)t, 40.0f, 60.0f, 5.0f, false);
        state_update(&sctx, &f_drowsy, &out);
    }
    assert(out.state == CREWT_STATE_ALERT_DROWSY);

    /* 4. Clear back to OK after clear_seconds (2s) */
    for (int t = 15; t <= 16; ++t) {
        dsp_features_t f_norm = make_feat((double)t, 10.0f, 20.0f, 20.0f, false);
        state_update(&sctx, &f_norm, &out);
    }
    assert(out.state == CREWT_STATE_OK);

    /* 5. High L (theta(Fz) up, alpha(Pz) down, beta up so D stays low) -> CAUTION_OVERLOADED */
    for (int t = 17; t <= 19; ++t) {
        dsp_features_t f_load = make_feat((double)t, 30.0f, 5.0f, 25.0f, false);
        state_update(&sctx, &f_load, &out);
    }
    assert(out.state == CREWT_STATE_CAUTION_OVERLOADED);
    printf("  [PASS] test_state_machine_and_hysteresis\n");
}

static void test_occipital_alpha_dsp(void)
{
    /* 10 Hz posterior rhythm present only on O1/O2: alpha must show up on channels 4 and 5. */
    dsp_ctx_t ctx;
    assert(dsp_init(&ctx, 250U, 6U, NULL) == 0);
    dsp_features_t feat;
    memset(&feat, 0, sizeof(feat));
    int got_hop = 0;
    for (int i = 0; i < 6 * 250; ++i) {
        float t = (float)i / 250.0f;
        float s[6] = {0};
        for (int c = 0; c < 6; ++c) {
            s[c] = 2.0f * sinf(2.0f * (float)M_PI * 23.0f * t + (float)c); /* low-level beta everywhere */
        }
        s[4] += 25.0f * sinf(2.0f * (float)M_PI * 10.0f * t);
        s[5] += 25.0f * sinf(2.0f * (float)M_PI * 10.0f * t + 0.3f);
        if (dsp_process_sample(&ctx, s, &feat) == 1) {
            got_hop = 1;
        }
    }
    assert(got_hop == 1);
    assert(feat.channel_count == 6U);
    assert(feat.alpha[4] > 10.0f * feat.alpha[3]);
    assert(feat.alpha[5] > 10.0f * feat.alpha[2]);
    printf("  [PASS] test_occipital_alpha_dsp (alpha O1=%.1f O2=%.1f Pz=%.2f)\n",
           feat.alpha[4], feat.alpha[5], feat.alpha[3]);
}

static void test_state_uses_occipital_alpha(void)
{
    crewt_config_t cfg;
    state_config_defaults(&cfg);
    assert(cfg.channel_count == 6U);
    crewt_state_ctx_t sctx;
    state_init(&sctx, &cfg);
    crewt_state_out_t out;

    /* Six-channel features: weak Pz alpha, strong occipital alpha. */
    dsp_features_t f;
    memset(&f, 0, sizeof(f));
    f.timestamp_s = 1.0;
    f.sample_rate_hz = 250U;
    f.channel_count = 6U;
    f.theta[2] = 10.0f; f.theta[3] = 10.0f;
    f.alpha[2] = 5.0f;  f.alpha[3] = 5.0f;  f.alpha[4] = 40.0f; f.alpha[5] = 60.0f;
    f.beta[2] = 20.0f;  f.beta[3] = 20.0f;
    f.gamma[2] = 2.0f;  f.gamma[3] = 4.0f;
    state_update(&sctx, &f, &out);
    assert(out.occipital_alpha);
    assert(fabsf(out.alpha_mean - 50.0f) < 1e-3f);          /* mean(O1, O2) */
    assert(fabsf(out.L - (10.0f / 50.0f)) < 1e-4f);         /* theta(Fz) / occipital alpha */
    assert(fabsf(out.D - ((10.0f + 50.0f) / 20.0f)) < 1e-4f);
    assert(fabsf(out.gamma_mean - 3.0f) < 1e-4f);

    /* Four-channel stream: legacy fallback (Pz alpha, mean of Fz/Pz) is unchanged. */
    state_init(&sctx, &cfg);
    f.channel_count = 4U;
    state_update(&sctx, &f, &out);
    assert(!out.occipital_alpha);
    assert(fabsf(out.alpha_mean - 5.0f) < 1e-4f);
    assert(fabsf(out.L - (10.0f / 5.0f)) < 1e-4f);
    printf("  [PASS] test_state_uses_occipital_alpha\n");
}

int main(void)
{
    printf("Running CrewTwin host C99 unit tests...\n");
    test_occipital_alpha_dsp();
    test_state_uses_occipital_alpha();
    test_biquad_responses();
    test_fft_known_sine();
    test_band_power_tones();
    test_blink_detector();
    test_state_machine_and_hysteresis();
    printf("All host C99 unit tests PASSED.\n");
    return 0;
}

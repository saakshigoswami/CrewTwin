#include "dsp_lib.h"

#include <math.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static uint32_t next_pow2(uint32_t v)
{
    uint32_t p = 1U;
    while (p < v && p < DSP_MAX_FFT_SIZE) {
        p <<= 1U;
    }
    return p;
}

void dsp_biquad_reset(dsp_biquad_t *bq)
{
    bq->z1 = 0.0f;
    bq->z2 = 0.0f;
}

void dsp_biquad_highpass(dsp_biquad_t *bq, float sample_rate_hz, float cutoff_hz, float q)
{
    double w0 = 2.0 * M_PI * (double)cutoff_hz / (double)sample_rate_hz;
    double cosw = cos(w0);
    double sinw = sin(w0);
    double alpha = sinw / (2.0 * (double)q);
    double a0 = 1.0 + alpha;

    bq->b0 = (float)(((1.0 + cosw) * 0.5) / a0);
    bq->b1 = (float)(-(1.0 + cosw) / a0);
    bq->b2 = bq->b0;
    bq->a1 = (float)((-2.0 * cosw) / a0);
    bq->a2 = (float)((1.0 - alpha) / a0);
    dsp_biquad_reset(bq);
}

void dsp_biquad_lowpass(dsp_biquad_t *bq, float sample_rate_hz, float cutoff_hz, float q)
{
    double w0 = 2.0 * M_PI * (double)cutoff_hz / (double)sample_rate_hz;
    double cosw = cos(w0);
    double sinw = sin(w0);
    double alpha = sinw / (2.0 * (double)q);
    double a0 = 1.0 + alpha;

    bq->b0 = (float)(((1.0 - cosw) * 0.5) / a0);
    bq->b1 = (float)((1.0 - cosw) / a0);
    bq->b2 = bq->b0;
    bq->a1 = (float)((-2.0 * cosw) / a0);
    bq->a2 = (float)((1.0 - alpha) / a0);
    dsp_biquad_reset(bq);
}

void dsp_biquad_notch(dsp_biquad_t *bq, float sample_rate_hz, float center_hz, float q)
{
    double w0 = 2.0 * M_PI * (double)center_hz / (double)sample_rate_hz;
    double cosw = cos(w0);
    double sinw = sin(w0);
    double alpha = sinw / (2.0 * (double)q);
    double a0 = 1.0 + alpha;

    bq->b0 = (float)(1.0 / a0);
    bq->b1 = (float)((-2.0 * cosw) / a0);
    bq->b2 = bq->b0;
    bq->a1 = (float)((-2.0 * cosw) / a0);
    bq->a2 = (float)((1.0 - alpha) / a0);
    dsp_biquad_reset(bq);
}

float dsp_biquad_step(dsp_biquad_t *bq, float x)
{
    float y = bq->b0 * x + bq->z1;
    bq->z1 = bq->b1 * x - bq->a1 * y + bq->z2;
    bq->z2 = bq->b2 * x - bq->a2 * y;
    return y;
}

void dsp_fft_radix2(float *real, float *imag, uint32_t n)
{
    /* Bit-reversal permutation */
    uint32_t j = 0U;
    for (uint32_t i = 0U; i < n; ++i) {
        if (i < j) {
            float tr = real[i];
            float ti = imag[i];
            real[i] = real[j];
            imag[i] = imag[j];
            real[j] = tr;
            imag[j] = ti;
        }
        uint32_t m = n >> 1U;
        while (m >= 1U && j >= m) {
            j -= m;
            m >>= 1U;
        }
        j += m;
    }

    /* Cooley-Tukey butterfly stages */
    for (uint32_t len = 2U; len <= n; len <<= 1U) {
        double angle = -2.0 * M_PI / (double)len;
        float wlen_r = (float)cos(angle);
        float wlen_i = (float)sin(angle);
        uint32_t half = len >> 1U;

        for (uint32_t i = 0U; i < n; i += len) {
            float wr = 1.0f;
            float wi = 0.0f;
            for (uint32_t k = 0U; k < half; ++k) {
                uint32_t idx1 = i + k;
                uint32_t idx2 = idx1 + half;
                float ur = real[idx1];
                float ui = imag[idx1];
                float vr = real[idx2] * wr - imag[idx2] * wi;
                float vi = real[idx2] * wi + imag[idx2] * wr;

                real[idx1] = ur + vr;
                imag[idx1] = ui + vi;
                real[idx2] = ur - vr;
                imag[idx2] = ui - vi;

                float next_wr = wr * wlen_r - wi * wlen_i;
                wi = wr * wlen_i + wi * wlen_r;
                wr = next_wr;
            }
        }
    }
}

static void compute_one_sided_psd(
    const float *samples,
    uint32_t win_len,
    uint32_t fft_size,
    bool subtract_mean,
    float *out_psd
)
{
    float real[DSP_MAX_FFT_SIZE];
    float imag[DSP_MAX_FFT_SIZE];

    memset(real, 0, sizeof(real));
    memset(imag, 0, sizeof(imag));

    float mean = 0.0f;
    if (subtract_mean && win_len > 0U) {
        for (uint32_t i = 0U; i < win_len; ++i) {
            mean += samples[i];
        }
        mean /= (float)win_len;
    }

    double win_sq_sum = 0.0;
    for (uint32_t i = 0U; i < win_len; ++i) {
        double w = 1.0;
        if (win_len > 1U) {
            w = 0.5 * (1.0 - cos(2.0 * M_PI * (double)i / (double)(win_len - 1U)));
        }
        real[i] = (float)(((double)(samples[i] - mean)) * w);
        win_sq_sum += w * w;
    }
    if (win_sq_sum <= 1e-12) {
        win_sq_sum = 1.0;
    }

    dsp_fft_radix2(real, imag, fft_size);

    uint32_t half_bins = fft_size / 2U;
    for (uint32_t k = 0U; k <= half_bins; ++k) {
        double mag2 = (double)real[k] * (double)real[k] + (double)imag[k] * (double)imag[k];
        double scale = (k == 0U || k == half_bins) ? 1.0 : 2.0;
        /* Normalized power per bin; sum over all bins approximates mean-square amplitude */
        out_psd[k] = (float)((scale * mag2) / ((double)fft_size * win_sq_sum));
    }
}

static float sum_psd_band(
    const float *psd,
    uint32_t fft_size,
    float sample_rate_hz,
    float f_low_hz,
    float f_high_hz
)
{
    float df = sample_rate_hz / (float)fft_size;
    uint32_t half_bins = fft_size / 2U;
    float sum = 0.0f;
    for (uint32_t k = 1U; k <= half_bins; ++k) {
        float f = (float)k * df;
        if (f >= f_low_hz && f <= f_high_hz) {
            sum += psd[k];
        }
    }
    return sum;
}

float dsp_band_power(
    const float *samples,
    uint32_t win_len,
    uint32_t fft_size,
    float sample_rate_hz,
    float f_low_hz,
    float f_high_hz
)
{
    float psd[DSP_MAX_FFT_SIZE / 2U + 1U];
    if (!samples || win_len == 0U || fft_size < win_len || fft_size > DSP_MAX_FFT_SIZE) {
        return 0.0f;
    }
    compute_one_sided_psd(samples, win_len, fft_size, true, psd);
    return sum_psd_band(psd, fft_size, sample_rate_hz, f_low_hz, f_high_hz);
}

static void sort_floats(float *arr, uint32_t n)
{
    for (uint32_t i = 1U; i < n; ++i) {
        float key = arr[i];
        int32_t j = (int32_t)i - 1;
        while (j >= 0 && arr[j] > key) {
            arr[j + 1] = arr[j];
            --j;
        }
        arr[j + 1] = key;
    }
}

static float compute_mad_threshold(const float *buf, uint32_t count)
{
    if (count < 16U) {
        return 60.0f;
    }
    float tmp[DSP_MAD_BUF_LEN];
    memcpy(tmp, buf, count * sizeof(float));
    sort_floats(tmp, count);
    float median = tmp[count / 2U];

    for (uint32_t i = 0U; i < count; ++i) {
        tmp[i] = fabsf(buf[i] - median);
    }
    sort_floats(tmp, count);
    float mad = tmp[count / 2U];

    float thresh = median + 4.5f * 1.4826f * mad;
    if (thresh < 45.0f) {
        thresh = 45.0f;
    }
    return thresh;
}

void dsp_quality_cfg_defaults(dsp_quality_cfg_t *cfg)
{
    cfg->line_noise_ratio_max = 0.35f;
    cfg->hf_noise_ratio_max = 0.45f;
    cfg->flat_std_min_uv = 0.25f;
    cfg->sat_abs_max_uv = 500.0f;
    cfg->long_blink_ms = 500.0f;
}

int dsp_init(
    dsp_ctx_t *ctx,
    uint32_t sample_rate_hz,
    uint32_t channel_count,
    const dsp_quality_cfg_t *qcfg
)
{
    if (!ctx || sample_rate_hz == 0U || sample_rate_hz > DSP_MAX_RATE_HZ ||
        channel_count == 0U || channel_count > DSP_MAX_CHANNELS) {
        return -1;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->sample_rate_hz = sample_rate_hz;
    ctx->channel_count = channel_count;
    ctx->win_samples = sample_rate_hz * DSP_WINDOW_SEC;
    ctx->hop_samples = sample_rate_hz * DSP_HOP_SEC;
    ctx->fft_size = next_pow2(ctx->win_samples);
    if (qcfg) {
        ctx->qcfg = *qcfg;
    } else {
        dsp_quality_cfg_defaults(&ctx->qcfg);
    }

    const float butterworth_q = 0.70710678f;
    for (uint32_t ch = 0U; ch < channel_count; ++ch) {
        dsp_biquad_highpass(&ctx->hp[ch], (float)sample_rate_hz, 0.5f, butterworth_q);
        dsp_biquad_lowpass(&ctx->lp[ch], (float)sample_rate_hz, 40.0f, butterworth_q);
        dsp_biquad_notch(&ctx->notch[ch], (float)sample_rate_hz, 50.0f, 15.0f);
    }
    for (uint32_t ch = 0U; ch < 2U; ++ch) {
        dsp_biquad_highpass(&ctx->blink_hp[ch], (float)sample_rate_hz, 0.1f, butterworth_q);
        dsp_biquad_lowpass(&ctx->blink_lp[ch], (float)sample_rate_hz, 40.0f, butterworth_q);
    }

    ctx->decim_factor = sample_rate_hz / 25U;
    if (ctx->decim_factor == 0U) {
        ctx->decim_factor = 1U;
    }
    ctx->blink_thresh_uv = 60.0f;
    return 0;
}

static void update_blink_detector(dsp_ctx_t *ctx, float fp1_filt, float fp2_filt)
{
    float frontal = fabsf(0.5f * (fp1_filt + fp2_filt));
    bool above = (frontal > ctx->blink_thresh_uv);

    /* Update decimated MAD baseline and 30 s eye-closure ring at ~25 Hz */
    if ((ctx->total_samples % ctx->decim_factor) == 0U) {
        ctx->mad_buf[ctx->mad_pos] = frontal;
        ctx->mad_pos = (ctx->mad_pos + 1U) % DSP_MAD_BUF_LEN;
        if (ctx->mad_count < DSP_MAD_BUF_LEN) {
            ctx->mad_count++;
        }
        if ((ctx->mad_pos % 25U) == 0U) {
            ctx->blink_thresh_uv = compute_mad_threshold(ctx->mad_buf, ctx->mad_count);
        }

        uint8_t flag = above ? 1U : 0U;
        if (ctx->eye_closure_count == DSP_EYE_CLOSURE_SLOTS) {
            ctx->eye_closure_sum -= ctx->eye_closure_ring[ctx->eye_closure_pos];
        } else {
            ctx->eye_closure_count++;
        }
        ctx->eye_closure_ring[ctx->eye_closure_pos] = flag;
        ctx->eye_closure_sum += flag;
        ctx->eye_closure_pos = (ctx->eye_closure_pos + 1U) % DSP_EYE_CLOSURE_SLOTS;
    }

    uint32_t min_samples = (uint32_t)(0.08f * (float)ctx->sample_rate_hz);
    uint32_t max_samples = (uint32_t)(2.00f * (float)ctx->sample_rate_hz);
    if (min_samples < 1U) {
        min_samples = 1U;
    }

    if (above) {
        ctx->in_blink = true;
        ctx->cur_blink_samples++;
    } else if (ctx->in_blink) {
        if (ctx->cur_blink_samples >= min_samples && ctx->cur_blink_samples <= max_samples) {
            float dur_ms = 1000.0f * (float)ctx->cur_blink_samples / (float)ctx->sample_rate_hz;
            ctx->blink_count++;
            ctx->last_blink_duration_ms = dur_ms;
            if (dur_ms > ctx->qcfg.long_blink_ms) {
                ctx->long_blink_in_hop = true;
            }
            ctx->recent_blinks[ctx->recent_blink_pos].end_sample = ctx->total_samples;
            ctx->recent_blinks[ctx->recent_blink_pos].duration_ms = dur_ms;
            ctx->recent_blink_pos = (ctx->recent_blink_pos + 1U) % DSP_RECENT_BLINKS_MAX;
            if (ctx->recent_blink_count < DSP_RECENT_BLINKS_MAX) {
                ctx->recent_blink_count++;
            }
        }
        ctx->in_blink = false;
        ctx->cur_blink_samples = 0U;
    }
}

static void extract_ordered_window(
    const float *ring,
    uint32_t ring_pos,
    uint32_t win_samples,
    float *out_linear
)
{
    uint32_t first_part = win_samples - ring_pos;
    memcpy(out_linear, &ring[ring_pos], first_part * sizeof(float));
    if (ring_pos > 0U) {
        memcpy(&out_linear[first_part], &ring[0], ring_pos * sizeof(float));
    }
}

static void compute_hop_features(dsp_ctx_t *ctx, dsp_features_t *out)
{
    float linear[DSP_MAX_WIN_SAMPLES];
    float psd[DSP_MAX_FFT_SIZE / 2U + 1U];

    memset(out, 0, sizeof(*out));
    out->hop_index = ctx->hop_index;
    out->timestamp_s = (double)ctx->total_samples / (double)ctx->sample_rate_hz;
    out->sample_rate_hz = ctx->sample_rate_hz;
    out->channel_count = ctx->channel_count;

    float max_line_ratio = 0.0f;
    float max_hf_ratio = 0.0f;
    bool any_flat_or_sat = false;

    for (uint32_t ch = 0U; ch < ctx->channel_count; ++ch) {
        /* 1. Band powers on filtered signal */
        extract_ordered_window(ctx->filt_ring[ch], ctx->ring_pos, ctx->win_samples, linear);
        compute_one_sided_psd(linear, ctx->win_samples, ctx->fft_size, true, psd);

        out->theta[ch] = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 4.0f, 8.0f);
        out->alpha[ch] = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 8.0f, 12.0f);
        out->beta[ch]  = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 13.0f, 30.0f);
        out->gamma[ch] = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 30.0f, 40.0f);

        /* 2. Signal quality on raw signal */
        extract_ordered_window(ctx->raw_ring[ch], ctx->ring_pos, ctx->win_samples, linear);

        double sum = 0.0;
        double sum_sq = 0.0;
        float max_abs = 0.0f;
        for (uint32_t i = 0U; i < ctx->win_samples; ++i) {
            float v = linear[i];
            float av = fabsf(v);
            if (av > max_abs) {
                max_abs = av;
            }
            sum += (double)v;
            sum_sq += (double)v * (double)v;
        }
        double mean = sum / (double)ctx->win_samples;
        double var = (sum_sq / (double)ctx->win_samples) - (mean * mean);
        float std_uv = (var > 0.0) ? (float)sqrt(var) : 0.0f;

        if (std_uv < ctx->qcfg.flat_std_min_uv || max_abs > ctx->qcfg.sat_abs_max_uv) {
            any_flat_or_sat = true;
        }

        compute_one_sided_psd(linear, ctx->win_samples, ctx->fft_size, true, psd);
        float nyq_cap = 0.48f * (float)ctx->sample_rate_hz;
        float total_p = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 1.0f, fminf(60.0f, nyq_cap));
        if (total_p > 1e-6f) {
            float line_p = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 48.0f, 52.0f);
            float hf_p = sum_psd_band(psd, ctx->fft_size, (float)ctx->sample_rate_hz, 30.0f, fminf(60.0f, nyq_cap));
            float lr = line_p / total_p;
            float hr = hf_p / total_p;
            if (lr > max_line_ratio) {
                max_line_ratio = lr;
            }
            if (hr > max_hf_ratio) {
                max_hf_ratio = hr;
            }
        }
    }

    out->line_noise_ratio = max_line_ratio;
    out->hf_noise_ratio = max_hf_ratio;
    out->flat_or_saturated = any_flat_or_sat;
    out->signal_poor = any_flat_or_sat ||
                       (max_line_ratio > ctx->qcfg.line_noise_ratio_max) ||
                       (max_hf_ratio > ctx->qcfg.hf_noise_ratio_max);

    /* Blink metrics over last 60 seconds */
    uint64_t window_60s_samples = (uint64_t)ctx->sample_rate_hz * 60ULL;
    uint64_t cutoff = (ctx->total_samples > window_60s_samples)
                          ? (ctx->total_samples - window_60s_samples)
                          : 0ULL;
    uint32_t blinks_60s = 0U;
    uint32_t long_60s = 0U;
    for (uint32_t i = 0U; i < ctx->recent_blink_count; ++i) {
        if (ctx->recent_blinks[i].end_sample >= cutoff) {
            blinks_60s++;
            if (ctx->recent_blinks[i].duration_ms > ctx->qcfg.long_blink_ms) {
                long_60s++;
            }
        }
    }
    double elapsed_min = (double)ctx->total_samples / ((double)ctx->sample_rate_hz * 60.0);
    if (elapsed_min > 1.0) {
        elapsed_min = 1.0;
    }
    out->blink_count = ctx->blink_count;
    out->blink_rate_per_min = (elapsed_min > 0.0) ? (float)((double)blinks_60s / elapsed_min) : 0.0f;
    out->last_blink_duration_ms = ctx->last_blink_duration_ms;
    out->long_blink_flag = ctx->long_blink_in_hop;
    out->long_blink_count_60s = long_60s;
    out->eye_closure_fraction_30s = (ctx->eye_closure_count > 0U)
                                        ? ((float)ctx->eye_closure_sum / (float)ctx->eye_closure_count)
                                        : 0.0f;

    ctx->long_blink_in_hop = false;
}

int dsp_process_sample(
    dsp_ctx_t *ctx,
    const float *sample_uv,
    dsp_features_t *out_features
)
{
    if (!ctx || !sample_uv) {
        return -1;
    }

    for (uint32_t ch = 0U; ch < ctx->channel_count; ++ch) {
        float raw = sample_uv[ch];
        float y = dsp_biquad_step(&ctx->hp[ch], raw);
        y = dsp_biquad_step(&ctx->lp[ch], y);
        y = dsp_biquad_step(&ctx->notch[ch], y);

        ctx->raw_ring[ch][ctx->ring_pos] = raw;
        ctx->filt_ring[ch][ctx->ring_pos] = y;
    }

    ctx->ring_pos = (ctx->ring_pos + 1U) % ctx->win_samples;
    ctx->total_samples++;
    ctx->samples_since_hop++;

    float fp1 = dsp_biquad_step(&ctx->blink_lp[0], dsp_biquad_step(&ctx->blink_hp[0], sample_uv[0]));
    float fp2 = (ctx->channel_count > 1U)
                    ? dsp_biquad_step(&ctx->blink_lp[1], dsp_biquad_step(&ctx->blink_hp[1], sample_uv[1]))
                    : fp1;
    update_blink_detector(ctx, fp1, fp2);

    if (ctx->total_samples >= ctx->win_samples && ctx->samples_since_hop >= ctx->hop_samples) {
        ctx->samples_since_hop = 0U;
        if (out_features) {
            compute_hop_features(ctx, out_features);
        }
        ctx->hop_index++;
        return 1;
    }

    return 0;
}

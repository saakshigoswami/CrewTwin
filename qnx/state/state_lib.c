#include "state_lib.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static void welford_push(crewt_welford_t *w, double x)
{
    w->count++;
    double delta = x - w->mean;
    w->mean += delta / (double)w->count;
    double delta2 = x - w->mean;
    w->m2 += delta * delta2;
}

static float welford_std(const crewt_welford_t *w)
{
    if (w->count < 2U) {
        return 0.1f;
    }
    double var = w->m2 / (double)(w->count - 1U);
    float s = (var > 0.0) ? (float)sqrt(var) : 0.0f;
    float floor_s = 0.25f * fabsf((float)w->mean);
    if (floor_s < 0.10f) {
        floor_s = 0.10f;
    }
    return (s > floor_s) ? s : floor_s;
}

void state_config_defaults(crewt_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->udp_port = 5005U;
    cfg->sample_rate_hz = 250U;
    cfg->channel_count = 6U;
    cfg->samples_per_packet = 25U;

    dsp_quality_cfg_defaults(&cfg->quality);

    cfg->baseline_seconds = 60U;
    cfg->adaptive_baseline_alpha = 0.0f;
    cfg->d_caution_z = 1.0f;
    cfg->d_alert_z = 2.0f;
    cfg->l_caution_z = 1.0f;
    cfg->confirm_seconds = 10U;
    cfg->clear_margin_z = 0.5f;
    cfg->clear_seconds = 5U;
    cfg->long_blink_rate_alert_per_min = 6.0f;

    cfg->prio_acq_rx = 50;
    cfg->prio_acq_tx = 45;
    cfg->prio_dsp = 40;
    cfg->prio_state = 30;
    cfg->prio_ui = 20;

    snprintf(cfg->flight_log_path, sizeof(cfg->flight_log_path), "%s", "/tmp/crewtwin_flight.csv");
}

static char *trim_ws(char *s)
{
    while (*s && isspace((unsigned char)*s)) {
        ++s;
    }
    size_t len = strlen(s);
    while (len > 0U && isspace((unsigned char)s[len - 1U])) {
        s[--len] = '\0';
    }
    return s;
}

int state_config_load(const char *path, crewt_config_t *cfg)
{
    state_config_defaults(cfg);
    if (!path) {
        return -1;
    }
    FILE *fp = fopen(path, "r");
    if (!fp) {
        return -1;
    }

    char line[512];
    while (fgets(line, sizeof(line), fp) != NULL) {
        char *p = trim_ws(line);
        if (*p == '\0' || *p == '#') {
            continue;
        }
        char *eq = strchr(p, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        char *key = trim_ws(p);
        char *val = trim_ws(eq + 1);

        if (strcmp(key, "udp_port") == 0) {
            cfg->udp_port = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "sample_rate_hz") == 0) {
            cfg->sample_rate_hz = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "channel_count") == 0) {
            cfg->channel_count = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "samples_per_packet") == 0) {
            cfg->samples_per_packet = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "line_noise_ratio_max") == 0) {
            cfg->quality.line_noise_ratio_max = strtof(val, NULL);
        } else if (strcmp(key, "hf_noise_ratio_max") == 0) {
            cfg->quality.hf_noise_ratio_max = strtof(val, NULL);
        } else if (strcmp(key, "flat_std_min_uv") == 0) {
            cfg->quality.flat_std_min_uv = strtof(val, NULL);
        } else if (strcmp(key, "sat_abs_max_uv") == 0) {
            cfg->quality.sat_abs_max_uv = strtof(val, NULL);
        } else if (strcmp(key, "long_blink_ms") == 0) {
            cfg->quality.long_blink_ms = strtof(val, NULL);
        } else if (strcmp(key, "baseline_seconds") == 0) {
            cfg->baseline_seconds = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "adaptive_baseline_alpha") == 0) {
            cfg->adaptive_baseline_alpha = strtof(val, NULL);
        } else if (strcmp(key, "d_caution_z") == 0) {
            cfg->d_caution_z = strtof(val, NULL);
        } else if (strcmp(key, "d_alert_z") == 0) {
            cfg->d_alert_z = strtof(val, NULL);
        } else if (strcmp(key, "l_caution_z") == 0) {
            cfg->l_caution_z = strtof(val, NULL);
        } else if (strcmp(key, "confirm_seconds") == 0) {
            cfg->confirm_seconds = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "clear_margin_z") == 0) {
            cfg->clear_margin_z = strtof(val, NULL);
        } else if (strcmp(key, "clear_seconds") == 0) {
            cfg->clear_seconds = (uint32_t)strtoul(val, NULL, 10);
        } else if (strcmp(key, "long_blink_rate_alert_per_min") == 0) {
            cfg->long_blink_rate_alert_per_min = strtof(val, NULL);
        } else if (strcmp(key, "prio_acq_rx") == 0) {
            cfg->prio_acq_rx = (int)strtol(val, NULL, 10);
        } else if (strcmp(key, "prio_acq_tx") == 0) {
            cfg->prio_acq_tx = (int)strtol(val, NULL, 10);
        } else if (strcmp(key, "prio_dsp") == 0) {
            cfg->prio_dsp = (int)strtol(val, NULL, 10);
        } else if (strcmp(key, "prio_state") == 0) {
            cfg->prio_state = (int)strtol(val, NULL, 10);
        } else if (strcmp(key, "prio_ui") == 0) {
            cfg->prio_ui = (int)strtol(val, NULL, 10);
        } else if (strcmp(key, "flight_log_path") == 0) {
            snprintf(cfg->flight_log_path, sizeof(cfg->flight_log_path), "%s", val);
        }
    }

    fclose(fp);
    return 0;
}

const char *state_name(crewt_state_t st)
{
    switch (st) {
    case CREWT_STATE_CALIBRATING:        return "CALIBRATING";
    case CREWT_STATE_OK:                 return "OK";
    case CREWT_STATE_CAUTION_DROWSY:     return "CAUTION_DROWSY";
    case CREWT_STATE_ALERT_DROWSY:       return "ALERT_DROWSY";
    case CREWT_STATE_CAUTION_OVERLOADED: return "CAUTION_OVERLOADED";
    case CREWT_STATE_SIGNAL_POOR:        return "SIGNAL_POOR";
    default:                             return "UNKNOWN";
    }
}

void state_init(crewt_state_ctx_t *ctx, const crewt_config_t *cfg)
{
    memset(ctx, 0, sizeof(*ctx));
    if (cfg) {
        ctx->cfg = *cfg;
    } else {
        state_config_defaults(&ctx->cfg);
    }
    /* First hop occurs at t = 2 s (2-second window, 1-second hop) */
    ctx->baseline_target_hops = (ctx->cfg.baseline_seconds > 2U)
                                    ? (ctx->cfg.baseline_seconds - 1U)
                                    : ctx->cfg.baseline_seconds;
    if (ctx->baseline_target_hops < 1U) {
        ctx->baseline_target_hops = 1U;
    }
    ctx->active_state = CREWT_STATE_CALIBRATING;
}

static float compute_confidence(const crewt_state_ctx_t *ctx, const dsp_features_t *feat)
{
    if (feat->signal_poor || !ctx->calibrated) {
        return feat->signal_poor ? 0.0f : 0.2f;
    }

    float q_pen = 0.0f;
    if (ctx->cfg.quality.line_noise_ratio_max > 0.0f) {
        q_pen += 0.4f * (feat->line_noise_ratio / ctx->cfg.quality.line_noise_ratio_max);
    }
    if (ctx->cfg.quality.hf_noise_ratio_max > 0.0f) {
        q_pen += 0.4f * (feat->hf_noise_ratio / ctx->cfg.quality.hf_noise_ratio_max);
    }

    float rel_spread_d = ctx->std_D / fmaxf(fabsf(ctx->mean_D), 0.1f);
    float rel_spread_l = ctx->std_L / fmaxf(fabsf(ctx->mean_L), 0.1f);
    float spread_pen = 0.15f * fminf(2.0f, 0.5f * (rel_spread_d + rel_spread_l));

    float conf = 1.0f - q_pen - spread_pen;
    if (conf < 0.05f) {
        conf = 0.05f;
    }
    if (conf > 1.0f) {
        conf = 1.0f;
    }
    return conf;
}

void state_update(
    crewt_state_ctx_t *ctx,
    const dsp_features_t *feat,
    crewt_state_out_t *out
)
{
    memset(out, 0, sizeof(*out));
    out->timestamp_s = feat->timestamp_s;
    out->signal_poor = feat->signal_poor;
    out->line_noise_ratio = feat->line_noise_ratio;
    out->hf_noise_ratio = feat->hf_noise_ratio;
    out->blink_rate_per_min = feat->blink_rate_per_min;
    out->long_blink_flag = feat->long_blink_flag;

    uint32_t fz_idx = (feat->channel_count > 2U) ? 2U : 0U;
    uint32_t pz_idx = (feat->channel_count > 3U) ? 3U : (feat->channel_count - 1U);

    /* Posterior (occipital) alpha: the posterior dominant rhythm is strongest over O1/O2
     * and is the canonical eyes-closed / drowsiness marker. Streams with fewer than six
     * channels fall back to parietal alpha (Pz), which reproduces the legacy behaviour. */
    bool  has_occ = (feat->channel_count > (uint32_t)CREWT_OCC_O2_IDX);
    float alpha_post = has_occ
        ? 0.5f * (feat->alpha[CREWT_OCC_O1_IDX] + feat->alpha[CREWT_OCC_O2_IDX])
        : feat->alpha[pz_idx];

    float theta_mean = 0.5f * (feat->theta[fz_idx] + feat->theta[pz_idx]);
    float alpha_mean = has_occ ? alpha_post : 0.5f * (feat->alpha[fz_idx] + feat->alpha[pz_idx]);
    float beta_mean  = 0.5f * (feat->beta[fz_idx]  + feat->beta[pz_idx]);

    float D = (theta_mean + alpha_mean) / fmaxf(beta_mean, 1e-4f);
    float L = feat->theta[fz_idx] / fmaxf(alpha_post, 1e-4f);
    float E = beta_mean / fmaxf(alpha_mean + theta_mean, 1e-4f);

    out->theta_mean = theta_mean;
    out->alpha_mean = alpha_mean;
    out->beta_mean  = beta_mean;
    out->gamma_mean = 0.5f * (feat->gamma[fz_idx] + feat->gamma[pz_idx]);
    out->occipital_alpha = has_occ;

    out->D = D;
    out->L = L;
    out->E = E;

    if (feat->signal_poor) {
        out->state = CREWT_STATE_SIGNAL_POOR;
        out->confidence = 0.0f;
        return;
    }

    if (!ctx->calibrated) {
        welford_push(&ctx->base_D, (double)D);
        welford_push(&ctx->base_L, (double)L);
        welford_push(&ctx->base_E, (double)E);

        ctx->mean_D = (float)ctx->base_D.mean;
        ctx->std_D  = welford_std(&ctx->base_D);
        ctx->mean_L = (float)ctx->base_L.mean;
        ctx->std_L  = welford_std(&ctx->base_L);
        ctx->mean_E = (float)ctx->base_E.mean;
        ctx->std_E  = welford_std(&ctx->base_E);

        if (ctx->base_D.count >= ctx->baseline_target_hops) {
            ctx->calibrated = true;
            ctx->active_state = CREWT_STATE_OK;
        }
        out->state = CREWT_STATE_CALIBRATING;
        out->confidence = 0.2f;
        return;
    }

    float z_D = (D - ctx->mean_D) / ctx->std_D;
    float z_L = (L - ctx->mean_L) / ctx->std_L;
    float z_E = (E - ctx->mean_E) / ctx->std_E;

    out->z_D = z_D;
    out->z_L = z_L;
    out->z_E = z_E;

    bool frequent_long_blinks =
        ((float)feat->long_blink_count_60s >= ctx->cfg.long_blink_rate_alert_per_min);

    if (z_D > ctx->cfg.d_alert_z || frequent_long_blinks) {
        ctx->d_alert_hold++;
    } else {
        ctx->d_alert_hold = 0U;
    }

    if (z_D > ctx->cfg.d_caution_z) {
        ctx->d_caution_hold++;
    } else {
        ctx->d_caution_hold = 0U;
    }

    if (z_L > ctx->cfg.l_caution_z) {
        ctx->l_caution_hold++;
    } else {
        ctx->l_caution_hold = 0U;
    }

    switch (ctx->active_state) {
    case CREWT_STATE_OK:
        if (ctx->d_alert_hold >= ctx->cfg.confirm_seconds) {
            ctx->active_state = CREWT_STATE_ALERT_DROWSY;
            ctx->clear_hold = 0U;
        } else if (ctx->d_caution_hold >= ctx->cfg.confirm_seconds) {
            ctx->active_state = CREWT_STATE_CAUTION_DROWSY;
            ctx->clear_hold = 0U;
        } else if (ctx->l_caution_hold >= ctx->cfg.confirm_seconds) {
            ctx->active_state = CREWT_STATE_CAUTION_OVERLOADED;
            ctx->clear_hold = 0U;
        }
        break;

    case CREWT_STATE_CAUTION_DROWSY:
        if (ctx->d_alert_hold >= ctx->cfg.confirm_seconds) {
            ctx->active_state = CREWT_STATE_ALERT_DROWSY;
            ctx->clear_hold = 0U;
        } else if (z_D < (ctx->cfg.d_caution_z - ctx->cfg.clear_margin_z)) {
            ctx->clear_hold++;
            if (ctx->clear_hold >= ctx->cfg.clear_seconds) {
                ctx->active_state = CREWT_STATE_OK;
                ctx->clear_hold = 0U;
            }
        } else {
            ctx->clear_hold = 0U;
        }
        break;

    case CREWT_STATE_ALERT_DROWSY:
        if (z_D < (ctx->cfg.d_alert_z - ctx->cfg.clear_margin_z) && !frequent_long_blinks) {
            ctx->clear_hold++;
            if (ctx->clear_hold >= ctx->cfg.clear_seconds) {
                ctx->active_state = (z_D > ctx->cfg.d_caution_z)
                                        ? CREWT_STATE_CAUTION_DROWSY
                                        : CREWT_STATE_OK;
                ctx->clear_hold = 0U;
            }
        } else {
            ctx->clear_hold = 0U;
        }
        break;

    case CREWT_STATE_CAUTION_OVERLOADED:
        if (ctx->d_alert_hold >= ctx->cfg.confirm_seconds) {
            ctx->active_state = CREWT_STATE_ALERT_DROWSY;
            ctx->clear_hold = 0U;
        } else if (z_L < (ctx->cfg.l_caution_z - ctx->cfg.clear_margin_z)) {
            ctx->clear_hold++;
            if (ctx->clear_hold >= ctx->cfg.clear_seconds) {
                ctx->active_state = CREWT_STATE_OK;
                ctx->clear_hold = 0U;
            }
        } else {
            ctx->clear_hold = 0U;
        }
        break;

    default:
        ctx->active_state = CREWT_STATE_OK;
        break;
    }

    if (ctx->active_state == CREWT_STATE_OK) {
        ctx->ok_streak++;
        if (ctx->cfg.adaptive_baseline_alpha > 0.0f && ctx->ok_streak >= 10U) {
            float a = ctx->cfg.adaptive_baseline_alpha;
            ctx->mean_D = (1.0f - a) * ctx->mean_D + a * D;
            ctx->mean_L = (1.0f - a) * ctx->mean_L + a * L;
            ctx->mean_E = (1.0f - a) * ctx->mean_E + a * E;
        }
    } else {
        ctx->ok_streak = 0U;
    }

    out->state = ctx->active_state;
    out->confidence = compute_confidence(ctx, feat);
}

FILE *state_flight_log_open(const char *path)
{
    if (!path) {
        return NULL;
    }
    /* Append, never truncate: a flight recorder must survive a process restart by the
     * supervisor. The header is written only when the file is new or empty. */
    FILE *fp = fopen(path, "a+");
    if (!fp) {
        return NULL;
    }
    fseek(fp, 0, SEEK_END);
    if (ftell(fp) == 0) {
        fprintf(
            fp,
            "timestamp_s,D,L,E,z_D,z_L,z_E,state,confidence,signal_poor,"
            "line_noise_ratio,hf_noise_ratio,hop_latency_us\n"
        );
        fflush(fp);
    }
    return fp;
}

void state_flight_log_write(
    FILE *fp,
    const crewt_state_out_t *out,
    uint64_t hop_latency_us
)
{
    if (!fp || !out) {
        return;
    }
    fprintf(
        fp,
        "%.3f,%.4f,%.4f,%.4f,%.3f,%.3f,%.3f,%s,%.3f,%d,%.4f,%.4f,%llu\n",
        out->timestamp_s,
        out->D,
        out->L,
        out->E,
        out->z_D,
        out->z_L,
        out->z_E,
        state_name(out->state),
        out->confidence,
        out->signal_poor ? 1 : 0,
        out->line_noise_ratio,
        out->hf_noise_ratio,
        (unsigned long long)hop_latency_us
    );
    fflush(fp);
}

void state_flight_log_close(FILE *fp)
{
    if (fp) {
        fclose(fp);
    }
}

#ifndef CREWTWIN_STATE_LIB_H
#define CREWTWIN_STATE_LIB_H

#include "../dsp/dsp_lib.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Channel positions (order of the stream): Fp1, Fp2, Fz, Pz, O1, O2 */
#define CREWT_OCC_O1_IDX 4U
#define CREWT_OCC_O2_IDX 5U

typedef enum crewt_state {
    CREWT_STATE_CALIBRATING = 0,
    CREWT_STATE_OK = 1,
    CREWT_STATE_CAUTION_DROWSY = 2,
    CREWT_STATE_ALERT_DROWSY = 3,
    CREWT_STATE_CAUTION_OVERLOADED = 4,
    CREWT_STATE_SIGNAL_POOR = 5
} crewt_state_t;

typedef struct crewt_config {
    uint32_t udp_port;
    uint32_t sample_rate_hz;
    uint32_t channel_count;
    uint32_t samples_per_packet;

    dsp_quality_cfg_t quality;

    uint32_t baseline_seconds;
    float    adaptive_baseline_alpha;
    float    d_caution_z;
    float    d_alert_z;
    float    l_caution_z;
    uint32_t confirm_seconds;
    float    clear_margin_z;
    uint32_t clear_seconds;
    float    long_blink_rate_alert_per_min;

    int prio_acq_rx;
    int prio_acq_tx;
    int prio_dsp;
    int prio_state;
    int prio_ui;

    char flight_log_path[256];
} crewt_config_t;

typedef struct crewt_welford {
    uint32_t count;
    double   mean;
    double   m2;
} crewt_welford_t;

typedef struct crewt_state_out {
    double        timestamp_s;
    float         D;
    float         L;
    float         E;
    float         z_D;
    float         z_L;
    float         z_E;
    crewt_state_t state;
    float         confidence;
    bool          signal_poor;
    float         line_noise_ratio;
    float         hf_noise_ratio;
    float         blink_rate_per_min;
    bool          long_blink_flag;

    /* Band-power summaries for the UI. alpha_mean is posterior alpha: the mean of the
     * occipital channels O1/O2 when the stream has >= 6 channels, otherwise Pz. */
    float         theta_mean;
    float         alpha_mean;
    float         beta_mean;
    float         gamma_mean;
    bool          occipital_alpha;
} crewt_state_out_t;

typedef struct crewt_state_ctx {
    crewt_config_t cfg;
    uint32_t       baseline_target_hops;

    crewt_welford_t base_D;
    crewt_welford_t base_L;
    crewt_welford_t base_E;

    float mean_D, std_D;
    float mean_L, std_L;
    float mean_E, std_E;
    bool  calibrated;

    crewt_state_t active_state;
    uint32_t      ok_streak;

    uint32_t d_caution_hold;
    uint32_t d_alert_hold;
    uint32_t l_caution_hold;
    uint32_t clear_hold;
} crewt_state_ctx_t;

void state_config_defaults(crewt_config_t *cfg);
int  state_config_load(const char *path, crewt_config_t *cfg);
const char *state_name(crewt_state_t st);

void state_init(crewt_state_ctx_t *ctx, const crewt_config_t *cfg);
void state_update(
    crewt_state_ctx_t *ctx,
    const dsp_features_t *feat,
    crewt_state_out_t *out
);

/* Flight recorder CSV helpers (flushes every line) */
FILE *state_flight_log_open(const char *path);
void  state_flight_log_write(
    FILE *fp,
    const crewt_state_out_t *out,
    uint64_t hop_latency_us
);
void  state_flight_log_close(FILE *fp);

#ifdef __cplusplus
}
#endif

#endif /* CREWTWIN_STATE_LIB_H */

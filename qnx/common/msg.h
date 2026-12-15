#ifndef CREWTWIN_COMMON_MSG_H
#define CREWTWIN_COMMON_MSG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Default stream configuration */
#define CREWTWIN_DEFAULT_CHANNELS        6U
#define CREWTWIN_DEFAULT_SAMPLE_RATE_HZ  250U
#define CREWTWIN_DEFAULT_SAMPLES_PER_PKT 25U

/* Maximum supported bounds for static buffer sizing on QNX */
#define CREWTWIN_MAX_CHANNELS            16U
#define CREWTWIN_MAX_SAMPLES_PER_PKT     256U
#define CREWTWIN_MAX_HOP_SAMPLES         500U
#define CREWTWIN_IPC_CHANNELS            6U

/* Packed header wire size: 4 + 8 + 1 + 2 + 2 = 17 bytes */
#define CREWTWIN_PACKET_HEADER_SIZE      17U

/* QNX GNS / name_attach service names */
#define CREWTWIN_NAME_DSP                "crewtwin/dsp"
#define CREWTWIN_NAME_STATE              "crewtwin/state"
#define CREWTWIN_NAME_UI                 "crewtwin/ui"
#define CREWTWIN_NAME_SUP                "crewtwin/sup"

/* Process IDs for supervisor heartbeat pulses */
enum crewt_proc_id {
    CREWT_PROC_ACQ   = 0,
    CREWT_PROC_DSP   = 1,
    CREWT_PROC_STATE = 2,
    CREWT_PROC_UI    = 3,
    CREWT_PROC_COUNT = 4
};

/* QNX IPC message types */
enum crewt_ipc_msg_type {
    CREWT_MSG_HOP_SAMPLES    = 1,
    CREWT_MSG_DSP_FEATURES   = 2,
    CREWT_MSG_STATE_UPDATE   = 3,
    CREWT_MSG_RESTART_NOTICE = 4
};

/* Default channel indices */
enum crewt_channel_index {
    CREWT_CH_FP1 = 0,
    CREWT_CH_FP2 = 1,
    CREWT_CH_FZ  = 2,
    CREWT_CH_PZ  = 3,
    CREWT_CH_O1  = 4, /* occipital: strongest posterior alpha (eyes-closed) */
    CREWT_CH_O2  = 5
};

/*
 * Wire-format UDP packet header (packed, little-endian).
 *
 * Offset  Size  Field
 *   0       4   sequence            Monotonic packet sequence number (starts at 0)
 *   4       8   timestamp_us        Timestamp of sample 0 in microseconds
 *  12       1   channel_count       Number of channels (default 6: Fp1, Fp2, Fz, Pz, O1, O2)
 *  13       2   sample_rate_hz      Sampling rate in Hz (default 250)
 *  15       2   samples_per_packet  Number of multi-channel samples (default 25)
 */
#pragma pack(push, 1)
typedef struct crewt_eeg_packet_hdr {
    uint32_t sequence;
    uint64_t timestamp_us;
    uint8_t  channel_count;
    uint16_t sample_rate_hz;
    uint16_t samples_per_packet;
} crewt_eeg_packet_hdr_t;

typedef struct crewt_eeg_packet {
    crewt_eeg_packet_hdr_t hdr;
    float samples[CREWTWIN_MAX_CHANNELS * CREWTWIN_MAX_SAMPLES_PER_PKT];
} crewt_eeg_packet_t;
#pragma pack(pop)

static inline uint32_t crewt_packet_wire_size(const crewt_eeg_packet_hdr_t *hdr)
{
    return (uint32_t)sizeof(crewt_eeg_packet_hdr_t) +
           (uint32_t)hdr->channel_count *
           (uint32_t)hdr->samples_per_packet *
           (uint32_t)sizeof(float);
}

/*
 * QNX IPC message: acq -> dsp (1-second hop of interleaved samples)
 */
typedef struct crewt_ipc_hop_msg {
    uint16_t type; /* CREWT_MSG_HOP_SAMPLES */
    uint16_t reserved;
    uint32_t sample_rate_hz;
    uint32_t channel_count;
    uint32_t sample_count;
    uint64_t last_pkt_rx_ns;
    uint32_t drop_count;
    uint32_t pkt_count;
    float    samples[CREWTWIN_MAX_HOP_SAMPLES * CREWTWIN_IPC_CHANNELS];
} crewt_ipc_hop_msg_t;

/*
 * QNX IPC message: dsp -> state (computed features for one hop)
 */
typedef struct crewt_ipc_features_msg {
    uint16_t type; /* CREWT_MSG_DSP_FEATURES */
    uint16_t reserved;
    uint64_t hop_index;
    double   timestamp_s;
    uint32_t sample_rate_hz;
    uint32_t channel_count;
    float    theta[CREWTWIN_IPC_CHANNELS];
    float    alpha[CREWTWIN_IPC_CHANNELS];
    float    beta[CREWTWIN_IPC_CHANNELS];
    float    gamma[CREWTWIN_IPC_CHANNELS];
    uint32_t blink_count;
    float    blink_rate_per_min;
    float    last_blink_duration_ms;
    uint8_t  long_blink_flag;
    uint8_t  flat_or_saturated;
    uint8_t  signal_poor;
    uint8_t  pad;
    uint32_t long_blink_count_60s;
    float    eye_closure_fraction_30s;
    float    line_noise_ratio;
    float    hf_noise_ratio;
    uint64_t last_pkt_rx_ns;
    uint32_t drop_count;
} crewt_ipc_features_msg_t;

/*
 * QNX IPC message: state -> ui (computed alertness state + hop latency)
 */
typedef struct crewt_ipc_state_msg {
    uint16_t type; /* CREWT_MSG_STATE_UPDATE */
    uint16_t state;
    double   timestamp_s;
    float    D;
    float    L;
    float    E;
    float    theta_mean;
    float    alpha_mean;
    float    beta_mean;
    float    gamma_mean;
    float    z_D;
    float    z_L;
    float    z_E;
    float    confidence;
    uint8_t  signal_poor;
    uint8_t  long_blink_flag;
    uint16_t pad;
    float    line_noise_ratio;
    float    hf_noise_ratio;
    float    blink_rate_per_min;
    uint64_t hop_latency_us;
    uint32_t drop_count;
} crewt_ipc_state_msg_t;

/*
 * QNX IPC message: supervisor -> ui (process restart notification)
 */
typedef struct crewt_ipc_restart_msg {
    uint16_t type; /* CREWT_MSG_RESTART_NOTICE */
    uint16_t proc_id;
    uint32_t restart_count;
    double   monotonic_s;
    char     proc_name[32];
    char     reason[64];
} crewt_ipc_restart_msg_t;

/* Generic reply status */
typedef struct crewt_ipc_reply {
    int32_t status;
} crewt_ipc_reply_t;

#ifdef __cplusplus
}
#endif

#endif /* CREWTWIN_COMMON_MSG_H */

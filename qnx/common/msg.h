#ifndef CREWTWIN_COMMON_MSG_H
#define CREWTWIN_COMMON_MSG_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Default stream configuration */
#define CREWTWIN_DEFAULT_CHANNELS        4U
#define CREWTWIN_DEFAULT_SAMPLE_RATE_HZ  250U
#define CREWTWIN_DEFAULT_SAMPLES_PER_PKT 25U

/* Maximum supported bounds for static buffer sizing on QNX */
#define CREWTWIN_MAX_CHANNELS            16U
#define CREWTWIN_MAX_SAMPLES_PER_PKT     256U

/* Packed header wire size: 4 + 8 + 1 + 2 + 2 = 17 bytes */
#define CREWTWIN_PACKET_HEADER_SIZE      17U

/* Default channel indices */
enum crewt_channel_index {
    CREWT_CH_FP1 = 0,
    CREWT_CH_FP2 = 1,
    CREWT_CH_FZ  = 2,
    CREWT_CH_PZ  = 3
};

/*
 * Wire-format UDP packet header (packed, little-endian).
 *
 * Offset  Size  Field
 *   0       4   sequence            Monotonic packet sequence number (starts at 0)
 *   4       8   timestamp_us        Timestamp of sample 0 in microseconds
 *  12       1   channel_count       Number of channels (default 4: Fp1, Fp2, Fz, Pz)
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

/*
 * Full fixed-capacity UDP packet buffer (packed, little-endian).
 *
 * Samples are IEEE 754 float32 in microvolts, interleaved by sample:
 *   s0c0, s0c1, ..., s0c(C-1), s1c0, s1c1, ...
 *
 * Valid payload bytes = hdr.channel_count * hdr.samples_per_packet * sizeof(float).
 * Total valid UDP datagram bytes = sizeof(crewt_eeg_packet_hdr_t) + payload bytes.
 */
typedef struct crewt_eeg_packet {
    crewt_eeg_packet_hdr_t hdr;
    float samples[CREWTWIN_MAX_CHANNELS * CREWTWIN_MAX_SAMPLES_PER_PKT];
} crewt_eeg_packet_t;
#pragma pack(pop)

/*
 * Helper to compute expected UDP datagram byte length for a header.
 */
static inline uint32_t crewt_packet_wire_size(const crewt_eeg_packet_hdr_t *hdr)
{
    return (uint32_t)sizeof(crewt_eeg_packet_hdr_t) +
           (uint32_t)hdr->channel_count *
           (uint32_t)hdr->samples_per_packet *
           (uint32_t)sizeof(float);
}

#ifdef __cplusplus
}
#endif

#endif /* CREWTWIN_COMMON_MSG_H */

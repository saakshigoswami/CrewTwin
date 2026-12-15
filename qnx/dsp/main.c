/*
 * CrewTwin QNX 8.0 DSP Process (dsp)
 *
 * QNX APIs used (QNX SDP 8.0 docs):
 *   - name_attach() / name_open() (<sys/dispatch.h>)
 *   - MsgReceive() / MsgReply() / MsgSend() (<sys/neutrino.h>)
 *   - pthread_setschedparam(..., SCHED_FIFO, ...)
 */
#include "../common/msg.h"
#include "../common/util.h"
#include "../state/state_lib.h"
#include "dsp_lib.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>

#ifdef __QNX__
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#endif

static volatile int g_running = 1;

static void on_sig(int sig)
{
    (void)sig;
    g_running = 0;
}

typedef union dsp_recv_buf {
    struct _pulse pulse;
    crewt_ipc_hop_msg_t hop;
} dsp_recv_buf_t;

int main(int argc, char **argv)
{
    const char *conf_path = "config/crewtwin.conf";
    int no_rt = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--no-rt") == 0) {
            no_rt = 1;
        }
    }

    crewt_config_t cfg;
    state_config_load(conf_path, &cfg);

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    crewt_heartbeat_start(CREWT_PROC_DSP);
    crewt_set_realtime_prio(cfg.prio_dsp, no_rt);

    dsp_ctx_t dsp;
    if (dsp_init(&dsp, cfg.sample_rate_hz, cfg.channel_count, &cfg.quality) != 0) {
        fprintf(stderr, "[dsp] dsp_init failed\n");
        return 1;
    }

#ifdef __QNX__
    name_attach_t *attach = name_attach(NULL, CREWTWIN_NAME_DSP, 0);
    if (!attach) {
        perror("[dsp] name_attach");
        return 1;
    }
    fprintf(stderr, "[dsp] attached '%s' (prio=%d, no_rt=%d)\n",
            CREWTWIN_NAME_DSP, cfg.prio_dsp, no_rt);

    int state_coid = -1;
    dsp_recv_buf_t buf;
    dsp_features_t feat;
    crewt_ipc_features_msg_t fmsg;
    crewt_ipc_reply_t reply = {0};

    while (g_running) {
        int rcvid = MsgReceive(attach->chid, &buf, sizeof(buf), NULL);
        if (rcvid < 0) {
            if (errno == EINTR) {
                continue;
            }
            break;
        }
        if (rcvid == 0) {
            if (buf.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(buf.pulse.scoid);
            }
            continue;
        }

        if (buf.hop.type != CREWT_MSG_HOP_SAMPLES) {
            MsgReply(rcvid, EINVAL, &reply, sizeof(reply));
            continue;
        }

        /* Copy hop metadata before replying */
        uint32_t sc = buf.hop.sample_count;
        uint32_t cc = buf.hop.channel_count;
        uint64_t rx_ns = buf.hop.last_pkt_rx_ns;
        uint32_t drops = buf.hop.drop_count;
        MsgReply(rcvid, EOK, &reply, sizeof(reply));

        int got_hop = 0;
        for (uint32_t s = 0U; s < sc; ++s) {
            if (dsp_process_sample(&dsp, &buf.hop.samples[s * cc], &feat) == 1) {
                got_hop = 1;
            }
        }

        if (got_hop) {
            memset(&fmsg, 0, sizeof(fmsg));
            fmsg.type = CREWT_MSG_DSP_FEATURES;
            fmsg.hop_index = feat.hop_index;
            fmsg.timestamp_s = feat.timestamp_s;
            fmsg.sample_rate_hz = feat.sample_rate_hz;
            fmsg.channel_count = feat.channel_count;
            memcpy(fmsg.theta, feat.theta, sizeof(fmsg.theta));
            memcpy(fmsg.alpha, feat.alpha, sizeof(fmsg.alpha));
            memcpy(fmsg.beta,  feat.beta,  sizeof(fmsg.beta));
            memcpy(fmsg.gamma, feat.gamma, sizeof(fmsg.gamma));
            fmsg.blink_count = feat.blink_count;
            fmsg.blink_rate_per_min = feat.blink_rate_per_min;
            fmsg.last_blink_duration_ms = feat.last_blink_duration_ms;
            fmsg.long_blink_flag = feat.long_blink_flag ? 1U : 0U;
            fmsg.flat_or_saturated = feat.flat_or_saturated ? 1U : 0U;
            fmsg.signal_poor = feat.signal_poor ? 1U : 0U;
            fmsg.long_blink_count_60s = feat.long_blink_count_60s;
            fmsg.eye_closure_fraction_30s = feat.eye_closure_fraction_30s;
            fmsg.line_noise_ratio = feat.line_noise_ratio;
            fmsg.hf_noise_ratio = feat.hf_noise_ratio;
            fmsg.last_pkt_rx_ns = rx_ns;
            fmsg.drop_count = drops;

            if (state_coid < 0) {
                state_coid = crewt_name_open_retry(CREWTWIN_NAME_STATE, 2000);
            }
            if (state_coid >= 0) {
                if (MsgSend(state_coid, &fmsg, sizeof(fmsg), &reply, sizeof(reply)) != 0) {
                    name_close(state_coid);
                    state_coid = -1;
                }
            }
        }
    }

    if (state_coid >= 0) {
        name_close(state_coid);
    }
    name_detach(attach, 0);
#endif
    return 0;
}

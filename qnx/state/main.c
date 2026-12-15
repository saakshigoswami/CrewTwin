/*
 * CrewTwin QNX 8.0 State Estimation Process (state)
 *
 * QNX APIs used (QNX SDP 8.0 docs):
 *   - name_attach() / name_open() (<sys/dispatch.h>)
 *   - MsgReceive() / MsgReply() / MsgSend() (<sys/neutrino.h>)
 *   - clock_gettime(CLOCK_MONOTONIC) for hop latency measurement
 *   - pthread_setschedparam(..., SCHED_FIFO, ...)
 */
#include "../common/msg.h"
#include "../common/util.h"
#include "state_lib.h"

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

typedef union state_recv_buf {
    struct _pulse pulse;
    crewt_ipc_features_msg_t feat;
} state_recv_buf_t;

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

    crewt_heartbeat_start(CREWT_PROC_STATE);
    crewt_set_realtime_prio(cfg.prio_state, no_rt);

    crewt_state_ctx_t sctx;
    state_init(&sctx, &cfg);

    FILE *flight_fp = state_flight_log_open(cfg.flight_log_path);
    if (!flight_fp) {
        fprintf(stderr, "[state] warning: cannot open flight log %s\n", cfg.flight_log_path);
    }

#ifdef __QNX__
    name_attach_t *attach = name_attach(NULL, CREWTWIN_NAME_STATE, 0);
    if (!attach) {
        perror("[state] name_attach");
        state_flight_log_close(flight_fp);
        return 1;
    }
    fprintf(stderr, "[state] attached '%s' (prio=%d, no_rt=%d, log=%s)\n",
            CREWTWIN_NAME_STATE, cfg.prio_state, no_rt, cfg.flight_log_path);

    int ui_coid = -1;
    state_recv_buf_t buf;
    dsp_features_t feat;
    crewt_state_out_t out;
    crewt_ipc_state_msg_t smsg;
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

        if (buf.feat.type != CREWT_MSG_DSP_FEATURES) {
            MsgReply(rcvid, EINVAL, &reply, sizeof(reply));
            continue;
        }

        MsgReply(rcvid, EOK, &reply, sizeof(reply));

        memset(&feat, 0, sizeof(feat));
        feat.hop_index = buf.feat.hop_index;
        feat.timestamp_s = buf.feat.timestamp_s;
        feat.sample_rate_hz = buf.feat.sample_rate_hz;
        feat.channel_count = buf.feat.channel_count;
        memcpy(feat.theta, buf.feat.theta, sizeof(feat.theta));
        memcpy(feat.alpha, buf.feat.alpha, sizeof(feat.alpha));
        memcpy(feat.beta,  buf.feat.beta,  sizeof(feat.beta));
        memcpy(feat.gamma, buf.feat.gamma, sizeof(feat.gamma));
        feat.blink_count = buf.feat.blink_count;
        feat.blink_rate_per_min = buf.feat.blink_rate_per_min;
        feat.last_blink_duration_ms = buf.feat.last_blink_duration_ms;
        feat.long_blink_flag = (buf.feat.long_blink_flag != 0U);
        feat.flat_or_saturated = (buf.feat.flat_or_saturated != 0U);
        feat.signal_poor = (buf.feat.signal_poor != 0U);
        feat.long_blink_count_60s = buf.feat.long_blink_count_60s;
        feat.eye_closure_fraction_30s = buf.feat.eye_closure_fraction_30s;
        feat.line_noise_ratio = buf.feat.line_noise_ratio;
        feat.hf_noise_ratio = buf.feat.hf_noise_ratio;

        state_update(&sctx, &feat, &out);

        uint64_t now_ns = crewt_monotonic_ns();
        uint64_t hop_lat_us = (buf.feat.last_pkt_rx_ns > 0ULL && now_ns >= buf.feat.last_pkt_rx_ns)
                                  ? ((now_ns - buf.feat.last_pkt_rx_ns) / 1000ULL)
                                  : 0ULL;

        state_flight_log_write(flight_fp, &out, hop_lat_us);

        memset(&smsg, 0, sizeof(smsg));
        smsg.type = CREWT_MSG_STATE_UPDATE;
        smsg.state = (uint16_t)out.state;
        smsg.timestamp_s = out.timestamp_s;
        smsg.D = out.D;
        smsg.L = out.L;
        smsg.E = out.E;
        smsg.theta_mean = 0.5f * (feat.theta[2] + feat.theta[3]);
        smsg.alpha_mean = 0.5f * (feat.alpha[2] + feat.alpha[3]);
        smsg.beta_mean  = 0.5f * (feat.beta[2]  + feat.beta[3]);
        smsg.gamma_mean = 0.5f * (feat.gamma[2] + feat.gamma[3]);
        smsg.z_D = out.z_D;
        smsg.z_L = out.z_L;
        smsg.z_E = out.z_E;
        smsg.confidence = out.confidence;
        smsg.signal_poor = out.signal_poor ? 1U : 0U;
        smsg.long_blink_flag = out.long_blink_flag ? 1U : 0U;
        smsg.line_noise_ratio = out.line_noise_ratio;
        smsg.hf_noise_ratio = out.hf_noise_ratio;
        smsg.blink_rate_per_min = out.blink_rate_per_min;
        smsg.hop_latency_us = hop_lat_us;
        smsg.drop_count = buf.feat.drop_count;

        if (ui_coid < 0) {
            ui_coid = crewt_name_open_retry(CREWTWIN_NAME_UI, 2000);
        }
        if (ui_coid >= 0) {
            if (MsgSend(ui_coid, &smsg, sizeof(smsg), &reply, sizeof(reply)) != 0) {
                name_close(ui_coid);
                ui_coid = -1;
            }
        }
    }

    if (ui_coid >= 0) {
        name_close(ui_coid);
    }
    name_detach(attach, 0);
#endif

    state_flight_log_close(flight_fp);
    return 0;
}

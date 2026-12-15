/*
 * CrewTwin QNX 8.0 Display Process (ui)
 *
 * QNX APIs used (QNX SDP 8.0 docs):
 *   - name_attach() (<sys/dispatch.h>)
 *   - MsgReceive() / MsgReply() (<sys/neutrino.h>)
 *   - pthread_setschedparam(..., SCHED_FIFO, ...)
 */
#include "../common/msg.h"
#include "../common/util.h"
#include "../state/state_lib.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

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

static const char *state_ansi_color(crewt_state_t st)
{
    switch (st) {
    case CREWT_STATE_OK:                 return "\x1b[32m"; /* Green */
    case CREWT_STATE_CALIBRATING:        return "\x1b[36m"; /* Cyan */
    case CREWT_STATE_CAUTION_DROWSY:     return "\x1b[33m"; /* Yellow */
    case CREWT_STATE_CAUTION_OVERLOADED: return "\x1b[33m"; /* Yellow */
    case CREWT_STATE_ALERT_DROWSY:       return "\x1b[31;1m"; /* Bright Red */
    case CREWT_STATE_SIGNAL_POOR:        return "\x1b[35m"; /* Magenta */
    default:                             return "\x1b[0m";
    }
}

typedef union ui_recv_buf {
    struct _pulse pulse;
    uint16_t type;
    crewt_ipc_state_msg_t state;
    crewt_ipc_restart_msg_t restart;
} ui_recv_buf_t;

int main(int argc, char **argv)
{
    const char *conf_path = "config/crewtwin.conf";
    const char *ui_host = "10.0.2.2";
    int ui_port = 5006;
    int no_rt = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--ui-host") == 0 && i + 1 < argc) {
            ui_host = argv[++i];
        } else if (strcmp(argv[i], "--ui-port") == 0 && i + 1 < argc) {
            ui_port = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--no-rt") == 0) {
            no_rt = 1;
        }
    }

    crewt_config_t cfg;
    state_config_load(conf_path, &cfg);

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    crewt_heartbeat_start(CREWT_PROC_UI);
    crewt_set_realtime_prio(cfg.prio_ui, no_rt);

    int udp_fd = socket(AF_INET, SOCK_DGRAM, 0);
    struct sockaddr_in ui_addr;
    memset(&ui_addr, 0, sizeof(ui_addr));
    ui_addr.sin_family = AF_INET;
    ui_addr.sin_port = htons((uint16_t)ui_port);
    inet_pton(AF_INET, ui_host, &ui_addr.sin_addr);

#ifdef __QNX__
    name_attach_t *attach = name_attach(NULL, CREWTWIN_NAME_UI, 0);
    if (!attach) {
        perror("[ui] name_attach");
        if (udp_fd >= 0) close(udp_fd);
        return 1;
    }
    fprintf(stderr, "[ui] attached '%s' (prio=%d, no_rt=%d, udp_ui=%s:%d)\n",
            CREWTWIN_NAME_UI, cfg.prio_ui, no_rt, ui_host, ui_port);

    ui_recv_buf_t buf;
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

        if (buf.type == CREWT_MSG_STATE_UPDATE) {
            crewt_ipc_state_msg_t s = buf.state;
            MsgReply(rcvid, EOK, &reply, sizeof(reply));

            crewt_state_t st = (crewt_state_t)s.state;
            const char *col = state_ansi_color(st);
            const char *qual = s.signal_poor ? "POOR" : "GOOD";

            printf(
                "%s[%-18s]\x1b[0m t=%6.1fs | conf=%.2f | D=%4.2f L=%4.2f E=%4.2f | "
                "blink=%.1f/m | qual=%s | lat=%llu us | drops=%u\n",
                col, state_name(st),
                s.timestamp_s, s.confidence,
                s.D, s.L, s.E,
                s.blink_rate_per_min,
                qual,
                (unsigned long long)s.hop_latency_us,
                s.drop_count
            );
            fflush(stdout);

            if (udp_fd >= 0) {
                char json[512];
                int n = snprintf(
                    json, sizeof(json),
                    "{\"type\":\"state\",\"state\":\"%s\",\"t\":%.2f,\"conf\":%.3f,"
                    "\"D\":%.4f,\"L\":%.4f,\"E\":%.4f,\"theta\":%.3f,\"alpha\":%.3f,"
                    "\"beta\":%.3f,\"gamma\":%.3f,\"zD\":%.3f,\"zL\":%.3f,\"zE\":%.3f,"
                    "\"blink\":%.2f,\"long_blink\":%u,\"poor\":%u,\"line_noise\":%.4f,"
                    "\"hf_noise\":%.4f,\"lat_us\":%llu,\"drops\":%u}",
                    state_name(st), s.timestamp_s, s.confidence,
                    s.D, s.L, s.E, s.theta_mean, s.alpha_mean, s.beta_mean, s.gamma_mean,
                    s.z_D, s.z_L, s.z_E,
                    s.blink_rate_per_min, (unsigned)s.long_blink_flag,
                    (unsigned)s.signal_poor, s.line_noise_ratio, s.hf_noise_ratio,
                    (unsigned long long)s.hop_latency_us, s.drop_count
                );
                if (n > 0) {
                    sendto(udp_fd, json, (size_t)n, 0,
                           (struct sockaddr *)&ui_addr, sizeof(ui_addr));
                }
            }
        } else if (buf.type == CREWT_MSG_RESTART_NOTICE) {
            crewt_ipc_restart_msg_t r = buf.restart;
            MsgReply(rcvid, EOK, &reply, sizeof(reply));

            printf(
                "\n\x1b[41;97;1m==================== SUPERVISOR RESTART NOTICE ====================\x1b[0m\n"
                "\x1b[33;1mProcess '%s' restarted (count=%u, t=%.2fs, reason=%s)\x1b[0m\n"
                "\x1b[41;97;1m=====================================================================\x1b[0m\n\n",
                r.proc_name, r.restart_count, r.monotonic_s, r.reason
            );
            fflush(stdout);

            if (udp_fd >= 0) {
                char json[384];
                int n = snprintf(
                    json, sizeof(json),
                    "{\"type\":\"restart\",\"proc\":\"%s\",\"count\":%u,"
                    "\"t\":%.2f,\"reason\":\"%s\"}",
                    r.proc_name, r.restart_count, r.monotonic_s, r.reason
                );
                if (n > 0) {
                    sendto(udp_fd, json, (size_t)n, 0,
                           (struct sockaddr *)&ui_addr, sizeof(ui_addr));
                }
            }
        } else {
            MsgReply(rcvid, EINVAL, &reply, sizeof(reply));
        }
    }

    name_detach(attach, 0);
#endif
    if (udp_fd >= 0) {
        close(udp_fd);
    }
    return 0;
}

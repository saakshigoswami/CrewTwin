/*
 * CrewTwin QNX 8.0 Acquisition Process (acq)
 *
 * QNX APIs used (QNX SDP 8.0 docs):
 *   - name_open() / MsgSend() (<sys/dispatch.h>, <sys/neutrino.h>)
 *   - pthread_setschedparam(..., SCHED_FIFO, ...) (<pthread.h>)
 *   - clock_gettime(CLOCK_MONOTONIC, ...) via crewt_monotonic_ns()
 *   - POSIX UDP sockets (<sys/socket.h>, <arpa/inet.h>)
 */
#include "../common/msg.h"
#include "../common/util.h"
#include "../state/state_lib.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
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

#define ACQ_RING_CAP 4096U

typedef struct acq_shared {
    pthread_mutex_t mtx;
    pthread_cond_t  cond;

    float    ring[ACQ_RING_CAP * CREWTWIN_IPC_CHANNELS];
    uint32_t head;
    uint32_t tail;
    uint32_t count;

    uint64_t last_pkt_rx_ns;
    uint32_t drop_count;
    uint32_t pkt_count;
    volatile int running;

    crewt_config_t cfg;
    int no_rt;
} acq_shared_t;

static acq_shared_t g_acq;

static void on_sig(int sig)
{
    (void)sig;
    g_acq.running = 0;
}

static void *rx_thread_fn(void *arg)
{
    (void)arg;
    crewt_set_realtime_prio(g_acq.cfg.prio_acq_rx, g_acq.no_rt);

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        perror("[acq] socket");
        g_acq.running = 0;
        return NULL;
    }

    int reuse = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((uint16_t)g_acq.cfg.udp_port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        perror("[acq] bind");
        close(fd);
        g_acq.running = 0;
        return NULL;
    }

    struct timeval tv = {0, 200000}; /* 200 ms timeout for clean shutdown */
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    fprintf(stderr, "[acq] listening on UDP port %u (prio=%d, no_rt=%d)\n",
            g_acq.cfg.udp_port, g_acq.cfg.prio_acq_rx, g_acq.no_rt);

    uint32_t expected_seq = 0U;
    int have_seq = 0;
    crewt_eeg_packet_t pkt;

    while (g_acq.running) {
        ssize_t n = recvfrom(fd, &pkt, sizeof(pkt), 0, NULL, NULL);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                continue;
            }
            perror("[acq] recvfrom");
            break;
        }
        if ((size_t)n < sizeof(crewt_eeg_packet_hdr_t)) {
            continue;
        }
        uint32_t expected_bytes = crewt_packet_wire_size(&pkt.hdr);
        if ((uint32_t)n != expected_bytes) {
            continue;
        }

        uint64_t rx_ns = crewt_monotonic_ns();
        uint32_t drops = 0U;
        if (have_seq && pkt.hdr.sequence != expected_seq) {
            if (pkt.hdr.sequence > expected_seq) {
                drops = pkt.hdr.sequence - expected_seq;
            }
        }
        expected_seq = pkt.hdr.sequence + 1U;
        have_seq = 1;

        uint32_t ch_cnt = pkt.hdr.channel_count;
        uint32_t spp = pkt.hdr.samples_per_packet;
        uint32_t copy_ch = (ch_cnt < CREWTWIN_IPC_CHANNELS) ? ch_cnt : CREWTWIN_IPC_CHANNELS;

        pthread_mutex_lock(&g_acq.mtx);
        g_acq.last_pkt_rx_ns = rx_ns;
        g_acq.drop_count += drops;
        g_acq.pkt_count++;

        for (uint32_t s = 0U; s < spp; ++s) {
            if (g_acq.count == ACQ_RING_CAP) {
                /* Overwrite oldest sample if consumer fell behind */
                g_acq.tail = (g_acq.tail + 1U) % ACQ_RING_CAP;
                g_acq.count--;
            }
            float *dst = &g_acq.ring[g_acq.head * CREWTWIN_IPC_CHANNELS];
            memset(dst, 0, CREWTWIN_IPC_CHANNELS * sizeof(float));
            for (uint32_t c = 0U; c < copy_ch; ++c) {
                dst[c] = pkt.samples[s * ch_cnt + c];
            }
            g_acq.head = (g_acq.head + 1U) % ACQ_RING_CAP;
            g_acq.count++;
        }

        if (g_acq.count >= g_acq.cfg.sample_rate_hz) {
            pthread_cond_signal(&g_acq.cond);
        }
        pthread_mutex_unlock(&g_acq.mtx);
    }

    close(fd);
    pthread_mutex_lock(&g_acq.mtx);
    pthread_cond_broadcast(&g_acq.cond);
    pthread_mutex_unlock(&g_acq.mtx);
    return NULL;
}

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

    memset(&g_acq, 0, sizeof(g_acq));
    state_config_load(conf_path, &g_acq.cfg);
    g_acq.no_rt = no_rt;
    g_acq.running = 1;
    pthread_mutex_init(&g_acq.mtx, NULL);
    pthread_cond_init(&g_acq.cond, NULL);

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    crewt_heartbeat_start(CREWT_PROC_ACQ);
    crewt_set_realtime_prio(g_acq.cfg.prio_acq_tx, no_rt);

    pthread_t rx_tid;
    if (pthread_create(&rx_tid, NULL, rx_thread_fn, NULL) != 0) {
        perror("[acq] pthread_create");
        return 1;
    }

#ifdef __QNX__
    int dsp_coid = -1;
    crewt_ipc_hop_msg_t msg;
    crewt_ipc_reply_t reply;
    uint32_t hop_samples = g_acq.cfg.sample_rate_hz;
    if (hop_samples > CREWTWIN_MAX_HOP_SAMPLES) {
        hop_samples = CREWTWIN_MAX_HOP_SAMPLES;
    }

    while (g_acq.running) {
        pthread_mutex_lock(&g_acq.mtx);
        while (g_acq.running && g_acq.count < hop_samples) {
            pthread_cond_wait(&g_acq.cond, &g_acq.mtx);
        }
        if (!g_acq.running) {
            pthread_mutex_unlock(&g_acq.mtx);
            break;
        }

        memset(&msg, 0, sizeof(msg));
        msg.type = CREWT_MSG_HOP_SAMPLES;
        msg.sample_rate_hz = g_acq.cfg.sample_rate_hz;
        msg.channel_count = CREWTWIN_IPC_CHANNELS;
        msg.sample_count = hop_samples;
        msg.last_pkt_rx_ns = g_acq.last_pkt_rx_ns;
        msg.drop_count = g_acq.drop_count;
        msg.pkt_count = g_acq.pkt_count;

        for (uint32_t s = 0U; s < hop_samples; ++s) {
            const float *src = &g_acq.ring[g_acq.tail * CREWTWIN_IPC_CHANNELS];
            memcpy(&msg.samples[s * CREWTWIN_IPC_CHANNELS], src,
                   CREWTWIN_IPC_CHANNELS * sizeof(float));
            g_acq.tail = (g_acq.tail + 1U) % ACQ_RING_CAP;
            g_acq.count--;
        }
        pthread_mutex_unlock(&g_acq.mtx);

        if (dsp_coid < 0) {
            dsp_coid = crewt_name_open_retry(CREWTWIN_NAME_DSP, 2000);
        }
        if (dsp_coid >= 0) {
            if (MsgSend(dsp_coid, &msg, sizeof(msg), &reply, sizeof(reply)) != 0) {
                name_close(dsp_coid);
                dsp_coid = -1;
            }
        }
    }

    if (dsp_coid >= 0) {
        name_close(dsp_coid);
    }
#endif

    pthread_join(rx_tid, NULL);
    pthread_cond_destroy(&g_acq.cond);
    pthread_mutex_destroy(&g_acq.mtx);
    return 0;
}

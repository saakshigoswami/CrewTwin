/*
 * QNX 8.0 utility helpers.
 * APIs referenced from QNX SDP 8.0 documentation:
 *   - clock_gettime(CLOCK_MONOTONIC)
 *   - pthread_setschedparam(SCHED_FIFO)
 *   - name_open() / MsgSendPulse() (<sys/dispatch.h>, <sys/neutrino.h>)
 */
#include "util.h"
#include "msg.h"

#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <time.h>
#include <unistd.h>

#ifdef __QNX__
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#endif

uint64_t crewt_monotonic_ns(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0ULL;
    }
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

int crewt_set_realtime_prio(int prio, int no_rt)
{
    if (no_rt || prio <= 0) {
        return 0;
    }
    struct sched_param sp;
    sp.sched_priority = prio;
    int rc = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
    if (rc != 0) {
        fprintf(stderr, "[util] pthread_setschedparam(SCHED_FIFO, %d) failed: %d\n", prio, rc);
        return -1;
    }
    return 0;
}

int crewt_name_open_retry(const char *name, int timeout_ms)
{
#ifdef __QNX__
    int elapsed = 0;
    while (elapsed <= timeout_ms) {
        int coid = name_open(name, 0);
        if (coid >= 0) {
            return coid;
        }
        usleep(50000);
        elapsed += 50;
    }
    return -1;
#else
    (void)name;
    (void)timeout_ms;
    return -1;
#endif
}

#ifdef __QNX__
static void *heartbeat_thread(void *arg)
{
    int proc_id = (int)(intptr_t)arg;
    int sup_coid = -1;

    for (;;) {
        if (sup_coid < 0) {
            sup_coid = crewt_name_open_retry(CREWTWIN_NAME_SUP, 2000);
        }
        if (sup_coid >= 0) {
            if (MsgSendPulse(sup_coid, -1, CREWT_PULSE_HEARTBEAT, proc_id) != 0) {
                name_close(sup_coid);
                sup_coid = -1;
            }
        }
        usleep(500000); /* 500 ms */
    }
    return NULL;
}
#endif

int crewt_heartbeat_start(int proc_id)
{
#ifdef __QNX__
    pthread_t tid;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    int rc = pthread_create(&tid, &attr, heartbeat_thread, (void *)(intptr_t)proc_id);
    pthread_attr_destroy(&attr);
    return (rc == 0) ? 0 : -1;
#else
    (void)proc_id;
    return 0;
#endif
}

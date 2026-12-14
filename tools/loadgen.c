/*
 * CrewTwin QNX 8.0 CPU Load Generator (loadgen)
 * Spawns N busy-loop threads at a configurable priority (default 10)
 * to stress-test SCHED_FIFO real-time scheduling under CPU contention.
 */
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static volatile int g_running = 1;

static void on_sig(int sig)
{
    (void)sig;
    g_running = 0;
}

static void *busy_worker(void *arg)
{
    int prio = (int)(intptr_t)arg;
    struct sched_param sp;
    sp.sched_priority = prio;
    pthread_setschedparam(pthread_self(), SCHED_OTHER, &sp);

    volatile double acc = 1.0;
    while (g_running) {
        acc = acc * 1.0000001 + 0.0000003;
        if (acc > 1e6) {
            acc = 1.0;
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    int threads = 4;
    int prio = 10;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--threads") == 0 && i + 1 < argc) {
            threads = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--prio") == 0 && i + 1 < argc) {
            prio = atoi(argv[++i]);
        }
    }
    if (threads < 1) {
        threads = 1;
    }
    if (threads > 64) {
        threads = 64;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    printf("[loadgen] starting %d busy threads at priority %d (Ctrl+C to stop)\n",
           threads, prio);
    fflush(stdout);

    pthread_t tids[64];
    for (int i = 0; i < threads; ++i) {
        pthread_create(&tids[i], NULL, busy_worker, (void *)(intptr_t)prio);
    }
    for (int i = 0; i < threads; ++i) {
        pthread_join(tids[i], NULL);
    }

    printf("[loadgen] stopped\n");
    return 0;
}

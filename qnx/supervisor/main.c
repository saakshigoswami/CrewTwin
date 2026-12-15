/*
 * CrewTwin QNX 8.0 Supervisor Process (supervisor)
 *
 * QNX APIs used (QNX SDP 8.0 docs):
 *   - name_attach() / name_open() (<sys/dispatch.h>)
 *   - MsgReceive() / MsgSend() / pulses (<sys/neutrino.h>)
 *   - TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, ...) (<sys/neutrino.h>)
 *   - posix_spawn() (<spawn.h>) and waitpid(..., WNOHANG) (<sys/wait.h>)
 */
#include "../common/msg.h"
#include "../common/util.h"
#include "../state/state_lib.h"

#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __QNX__
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#endif

extern char **environ;

static volatile int g_running = 1;

static void on_sig(int sig)
{
    (void)sig;
    g_running = 0;
}

typedef struct managed_proc {
    int         proc_id;
    const char *name;
    pid_t       pid;
    uint64_t    start_ns;
    uint64_t    last_hb_ns;
    uint32_t    restart_count;
} managed_proc_t;

/* Start receivers before senders */
static const int g_spawn_order[CREWT_PROC_COUNT] = {
    CREWT_PROC_UI,
    CREWT_PROC_STATE,
    CREWT_PROC_DSP,
    CREWT_PROC_ACQ
};

static const char *g_proc_names[CREWT_PROC_COUNT] = {
    "acq",
    "dsp",
    "state",
    "ui"
};

static int spawn_child(
    managed_proc_t *p,
    const char *bin_dir,
    const char *conf_path,
    int no_rt
)
{
    char exe_path[512];
    snprintf(exe_path, sizeof(exe_path), "%s/%s", bin_dir, p->name);

    char *argv[6];
    int idx = 0;
    argv[idx++] = exe_path;
    argv[idx++] = "--config";
    argv[idx++] = (char *)conf_path;
    if (no_rt) {
        argv[idx++] = "--no-rt";
    }
    argv[idx] = NULL;

    pid_t pid = -1;
    int rc = posix_spawn(&pid, exe_path, NULL, NULL, argv, environ);
    if (rc != 0) {
        fprintf(stderr, "[supervisor] posix_spawn(%s) failed: %s\n", exe_path, strerror(rc));
        return -1;
    }

    uint64_t now = crewt_monotonic_ns();
    p->pid = pid;
    p->start_ns = now;
    p->last_hb_ns = now;
    fprintf(stderr, "[supervisor] started %s (pid=%d)\n", p->name, (int)pid);
    return 0;
}

static void notify_ui_restart(const managed_proc_t *p, const char *reason)
{
#ifdef __QNX__
    int ui_coid = crewt_name_open_retry(CREWTWIN_NAME_UI, 1500);
    if (ui_coid < 0) {
        return;
    }
    crewt_ipc_restart_msg_t rmsg;
    crewt_ipc_reply_t reply = {0};
    memset(&rmsg, 0, sizeof(rmsg));
    rmsg.type = CREWT_MSG_RESTART_NOTICE;
    rmsg.proc_id = (uint16_t)p->proc_id;
    rmsg.restart_count = p->restart_count;
    rmsg.monotonic_s = (double)crewt_monotonic_ns() / 1e9;
    snprintf(rmsg.proc_name, sizeof(rmsg.proc_name), "%s", p->name);
    snprintf(rmsg.reason, sizeof(rmsg.reason), "%s", reason);

    MsgSend(ui_coid, &rmsg, sizeof(rmsg), &reply, sizeof(reply));
    name_close(ui_coid);
#else
    (void)p;
    (void)reason;
#endif
}

typedef union sup_recv_buf {
    struct _pulse pulse;
} sup_recv_buf_t;

int main(int argc, char **argv)
{
    const char *conf_path = "config/crewtwin.conf";
    const char *bin_dir = "./qnx/bin";
    int no_rt = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--config") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--bin-dir") == 0 && i + 1 < argc) {
            bin_dir = argv[++i];
        } else if (strcmp(argv[i], "--no-rt") == 0) {
            no_rt = 1;
        }
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

#ifdef __QNX__
    /* The supervisor must outrank every monitored stage (acq is 50) and any best-effort load,
     * otherwise CPU contention delays heartbeat handling and it restarts healthy children. */
    crewt_set_realtime_prio(60, no_rt);
    name_attach_t *attach = name_attach(NULL, CREWTWIN_NAME_SUP, 0);
    if (!attach) {
        perror("[supervisor] name_attach");
        return 1;
    }
    fprintf(stderr, "[supervisor] attached '%s' (bin_dir=%s, no_rt=%d)\n",
            CREWTWIN_NAME_SUP, bin_dir, no_rt);

    managed_proc_t procs[CREWT_PROC_COUNT];
    memset(procs, 0, sizeof(procs));
    for (int i = 0; i < CREWT_PROC_COUNT; ++i) {
        procs[i].proc_id = i;
        procs[i].name = g_proc_names[i];
        procs[i].pid = -1;
    }

    for (int k = 0; k < CREWT_PROC_COUNT; ++k) {
        int id = g_spawn_order[k];
        spawn_child(&procs[id], bin_dir, conf_path, no_rt);
        usleep(150000);
    }

    const uint64_t hb_timeout_ns = 2000000000ULL; /* 2 seconds */
    const uint64_t grace_ns = 3000000000ULL;      /* 3 seconds startup grace */
    uint64_t last_check_ns = crewt_monotonic_ns();
    sup_recv_buf_t buf;

    while (g_running) {
        uint64_t timeout_ns = 500000000ULL; /* 500 ms receive timeout */
        TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE, NULL, &timeout_ns, NULL);
        int rcvid = MsgReceive(attach->chid, &buf, sizeof(buf), NULL);

        uint64_t now_ns = crewt_monotonic_ns();
        if (rcvid == 0) {
            if (buf.pulse.code == CREWT_PULSE_HEARTBEAT) {
                int id = buf.pulse.value.sival_int;
                if (id >= 0 && id < CREWT_PROC_COUNT) {
                    procs[id].last_hb_ns = now_ns;
                }
            } else if (buf.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(buf.pulse.scoid);
            }
        } else if (rcvid > 0) {
            MsgError(rcvid, ENOSYS);
        }

        if (now_ns - last_check_ns >= 500000000ULL) {
            last_check_ns = now_ns;
            for (int k = 0; k < CREWT_PROC_COUNT; ++k) {
                int id = g_spawn_order[k];
                managed_proc_t *p = &procs[id];
                if (p->pid <= 0) {
                    continue;
                }

                int status = 0;
                pid_t wp = waitpid(p->pid, &status, WNOHANG);
                const char *reason = NULL;

                if (wp == p->pid) {
                    reason = "process_exited";
                    p->pid = -1;
                } else if ((now_ns - p->start_ns) > grace_ns &&
                           (now_ns - p->last_hb_ns) > hb_timeout_ns) {
                    reason = "heartbeat_timeout";
                    kill(p->pid, SIGKILL);
                    waitpid(p->pid, &status, 0);
                    p->pid = -1;
                }

                if (reason != NULL) {
                    p->restart_count++;
                    fprintf(stderr, "[supervisor] restarting %s (count=%u, reason=%s)\n",
                            p->name, p->restart_count, reason);
                    spawn_child(p, bin_dir, conf_path, no_rt);
                    notify_ui_restart(p, reason);
                }
            }
        }
    }

    /* Clean shutdown of children */
    for (int i = 0; i < CREWT_PROC_COUNT; ++i) {
        if (procs[i].pid > 0) {
            kill(procs[i].pid, SIGTERM);
        }
    }
    for (int i = 0; i < CREWT_PROC_COUNT; ++i) {
        if (procs[i].pid > 0) {
            int status = 0;
            waitpid(procs[i].pid, &status, 0);
        }
    }
    name_detach(attach, 0);
#endif
    return 0;
}

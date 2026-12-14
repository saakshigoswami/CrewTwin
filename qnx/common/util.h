#ifndef CREWTWIN_COMMON_UTIL_H
#define CREWTWIN_COMMON_UTIL_H

#include <stdint.h>

#ifdef __QNX__
#include <sys/neutrino.h>
#define CREWT_PULSE_HEARTBEAT (_PULSE_CODE_MINAVAIL + 1)
#else
#define CREWT_PULSE_HEARTBEAT 1
#endif

uint64_t crewt_monotonic_ns(void);
int      crewt_set_realtime_prio(int prio, int no_rt);
int      crewt_name_open_retry(const char *name, int timeout_ms);
int      crewt_heartbeat_start(int proc_id);

#endif /* CREWTWIN_COMMON_UTIL_H */

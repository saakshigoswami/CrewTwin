# QNX 8.0 Specific Evidence

This table maps each QNX-specific API used in CrewTwin to its exact source file and function so judges and reviewers can verify real QNX 8.0 usage directly in the code.

| QNX Feature / API | File | Function | Purpose |
| --- | --- | --- | --- |
| `name_attach()` | `qnx/dsp/main.c` | `main()` | Registers `crewtwin/dsp` service channel |
| `name_attach()` | `qnx/state/main.c` | `main()` | Registers `crewtwin/state` service channel |
| `name_attach()` | `qnx/ui/main.c` | `main()` | Registers `crewtwin/ui` service channel |
| `name_attach()` | `qnx/supervisor/main.c` | `main()` | Registers `crewtwin/sup` watchdog channel |
| `name_open()` / `name_close()` | `qnx/common/util.c` | `crewt_name_open_retry()` | Discovers services by name with startup/restart retry |
| `MsgSend()` | `qnx/acq/main.c` | `main()` | Sends 1 s sample hops (`CREWT_MSG_HOP_SAMPLES`) to `dsp` |
| `MsgSend()` | `qnx/dsp/main.c` | `main()` | Sends extracted features (`CREWT_MSG_DSP_FEATURES`) to `state` |
| `MsgSend()` | `qnx/state/main.c` | `main()` | Sends alertness state (`CREWT_MSG_STATE_UPDATE`) to `ui` |
| `MsgSend()` | `qnx/supervisor/main.c` | `notify_ui_restart()` | Sends restart banner (`CREWT_MSG_RESTART_NOTICE`) to `ui` |
| `MsgReceive()` / `MsgReply()` | `qnx/dsp/main.c`, `qnx/state/main.c`, `qnx/ui/main.c` | `main()` | Synchronous server receive loops handling messages & `_PULSE_CODE_DISCONNECT` |
| `MsgSendPulse()` | `qnx/common/util.c` | `heartbeat_thread()` | Sends 500 ms `CREWT_PULSE_HEARTBEAT` pulses to `supervisor` |
| `TimerTimeout(_NTO_TIMEOUT_RECEIVE)` | `qnx/supervisor/main.c` | `main()` | Bounds `MsgReceive()` wait to 500 ms for watchdog checks |
| `pthread_setschedparam(SCHED_FIFO)` | `qnx/common/util.c` | `crewt_set_realtime_prio()` | Pins `acq` (50/45), `dsp` (40), `state` (30), `ui` (20) priorities |
| `clock_gettime(CLOCK_MONOTONIC)` | `qnx/common/util.c` | `crewt_monotonic_ns()` | Packet arrival stamping & QNX hop latency measurement |
| `posix_spawn()` & `waitpid(WNOHANG)` | `qnx/supervisor/main.c` | `spawn_child()`, `main()` | Launches and restarts crashed or silent child processes |
| High Availability Manager (`ham`) | — | — | Not integrated in this prototype; custom pulse watchdog used instead |

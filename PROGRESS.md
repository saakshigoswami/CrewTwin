# CrewTwin Progress Log

## Phase 1: Host Bridge & Packet Spec
- **Status:** DONE
- **Completed:**
  - Repository skeleton, `docs/PACKET_FORMAT.md`, `qnx/common/msg.h`, `bridge/` (`packet.py`, `synthetic.py`, `eeg_source.py`, `bridge.py`), `tools/udp_listen.py`, `bridge/tests/` (`6 passed`).

## Phase 2: Processing & Decision Libraries (Plain C99) + Host Harness
- **Status:** DONE
- **Completed:**
  - `qnx/dsp/dsp_lib.{h,c}`: biquad filters (0.5 Hz HP, 40 Hz LP, 50 Hz notch), radix-2 FFT + Hann window band power, MAD blink detector, signal quality (`line_noise_ratio`, `hf_noise_ratio`, flat/saturated, `signal_poor`).
  - `qnx/state/state_lib.{h,c}`: `D`, `L`, `E` indices, 60 s Welford baseline + z-scores, optional adaptive baseline, hysteresis state machine, confidence, `crewtwin.conf` loader, flushed flight-recorder CSV.
  - `host/pipeline/main.c` and `host/tests/test_host.c` (`5/5` C99 unit tests passed with `gcc -std=c99 -Werror`).
  - End-to-end synthetic check passed across all 4 phases (`CALIBRATING` -> `OK` -> `ALERT_DROWSY` -> `OK` -> `CAUTION_OVERLOADED` -> `ALERT_DROWSY`); results recorded in `docs/RESULTS.md`.

## Phase 3: QNX Processes (`acq`, `dsp`, `state`, `ui`, `supervisor`)
- **Status:** DONE (built with `qcc -Vgcc_ntox86_64`; live end-to-end UDP -> `acq` -> `dsp` -> `state` -> `ui` and `slay dsp` supervisor restart verified on QNX 8.0 QEMU VM)
- **Completed:**
  - `qnx/common/msg.h` (IPC structs), `qnx/common/util.{h,c}` (`CLOCK_MONOTONIC`, `SCHED_FIFO`, `name_open` retry, 500 ms `MsgSendPulse` heartbeat).
  - `qnx/acq/main.c`, `qnx/dsp/main.c`, `qnx/state/main.c`, `qnx/ui/main.c`, `qnx/supervisor/main.c`.
  - `qnx/Makefile`, `qnx/run/start.sh`, `qnx/run/stop.sh`, `qnx/run/demo_kill_dsp.sh`, `tools/deploy.ps1`.

## Phase 4: Latency & Load Tools
- **Status:** DONE (built `loadgen` with `qcc`; VM experiments `NOT YET RUN`)
- **Completed:**
  - `tools/loadgen.c`, `tools/latency_report.py`, `docs/QNX_RUN.md`, and `NOT YET RUN` tables in `docs/RESULTS.md`.

## Phase 5: Live Amplifier
- **Status:** SKIPPED (`docs/AMPLIFIER.md` not present; `AmplifierSource` placeholder preserved)

## Phase 6: Documentation & Submission Pack
- **Status:** DONE
- **Completed:**
  - `README.md`, `docs/BUILD.md`, `docs/QNX_EVIDENCE.md`, `docs/ARCHITECTURE.md`, `docs/DEVPOST_DESCRIPTION.md` (505 words), `docs/DEMO_SCRIPT.md`, `docs/LIMITS.md`, `docs/RESULTS.md`, `docs/QNX_RUN.md`.
  - Clean verification: `pytest` (6/6), `test_host.exe` (5/5), `qcc -Vgcc_ntox86_64` clean build of all 6 QNX binaries (`acq`, `dsp`, `state`, `ui`, `supervisor`, `loadgen`).

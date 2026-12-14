# CrewTwin

Real-time crew alertness and cognitive-load monitor for astronauts and pilots, built for **QNX 8.0** (QNX Global Hackathon — Robotics & Medical).

## Overview

CrewTwin streams 4-channel scalp EEG (`Fp1`, `Fp2`, `Fz`, `Pz`) from a host laptop over UDP into a multi-process QNX 8.0 pipeline (`acq` → `dsp` → `state` → `ui`, supervised by a `supervisor` process using QNX message passing, priorities, and High Availability Manager).

Computed indices:
- **Drowsiness ratio**: `D = (theta + alpha) / beta`
- **Cognitive workload ratio**: `L = theta(Fz) / alpha(Pz)`
- **Engagement index**: `E = beta / (alpha + theta)`
- **Blink features**: blink rate and duration from `Fp1` / `Fp2`

## Honest Limits

- **Research prototype only — NOT a medical device.**
- Do not use for clinical diagnosis, safety-critical flight/mission decisions, or medical monitoring.
- No clinical accuracy is claimed.
- Phase 1 includes only the host-side Python bridge, packet specification, UDP verification listener, and unit tests. The QNX 8.0 C99 processes and amplifier-specific driver are not yet implemented.

## Repository Layout

- `bridge/` — Host-side Python 3 UDP bridge, synthetic scenario generator, CSV replay, and unit tests
- `qnx/common/` — Shared packet definitions (`msg.h`) and IPC message structures
- `qnx/acq/` — QNX acquisition process (receives UDP packets, forwards to DSP)
- `qnx/dsp/` — Plain C99 DSP module (band powers, blink detection, no QNX headers) + QNX wrapper
- `qnx/state/` — QNX state estimator (computes `D`, `L`, `E` and alertness state)
- `qnx/ui/` — QNX display/telemetry process
- `qnx/supervisor/` — QNX process supervisor / High Availability Manager integration
- `tools/` — Host diagnostic tools (`udp_listen.py`)
- `data/` — Recorded or replay EEG CSV files
- `docs/` — Packet specification and quickstart documentation

## Build (Placeholder — QNX Phase 2+)

- **Target OS**: QNX Neutrino RTOS 8.0 (x86_64 QEMU target)
- **Toolchain**: `qcc` (C99) for QNX processes; `gcc` for host DSP tests; Python 3 for host bridge
- *Build instructions for QNX binaries will be added in Phase 2.*

## Run

See [docs/QUICKSTART.md](docs/QUICKSTART.md) for Phase 1 instructions to run the host bridge, UDP listener, and tests.

*QNX target run instructions will be added in Phase 2.*

## License

MIT — see [LICENSE](LICENSE).

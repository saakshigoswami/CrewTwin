# CrewTwin — Project Summary & Everything Built So Far

> **Disclaimer:** CrewTwin is a **research prototype**, not a medical device. All indices (`D`, `L`, `E`) are research proxies and thresholds are unvalidated placeholders tuned on synthetic data. We do not claim clinical accuracy or detection of hypoxia, breathing problems, or G-LOC.

---

## 1. What CrewTwin Is

**CrewTwin** is a passive, on-board, real-time **crew alertness and cognitive-load monitor** for astronauts and pilots, built on **BlackBerry QNX Neutrino RTOS 8.0** for the QNX Global Hackathon (Robotics & Medical).

- **Problem it addresses:** Long-duration spaceflight and aviation crews face sleep loss, circadian disruption, and cognitive overload, while deep-space communication delays prevent continuous ground-based monitoring. CrewTwin runs locally with zero crew input or ground link required.
- **"Digital Twin" concept:**
  - Builds a personal 60-second EEG baseline per crew member (with optional slow adaptive updates).
  - Computes real-time alertness/workload indices with a `0`–`1` confidence score.
  - Separates measured values from inferred states (`CALIBRATING`, `OK`, `CAUTION_DROWSY`, `ALERT_DROWSY`, `CAUTION_OVERLOADED`, `SIGNAL_POOR`).
  - Logs a flushed per-second flight-recorder CSV and drives a live aerospace HUD with a photorealistic/holographic digital twin.

### Signal & Processing Chain

```text
EEG Source (Synthetic / EDF Replay / Amp placeholder)
  └─▶ Windows Host Python Bridge (bridge.py, UDP :5005, 250 Hz, 6 ch: Fp1, Fp2, Fz, Pz, O1, O2)
        └─▶ QNX 8.0 VM (QEMU x86_64)
              ├─ acq        (SCHED_FIFO prio 50 RX / 45 TX) ──MsgSend──▶ dsp
              ├─ dsp        (SCHED_FIFO prio 40, name_attach) ──MsgSend──▶ state
              ├─ state      (SCHED_FIFO prio 30, name_attach) ──MsgSend──▶ ui + Flight Log CSV
              ├─ ui         (SCHED_FIFO prio 20, name_attach) ──UDP :5006─▶ Web HUD
              └─ supervisor (posix_spawn + 500 ms MsgSendPulse watchdog)
```

---

## 2. Everything Built Till Now

### A. Host-Side Python Bridge & Packet Spec
- **`qnx/common/msg.h` & `docs/PACKET_FORMAT.md`**: Packed, little-endian UDP wire format (`17`-byte header + interleaved `float32` samples in `µV`, default `4` channels `Fp1, Fp2, Fz, Pz`, `250 Hz`, `25` samples/pkt, UDP port `5005`) plus QNX IPC message structs.
- **`bridge/packet.py`**: Encoder/decoder (`encode_packet`, `decode_packet`) matching `msg.h`.
- **`bridge/synthetic.py`**: Configurable 4-phase synthetic EEG scenario (`baseline` 60 s, `eyes_closed` 30 s, `workload` 60 s, `drowsy` 60 s) with realistic scalp amplitudes, 50 Hz mains hum, and blinks on `Fp1`/`Fp2` (longer in `drowsy`).
- **`bridge/eeg_source.py`**: `EEGSource` interface with `SyntheticSource`, `ReplaySource` (CSV playback at real-time speed), and `AmplifierSource` (`NotImplementedError` placeholder for proprietary hardware SDKs).
- **`bridge/bridge.py`**: CLI tool supporting `--source synthetic|replay|amp`, `--host`, `--port`, `--rate`, `--channels`, `--record`, and `--loop`.
- **`bridge/tests/`**: `6/6` `pytest` tests passing (packet round-trip, interleaving, truncation errors, synthetic sample counts/rates, band-power shifts across phases, replay & amp placeholder).

### B. Plain C99 DSP & State Libraries (Shared Between Host & QNX)
Zero dynamic allocation in the processing path; zero QNX headers so `gcc` on Windows and `qcc` on QNX compile the exact same files:
- **`qnx/dsp/dsp_lib.{h,c}`**:
  - Analytical 2nd-order Butterworth biquad filters (`0.5 Hz` high-pass, `40 Hz` low-pass, `50 Hz` notch; plus `0.1 Hz` HP + `40 Hz` LP for blink duration preservation).
  - Plain-C radix-2 FFT with Hann window and zero-padding over 2-second windows advancing every 1 second (`theta` 4–8 Hz, `alpha` 8–12 Hz, `beta` 13–30 Hz, `gamma` 30–40 Hz).
  - Running MAD-baseline blink detector on `Fp1`/`Fp2` (blink count, rate/min, duration, `long_blink_flag > 500 ms`, 30 s eye-closure heuristic).
  - Per-window signal quality checks (`50 Hz` line-noise ratio, `>30 Hz` HF ratio, flat/saturated channels → `signal_poor`).
- **`qnx/state/state_lib.{h,c}`**:
  - Computes `D = (theta + alpha) / beta`, `L = theta(Fz) / alpha(Pz)`, `E = beta / (alpha + theta)`.
  - 60-second Welford baseline + z-scores (with optional adaptive baseline), hysteresis state machine (`10 s` confirm, `5 s` clear with `0.5` margin), `0`–`1` confidence score, `config/crewtwin.conf` parser, and line-flushed flight-recorder CSV logger.
- **`host/pipeline/main.c` & `host/tests/test_host.c`**:
  - `5/5` C99 unit tests passing (`gcc -std=c99 -O2 -Wall -Wextra -Werror`).
  - End-to-end 210 s synthetic CSV run (`52,500` samples) verified in `docs/RESULTS.md` (`CALIBRATING` → `OK` → `ALERT_DROWSY` → `OK` → `CAUTION_OVERLOADED` → `ALERT_DROWSY`).

### C. QNX 8.0 Multi-Process Pipeline & Deployment
- **`qnx/common/util.{h,c}`**: `CLOCK_MONOTONIC` nanosecond timestamps, `SCHED_FIFO` priority setup (`--no-rt` toggle), `name_open()` retry helper, and 500 ms `MsgSendPulse()` heartbeat thread.
- **`qnx/acq/main.c`**, **`qnx/dsp/main.c`**, **`qnx/state/main.c`**, **`qnx/ui/main.c`**, **`qnx/supervisor/main.c`**:
  - Built cleanly with `qcc -Vgcc_ntox86_64` via `qnx/Makefile`.
  - Live-verified on **QNX 8.0 (`x86_64` QEMU VM)**: UDP `5005` → `acq` → `dsp` → `state` → `ui` (`drops=0`, hop latency ~`2.6`–`17.3 ms`), plus live `slay dsp` fault-recovery demo (`supervisor` detects exit, respawns `dsp` via `posix_spawn()`, prints restart banner, and `acq` reconnects).
- **`qnx/run/` & `tools/deploy.ps1`**: `start.sh`, `stop.sh`, `demo_kill_dsp.sh`, and Windows deployment script.

### D. Tools & Live Aerospace Digital Twin Web HUD
- **`tools/ui_dashboard.py` & `tools/dashboard.html`** (redesigned: 4 tabs — Live Physiology, Digital Twin, Sleep & Circadian, QNX Platform; Pilot/Astronaut profile toggle; readiness fusion; demo-data fallback when QNX is offline):
  - **Tab 1 — Flight Monitor (QNX 8.0 Live):** 3-column aerospace HUD receiving real-time JSON over UDP `5006` from QNX `ui`. Features photorealistic pilot portraits ([tools/pilot_flight.jpg](pilot_flight.jpg) & [tools/pilot_drowsy.jpg](pilot_drowsy.jpg)) with live QNX-driven drowsy cross-fading and blinks, anatomical glowing Brain + 10–20 EEG montage (`Fp1`, `Fp2`, `Fz`, `Pz`), beating Heart, breathing Lungs, live 4-band EEG stack (`Alpha`, `Beta`, `Gamma`, `Theta`), simulated multimodal Autonomic/Safety panels, and mission timeline.
  - **Tab 2 — Sleep Monitor (6-Ch PSG):** Real-time 6-channel sleep EEG (`F3-M2`, `F4-M1`, `C3-M2`, `C4-M1`, `O1-M2`, `O2-M1`), probabilistic softmax sleep staging (`W`, `N1`, `N2`, `N3`, `REM`) across 5 REM cycles, sleeping pilot twin ([tools/pilot_sleep.jpg](pilot_sleep.jpg)), and simulated Apnea detection + manual trigger.
- **`tools/edf_to_csv.py`**: Pure-Python `.edf` to `250 Hz` CrewTwin CSV converter (for Axxonet BESS `.edf` exports).
- **`tools/udp_listen.py`**: Diagnostic UDP packet & drop checker.
- **`tools/loadgen.c` & `tools/latency_report.py`**: QNX CPU load generator and flight-log percentile/jitter analyzer.

### E. Documentation & Submission Pack
- `README.md`, `LICENSE` (MIT), `PROGRESS.md`
- `docs/ARCHITECTURE.md`, `docs/BUILD.md`, `docs/QNX_EVIDENCE.md`, `docs/PACKET_FORMAT.md`, `docs/QUICKSTART.md`, `docs/QNX_RUN.md`
- `docs/DEVPOST_DESCRIPTION.md` (505 words), `docs/DEMO_SCRIPT.md`, `docs/LIMITS.md`, `docs/ASSUMPTIONS.md`, `docs/RESULTS.md`

---

## 3. Current Verification Status

| Check | Status |
| --- | --- |
| Python bridge unit tests (`pytest`) | **PASSED** (`6/6`) |
| Plain C99 DSP + State unit tests (`gcc`) | **PASSED** (`5/5`) |
| End-to-end 210 s synthetic host pipeline | **PASSED** (all 4 phases transition as expected) |
| QNX 8.0 cross-compile (`qcc -Vgcc_ntox86_64`) | **PASSED** (all 6 binaries) |
| Live QNX 8.0 QEMU pipeline + `slay dsp` restart | **PASSED** (`drops=0`, automatic recovery verified) |
| Live Web HUD (`http://127.0.0.1:8080`) | **RUNNING** (HTTP `200`, fed by QNX `ui`) |
| 4 × 5-min QNX VM latency/load benchmarks (`loadgen`) | **`NOT YET RUN`** (commands in `docs/QNX_RUN.md`) |
| Live Axxonet xAMP streaming | **Placeholder** (no public SDK; `.edf` replay supported via `tools/edf_to_csv.py`) |

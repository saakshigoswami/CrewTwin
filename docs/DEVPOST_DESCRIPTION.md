# CrewTwin — Devpost Submission Description

## Inspiration

Long-duration spaceflight and high-tempo aviation missions expose astronauts and pilots to sleep loss, circadian disruption, and cognitive work overload. In deep-space operations, communication delays prevent continuous ground-based telemetry review, creating a need for local, real-time crew-state assessments that operate autonomously without demanding crew time or attention. CrewTwin explores how a deterministic real-time operating system like QNX 8.0 can run an on-board, passive physiological monitoring pipeline with fault isolation and predictable latency.

## What It Does

CrewTwin is a research prototype that monitors six-channel scalp EEG (`Fp1`, `Fp2`, `Fz`, `Pz`, plus occipital `O1`, `O2` for posterior alpha, with mastoid reference and `Fpz` ground) in real time. An EEG amplifier (or a configurable synthetic/CSV replay source during development) connects through a host-side Python bridge that streams packed UDP packets to a QNX 8.0 target. All signal processing, state estimation, and fault supervision run on QNX 8.0.

Each second (over a 2-second Hann-windowed FFT hop), CrewTwin computes three published research proxies:
- **Drowsiness ratio:** `D = (theta + alpha) / beta`
- **Cognitive workload ratio:** `L = theta(Fz) / alpha(Pz)`
- **Engagement index:** `E = beta / (alpha + theta)`

It also tracks blink rate and long-blink events (`> 500 ms`) on `Fp1`/`Fp2` using a running median-absolute-deviation (MAD) baseline, checks signal quality (50 Hz line noise, high-frequency muscle/EMG noise, flat or saturated channels), and pairs every inferred state (`OK`, `CAUTION_DROWSY`, `ALERT_DROWSY`, `CAUTION_OVERLOADED`, `SIGNAL_POOR`) with a `0` to `1` confidence score and a per-second flight-recorder CSV log.

## How We Built It & QNX 8.0 Architecture

CrewTwin is structured as five isolated C99 processes on QNX 8.0 (`qcc -Vgcc_ntox86_64`), communicating via native QNX IPC:
- **`acq` (priority 50 RX / 45 TX):** Receives UDP packets on a high-priority `SCHED_FIFO` thread, stamps `CLOCK_MONOTONIC` arrival time, counts sequence drops, and forwards 1-second hops via `MsgSend()`.
- **`dsp` (priority 40):** Attaches `crewtwin/dsp` via `name_attach()`, runs biquad IIR filters (`0.5 Hz` high-pass, `40 Hz` low-pass, `50 Hz` notch), a plain-C radix-2 FFT, and MAD blink detection with zero dynamic allocation in the processing path.
- **`state` (priority 30):** Computes `D`, `L`, and `E` against a 60-second personal baseline, applies a hysteresis state machine, logs hop latency, and forwards updates to `ui`.
- **`ui` (priority 20):** Displays ANSI-coloured telemetry and supervisor restart banners.
- **`supervisor`:** Spawns all processes via `posix_spawn()`, monitors 500 ms `MsgSendPulse()` heartbeats with `TimerTimeout()`, and automatically restarts any crashed or silent process.

The core DSP and state libraries (`dsp_lib.c`, `state_lib.c`) are plain C99 with no QNX headers, enabling identical host unit testing with `gcc`.

## Honest Limits & What's Next

CrewTwin is a **research prototype, not a medical device**. All indices are research proxies, thresholds are unvalidated placeholders tuned on synthetic data, and sustained eye closure cannot be reliably detected from frontal EEG alone. We do not claim to detect hypoxia, breathing problems, or G-LOC. Latency measurements cover QNX processing only (excluding the host bridge and network). Next steps are running the 4-condition QNX VM load benchmark (`loadgen` with and without `SCHED_FIFO`) and plugging in live amplifier hardware via `AmplifierSource`.

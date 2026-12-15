# CrewTwin

**Passive, on-board, real-time crew alertness and cognitive-load monitor for astronauts and pilots — running on QNX 8.0.**

## The Problem

Long-duration spaceflight and aviation missions expose crews to sleep loss, circadian disruption, and cognitive work overload. Deep-space crews also face communication delays that prevent continuous ground-based monitoring, creating a need for local, real-time crew-state assessments that require zero crew time or attention.

CrewTwin is a research prototype that monitors 6-channel scalp EEG (`Fp1`, `Fp2`, `Fz`, `Pz`, `O1`, `O2`; mastoid reference; `Fpz` ground), computes alertness and workload proxies locally on QNX 8.0 with no ground link, and pairs each inferred state with a confidence score and a per-second flight-recorder log.

## Architecture

```mermaid
flowchart LR
    AMP["EEG Source / Synthetic / CSV"] --> BR["Host Python Bridge (bridge.py)"]
    BR -->|"UDP :5005"| ACQ["acq (prio 50/45)"]
    ACQ -->|"MsgSend HOP_SAMPLES"| DSP["dsp (prio 40)"]
    DSP -->|"MsgSend DSP_FEATURES"| STATE["state (prio 30)"]
    STATE -->|"MsgSend STATE_UPDATE"| UI["ui (prio 20)"]
    STATE --> LOG["Flight Log CSV"]
    SUP["supervisor (posix_spawn + 500ms pulse watchdog)"] -.->|"500ms pulses / restart"| ACQ
    SUP -.-> DSP
    SUP -.-> STATE
    SUP -.-> UI
```

## Run the Demo in Five Commands

1. **Test the host C99 + Python pipeline:**
   ```powershell
   gcc -std=c99 -O2 -Wall -Wextra -Werror -Iqnx/dsp -Iqnx/state host/tests/test_host.c qnx/dsp/dsp_lib.c qnx/state/state_lib.c -o build/test_host.exe -lm && .\build\test_host.exe
   ```
2. **Configure your QNX VM IP:**
   ```powershell
   Copy-Item config\qnx_target.env.example config\qnx_target.env   # set QNX_VM_IP=...
   ```
3. **Cross-compile and deploy to QNX 8.0 VM:**
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\deploy.ps1
   ```
4. **Start CrewTwin on the QNX VM (via SSH):**
   ```sh
   cd /tmp/crewtwin && ./qnx/run/start.sh
   ```
5. **Stream EEG from the Windows host:**
   ```powershell
   py -m bridge.bridge --source synthetic --host <QNX_VM_IP> --port 5005
   ```

## Results

- **Host C99 & Python verification:** `5/5` C99 unit tests and `6/6` Python `pytest` tests pass. On the 210 s synthetic scenario (`52,500` samples at `250 Hz`), the pipeline transitions cleanly: `CALIBRATING` → `OK` → `ALERT_DROWSY` (eyes closed) → `OK` → `CAUTION_OVERLOADED` (workload) → `ALERT_DROWSY` (drowsy).
- **QNX 8.0 build:** All 6 QNX binaries (`acq`, `dsp`, `state`, `ui`, `supervisor`, `loadgen`) compile cleanly with `qcc -Vgcc_ntox86_64`.
- **QNX 8.0 VM runtime latency experiments:** `NOT YET RUN` (pending target VM IP; see [docs/RESULTS.md](docs/RESULTS.md) and [docs/QNX_RUN.md](docs/QNX_RUN.md)).

## Honest Limits

- **Research prototype only — NOT a medical device.**
- Indices (`D`, `L`, `E`) are published research proxies; all thresholds are unvalidated placeholders tuned on synthetic data.
- Sustained eye closure cannot be reliably detected from frontal EEG alone.
- We do **not** claim to detect hypoxia, breathing problems, or G-induced loss of consciousness (G-LOC).
- See [docs/LIMITS.md](docs/LIMITS.md) for the full list.

## License

MIT — see [LICENSE](LICENSE).

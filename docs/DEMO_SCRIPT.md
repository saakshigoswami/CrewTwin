# CrewTwin Demo Video Script (2:50 — Under 3 Minutes)

*Note: Use original narration and system terminal recordings only. No third-party trademarks or copyrighted music.*

- **0:00 – 0:20 | The Problem**
  - Visual: Title card ("CrewTwin — On-Board Crew State Monitor on QNX 8.0") + architecture diagram.
  - Narration: "Astronauts and pilots face sleep loss, circadian disruption, and cognitive overload—and deep-space crews can't rely on ground-based monitoring due to communication delays. CrewTwin is a passive, local crew-state research prototype running on QNX 8.0."

- **0:20 – 0:40 | Electrodes & Setup**
  - Visual: Show 6-channel montage diagram (`Fp1`, `Fp2`, `Fz`, `Pz`, `O1`, `O2`, mastoid ref, `Fpz` ground) and host-to-QNX UDP bridge command.
  - Narration: "Six scalp channels—Fp1, Fp2, Fz, Pz, plus occipital O1 and O2 for alpha—stream over a packed UDP link from a Python bridge into our QNX 8.0 virtual machine, where all signal processing and state estimation run."

- **0:40 – 1:20 | Live Display Across Phases**
  - Visual: Split screen showing `bridge.py --source synthetic` and the QNX `ui` terminal scrolling through `CALIBRATING` (eyes open), `ALERT_DROWSY` (eyes closed), `CAUTION_OVERLOADED` (workload), and `ALERT_DROWSY` (drowsy + long blinks).
  - Narration: "During the first 60 seconds, CrewTwin builds a personal baseline. As the scenario moves through eyes-closed, cognitive workload, and drowsy phases, you see the drowsiness ratio D, workload ratio L, engagement index E, confidence score, and state transitions update every second."

- **1:20 – 1:50 | Fault Tolerance: Kill `dsp` & Supervisor Restart**
  - Visual: Run `./qnx/run/demo_kill_dsp.sh` (`slay dsp`) in a second SSH terminal. Show the red `SUPERVISOR RESTART NOTICE` banner appear in `ui` and telemetry resume automatically.
  - Narration: "Each process sends 500-millisecond heartbeat pulses to the QNX supervisor. When we kill the DSP process, the supervisor detects the exit, respawns it with posix_spawn, and `acq` reconnects via name_open with no manual intervention."

- **1:50 – 2:20 | Latency Under Load (RT vs `--no-rt`)**
  - Visual: Show `loadgen` running on QNX and `tools/latency_report.py` comparing `SCHED_FIFO` real-time priorities against `--no-rt`.
  - Narration: "We also benchmark QNX hop latency under CPU contention using `loadgen`, comparing `SCHED_FIFO` real-time priorities—50 down to 20—against default scheduling."

- **2:20 – 2:50 | Architecture & QNX Features**
  - Visual: Show `docs/QNX_EVIDENCE.md` and `qnx/` directory tree, closing with the disclaimer slide.
  - Narration: "CrewTwin uses real QNX 8.0 primitives—`name_attach`, `MsgSend`/`MsgReceive`, pulses, `SCHED_FIFO`, `CLOCK_MONOTONIC`, and `posix_spawn`. It is a research prototype, not a medical device. Thanks for watching."

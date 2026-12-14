# CrewTwin Experimental Results

> **Disclaimer:** CrewTwin is a research prototype, not a medical device. All indices (`D`, `L`, `E`) are research proxies and thresholds are placeholders tuned on synthetic data. QNX latency measurements cover processing on the QNX VM only and exclude the host bridge and UDP network; the algorithm itself requires a 2-second FFT window and 10-second confirmation rules.

---

## 1. Host Results (Plain C99 Pipeline on Windows 11)

- **Date:** 2026-12-14
- **Unit tests command:**
  ```powershell
  gcc -std=c99 -O2 -Wall -Wextra -Werror -Iqnx/dsp -Iqnx/state host/tests/test_host.c qnx/dsp/dsp_lib.c qnx/state/state_lib.c -o build/test_host.exe -lm
  ./build/test_host.exe
  ```
  Result: **5/5 C99 unit tests PASSED** (`test_biquad_responses`, `test_fft_known_sine`, `test_band_power_tones`, `test_blink_detector`, `test_state_machine_and_hysteresis`).
- **Python bridge tests command:**
  ```powershell
  & "C:\Program Files\PsychoPy\python.exe" -m pytest -v bridge/tests
  ```
  Result: **6/6 pytest tests PASSED**.
- **End-to-end synthetic scenario command:**
  ```powershell
  ./build/host_pipeline.exe data/synthetic_scenario.csv --log data/host_flight.csv
  ```
  Processed `52500` samples (`210.0 s` at `250 Hz`, `209` 1-second hops).

### Observed State Transitions Across Synthetic Phases

| Time | Scenario Phase | State Output | Confidence | `D` (`z_D`) | `L` (`z_L`) | `E` | Blink Rate |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `2.0 s` | Baseline (eyes open) | `CALIBRATING` | `0.20` | `1.79` (`+0.00`) | `0.14` (`+0.00`) | `0.56` | `0.0/m` |
| `61.0 s` | Eyes closed start | `OK` | `0.91` | `8.65` (`+15.63`) | `0.07` (`-1.21`) | `0.12` | `16.0/m` |
| `70.0 s` | Eyes closed (high alpha) | `ALERT_DROWSY` | `0.93` | `18.23` (`+37.36`) | `0.02` (`-1.73`) | `0.05` | `16.0/m` |
| `96.0 s` | Workload (drowsy cleared) | `OK` | `0.91` | `1.33` (`-0.99`) | `36.02` (`+358.32`) | `0.75` | `16.0/m` |
| `100.0 s` | Workload (high Fz theta / low Pz alpha) | `CAUTION_OVERLOADED` | `0.89` | `1.25` (`-1.16`) | `31.08` (`+308.93`) | `0.80` | `15.0/m` |
| `160.0 s` | Drowsy (high theta+alpha, low beta, long blinks) | `ALERT_DROWSY` | `0.93` | `142.40` (`+319.00`) | `0.72` (`+5.34`) | `0.01` | `16.0/m` |

### Tuning Applied During Host Verification

- Set the minimum baseline standard-deviation floor in `welford_std()` (`qnx/state/state_lib.c`) to `0.25 * |mean|` (minimum `0.10`) so near-stationary synthetic baselines do not produce extreme z-scores on minor fluctuations.
- Adjusted `workload` phase in `bridge/synthetic.py` (`beta_uv = 16.0`, `Pz theta_uv = 5.0`) so `D` returns below baseline while `L = theta(Fz) / alpha(Pz)` rises, allowing `ALERT_DROWSY` from eyes-closed to clear before `CAUTION_OVERLOADED` engages.
- Adjusted `drowsy` phase `blink_duration_s` to `1.10 s` (full raised-cosine base) so the portion above the MAD blink threshold reliably exceeds `500 ms`.

---

## 2. QNX 8.0 VM Latency & Load Experiments

All QNX 8.0 binaries (`acq`, `dsp`, `state`, `ui`, `supervisor`, `loadgen`) compiled cleanly on Windows 11 with `qcc -Vgcc_ntox86_64`.

Runtime experiments on the QNX VM are **`NOT YET RUN`** because `config/qnx_target.env` (with `QNX_VM_IP`) is not yet configured. See [docs/QNX_RUN.md](QNX_RUN.md) for the exact commands to run on the VM.

| Experiment (5 min each) | Median Hop Latency (us) | 99th Pct Hop Latency (us) | Max Hop Latency (us) | Hop-Period Jitter (ms) |
| --- | --- | --- | --- | --- |
| Idle + Real-Time (`SCHED_FIFO`) | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` |
| Under Load (`loadgen`) + Real-Time (`SCHED_FIFO`) | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` |
| Idle + `--no-rt` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` |
| Under Load (`loadgen`) + `--no-rt` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` | `NOT YET RUN` |

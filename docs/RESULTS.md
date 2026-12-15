# CrewTwin measured results

All numbers come from the flight-recorder CSV written by the `state` process on a QNX 8.0 x86_64 virtual
machine (QEMU, 2 vCPU, 1 GB) and were summarised with `tools/latency_report.py`.

- **Stream:** 6-channel EEG (Fp1, Fp2, Fz, Pz, O1, O2) at 250 Hz, 25 samples per UDP packet, one run per case.
- **Hop latency:** time from receipt of the last UDP packet of a 1-second hop in `acq` to the state update in `state`
  (acq -> dsp -> state, two Neutrino message-passing hops plus DSP).
- **Load:** `loadgen --threads 4 --prio 10` (4 busy threads on the 2-vCPU VM) running alongside the pipeline.
- **RT on / off:** SCHED_FIFO priorities (acq 50, dsp 40, state 30, ui 20, supervisor 60) vs. `--no-rt`.

| Case | Hops logged | Median | 99th pct | Max | Dropped packets |
|---|---|---|---|---|---|
| Idle, RT on | 298 | 9.2 ms | 62.6 ms | 86.3 ms | 0 |
| Idle, RT off | 298 | 12.2 ms | 209 ms | 615 ms | 0 |
| **Loaded, RT on** | 282 | **11.8 ms** | **52.2 ms** | **80.4 ms** | 0 |
| **Loaded, RT off** | 48 | 204 ms | 16.1 s | 16.6 s | 0 |
| Real EEG (PhysioNet S001R01, 3 loops), RT on | 182 | 11.2 ms | 60.8 ms | 249 ms | 0 |

## What this shows

- With real-time scheduling the pipeline's latency under CPU load (median 11.8 ms, max 80 ms) is about the same as
  idle. Without it, the same load pushes latency to seconds, the pipeline logs only 48 of ~300 hops, and the
  supervisor restarts a starved stage (`acq`, reason `heartbeat_timeout`).
- The real EEG recording (PhysioNet EEG Motor Movement/Imagery S001R01, channels Fp1/Fp2/Fz/Pz/O1/O2) calibrated its
  60-second baseline and stayed in state OK with confidence 0.8, as expected for a resting recording.

## Caveats (read before quoting)

- Single run per case on a virtual machine; absolute numbers will differ on hardware.
- The first loaded/RT run failed: the supervisor ran at the same priority as the load generator and restarted healthy
  stages, and each restart truncated the flight log. Fixes: the supervisor now runs at priority 60 and the flight log
  appends across restarts. The loaded rows above are from the rerun after those fixes.
- "Hop-period jitter" printed by `latency_report.py` compares signal timestamps, not wall-clock time, and is not meaningful.
- The EEG stream is synthetic except for the PhysioNet row. This is a research prototype, not a medical device.

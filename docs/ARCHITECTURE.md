# CrewTwin Architecture

## Process & Thread Topology

CrewTwin splits host acquisition from QNX 8.0 real-time processing across five independent QNX processes:

1. **`supervisor`** (`qnx/supervisor/main.c`):
   - Attaches `crewtwin/sup` via `name_attach()`.
   - Spawns `ui`, `state`, `dsp`, and `acq` in dependency order using `posix_spawn()`.
   - Listens for 500 ms `CREWT_PULSE_HEARTBEAT` pulses with `TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE)`.
   - Restarts any child that exits (`waitpid(..., WNOHANG)`) or stops sending heartbeats for > 2.0 s, and notifies `ui` via `CREWT_MSG_RESTART_NOTICE`.

2. **`acq`** (`qnx/acq/main.c`):
   - **RX thread** (`SCHED_FIFO` prio `50`): Non-blocking UDP socket on port `5005`, stamps `CLOCK_MONOTONIC`, tracks sequence drops, writes samples to a fixed ring buffer.
   - **TX thread** (`SCHED_FIFO` prio `45`): Batches 1-second hops (`250` samples x `4` channels) and sends `CREWT_MSG_HOP_SAMPLES` to `crewtwin/dsp` via `MsgSend()`.

3. **`dsp`** (`qnx/dsp/main.c`, `SCHED_FIFO` prio `40`):
   - Attaches `crewtwin/dsp`, receives 1 s hops, runs `dsp_lib.c` (0.5 Hz HP, 40 Hz LP, 50 Hz notch, 2 s Hann-windowed radix-2 FFT, MAD blink detector, signal quality).
   - Sends `CREWT_MSG_DSP_FEATURES` to `crewtwin/state`.

4. **`state`** (`qnx/state/main.c`, `SCHED_FIFO` prio `30`):
   - Attaches `crewtwin/state`, runs `state_lib.c` (`D`, `L`, `E`, 60 s Welford baseline, z-scores, hysteresis state machine, confidence).
   - Computes `hop_latency_us` from `last_pkt_rx_ns` to completion, flushes one CSV row per second to `/tmp/crewtwin_flight.csv`, and sends `CREWT_MSG_STATE_UPDATE` to `crewtwin/ui`.

5. **`ui`** (`qnx/ui/main.c`, `SCHED_FIFO` prio `20`):
   - Attaches `crewtwin/ui` and prints ANSI-coloured status lines and supervisor restart banners.

## Failure Handling

- All senders (`acq`, `dsp`, `state`) use `crewt_name_open_retry()` and automatically re-open the downstream channel if `MsgSend()` fails (e.g. after `slay dsp` and supervisor respawn).
- All receivers handle `_PULSE_CODE_DISCONNECT` by calling `ConnectDetach(pulse.scoid)` so channel resources do not leak across restarts.

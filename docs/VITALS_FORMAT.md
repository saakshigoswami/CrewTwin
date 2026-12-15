# CrewTwin Vitals Channel

EEG goes through the QNX pipeline (`docs/PACKET_FORMAT.md`). All other physiological and
environment signals use a second, much simpler path — the **vitals channel** — so any sensor
can be plugged in without touching the QNX code.

```text
sensor / script ──UDP JSON, port 5007, ~1 Hz──▶ tools/ui_dashboard.py ──SSE──▶ HUD
                                               (validates + whitelists)
```

While a field keeps arriving (last value < 5 s old) the HUD uses the real value, and the
matching tile / waveform tag switches from `SIM` to `LIVE`. If the stream stops, the HUD falls
back to its simulated model and logs the event. The header chip shows `VITALS n LIVE`.

> This quick path **does not run on QNX**. Only the EEG chain (acq → dsp → state → ui) does.

## Message

One UTF-8 JSON object per UDP datagram. Any subset of fields may be sent.

```json
{"type":"vitals","t":12.5,"hr":72,"hrv":52,"spo2":98.4,"rr":14,"gz":1.1}
```

| Field | Meaning | Unit | Accepted range | Profile |
| --- | --- | --- | --- | --- |
| `hr` | Heart rate | bpm | 20–250 | both |
| `hrv` | HRV (RMSSD) | ms | 1–300 | both |
| `spo2` | Oxygen saturation | % | 50–100 | both |
| `rr` | Respiration rate | breaths/min | 2–60 | both |
| `sys`, `dia` | Blood pressure | mmHg | 50–260 / 30–160 | both |
| `core`, `skin` | Core / skin temperature | °C | 30–43 / 20–42 | both |
| `eda` | Electrodermal activity | µS | 0–60 | both |
| `hydr` | Hydration | % | 30–100 | both |
| `gz` | G-load (Gz) | G | −5–15 | pilot |
| `cab_alt` | Cabin altitude | ft | −1000–60000 | pilot |
| `pvt` | Reaction time (PVT) | ms | 100–2000 | pilot |
| `sdr` | Spatial-disorientation risk | % | 0–100 | pilot |
| `co2` | Cabin ppCO₂ | mmHg | 0–30 | astronaut |
| `ppo2` | Cabin ppO₂ | kPa | 5–50 | astronaut |
| `rad` | Radiation dose rate | µSv/h | 0–1000 | astronaut |
| `debt` | Sleep debt | h | 0–48 | astronaut |
| `circ` | Circadian misalignment | h | 0–24 | astronaut |

`t` is the sender's timestamp in seconds (informational). Unknown fields, non-numeric values,
NaN/∞ and out-of-range values are dropped by the server; they never reach the browser.

## Senders

```powershell
# Synthetic vitals that follow the EEG scenario phases (baseline / eyes-closed / workload / drowsy)
py -m bridge.vitals --source synthetic --profile pilot --host 127.0.0.1 --port 5007

# Replay a CSV: columns `timestamp_s` plus any field names above (blank cell = not sent)
py -m bridge.vitals --source replay --csv my_vitals.csv --loop
```

Anything that can send a UDP datagram works — a Python script reading a BLE heart-rate strap, an
LSL bridge, a microcontroller, `Send-UdpDatagram`, etc. Run the dashboard with
`py tools/ui_dashboard.py [--vitals-port 5007]`.

## Tests

`py -m pytest bridge/tests` — round-trip, range/type sanitising, rejection of non-vitals
messages, per-profile synthetic fields, phase trends and CSV replay.

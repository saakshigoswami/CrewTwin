# CrewTwin Quickstart (Phase 1 — Host Bridge)

## 1. Run Unit Tests

Using `pytest`:

```powershell
# Windows (if pytest is installed in your Python environment, e.g. PsychoPy / venv)
& "C:\Program Files\PsychoPy\python.exe" -m pytest -v bridge/tests
```

Or on Linux / macOS / a virtual environment with `pytest` on `PATH`:

```bash
python3 -m pytest -v bridge/tests
```

## 2. Run Listener and Bridge Together on One Machine

Open **Terminal 1** (start the UDP listener first):

```bash
python -m tools.udp_listen --host 127.0.0.1 --port 5005
```
*(Or `py tools/udp_listen.py --host 127.0.0.1 --port 5005` on Windows.)*

Open **Terminal 2** (stream synthetic EEG at 250 Hz, 6 channels, 25 samples/packet):

```bash
py -m bridge.bridge --source synthetic --host 127.0.0.1 --port 5005 --rate 250 --channels 6
```

You should see ~10.0 packets/s (`pps=10.0`), `ch=4`, `rate=250 Hz`, `drops=0`, and sample values in `uV`.

## 3. Record and Replay a CSV

Record synthetic packets to `data/session.csv`:

```bash
py -m bridge.bridge --source synthetic --host 127.0.0.1 --port 5005 --record data/session.csv
```

Replay that CSV back over UDP:

```bash
py -m bridge.bridge --source replay --csv data/session.csv --host 127.0.0.1 --port 5005
```

## Load your own EEG or connect an amplifier

In the HUD (`py tools/ui_dashboard.py`, then open http://127.0.0.1:8080) click **⇪ DATA SOURCE**:

- **Load a recording**: choose a `.csv` (`timestamp_s,Fp1,Fp2,Fz,Pz,O1,O2`, µV) or an `.edf`. For an EDF
  with a different montage, map channels with a spec such as `FP1,FP2,F3+F4,P3+P4,O1,O2`
  (`A+B` averages two channels, e.g. Fz ≈ mean(F3, F4)). The file is replayed in real time into the QNX target.
- **Plug in an amplifier**: send UDP packets in the CrewTwin format (see `docs/PACKET_FORMAT.md`) to the target's port 5005.
  `AmplifierSource` in `bridge/eeg_source.py` is a placeholder for a vendor-specific driver.

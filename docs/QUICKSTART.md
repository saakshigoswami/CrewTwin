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

Open **Terminal 2** (stream synthetic EEG at 250 Hz, 4 channels, 25 samples/packet):

```bash
py -m bridge.bridge --source synthetic --host 127.0.0.1 --port 5005 --rate 250 --channels 4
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

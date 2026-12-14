# Running CrewTwin on the QNX 8.0 VM

## 1. Configure Target IP

```powershell
Copy-Item config\qnx_target.env.example config\qnx_target.env
# Edit config\qnx_target.env and set QNX_VM_IP=<your QNX VM IP>
```

## 2. Build and Deploy from Windows 11

```powershell
powershell -ExecutionPolicy Bypass -File tools\deploy.ps1
```

## 3. Run End-to-End Synthetic Pipeline on QNX

In **SSH Terminal 1** (on QNX VM):

```sh
cd /tmp/crewtwin
./qnx/run/start.sh
```

In **Windows Terminal 2** (on host laptop):

```powershell
py -m bridge.bridge --source synthetic --host <QNX_VM_IP> --port 5005 --rate 250 --channels 4
```

## 4. Demonstrate Supervisor Auto-Restart

While the pipeline is running, open **SSH Terminal 2** on the QNX VM:

```sh
cd /tmp/crewtwin
./qnx/run/demo_kill_dsp.sh
```

Observe the red `SUPERVISOR RESTART NOTICE` banner in **SSH Terminal 1** (`ui`) and continued processing.

## 5. Run the 4 Latency & Load Experiments (5 Minutes Each)

1. **Idle + Real-Time (`SCHED_FIFO`)**:
   - QNX: `./qnx/run/start.sh`
   - Host: `py -m bridge.bridge --source synthetic --host <QNX_VM_IP> --port 5005 --loop` (stop after 5 min)
   - Copy `/tmp/crewtwin_flight.csv` to host: `scp root@<QNX_VM_IP>:/tmp/crewtwin_flight.csv data/flight_idle_rt.csv`
   - Analyze: `py tools/latency_report.py data/flight_idle_rt.csv`

2. **Under Load + Real-Time (`SCHED_FIFO`)**:
   - QNX Terminal A: `./qnx/bin/loadgen --threads 4 --prio 10`
   - QNX Terminal B: `./qnx/run/start.sh`
   - Host: stream 5 min, copy log to `data/flight_load_rt.csv`, run `py tools/latency_report.py data/flight_load_rt.csv`

3. **Idle + `--no-rt`**:
   - QNX: `./qnx/run/start.sh --no-rt`
   - Stream 5 min, copy log to `data/flight_idle_nort.csv`, run `py tools/latency_report.py data/flight_idle_nort.csv`

4. **Under Load + `--no-rt`**:
   - QNX Terminal A: `./qnx/bin/loadgen --threads 4 --prio 10`
   - QNX Terminal B: `./qnx/run/start.sh --no-rt`
   - Stream 5 min, copy log to `data/flight_load_nort.csv`, run `py tools/latency_report.py data/flight_load_nort.csv`

# CrewTwin Build & Run Guide

## Toolchain & Target

- **QNX SDP Version:** QNX SDP 8.0.6
- **Target:** QNX 8.0 `x86_64` virtual machine created with `mkqnximage`
- **VM platform:** `qemu` (`qemu-system-x86_64.exe` on Windows 11)
- **Toolchain:** `qcc -Vgcc_ntox86_64` from QNX SDP 8.0.6 on a Windows 11 host (use `QNX_ARCH=aarch64le` only if targeting ARM64)
- **Host C99 Compiler:** MinGW-w64 `gcc` (WinLibs UCRT) for host unit tests and CSV pipeline
- **Host Python:** Python 3.10+ with `pytest`

## 1. Host Tests (Windows 11)

```powershell
# Python bridge tests
& "C:\Program Files\PsychoPy\python.exe" -m pytest -v bridge/tests

# Plain C99 DSP + State unit tests
mkdir -Force build | Out-Null
gcc -std=c99 -O2 -Wall -Wextra -Werror -Iqnx/dsp -Iqnx/state host/tests/test_host.c qnx/dsp/dsp_lib.c qnx/state/state_lib.c -o build/test_host.exe -lm
.\build\test_host.exe

# Host CSV pipeline
gcc -std=c99 -O2 -Wall -Wextra -Werror -Iqnx/dsp -Iqnx/state host/pipeline/main.c qnx/dsp/dsp_lib.c qnx/state/state_lib.c -o build/host_pipeline.exe -lm
.\build\host_pipeline.exe data\synthetic_scenario.csv --log data\host_flight.csv
```

## 2. Cross-Compile for QNX 8.0 (Windows 11)

Open a `cmd.exe` (or call from PowerShell) and source `qnxsdp-env.bat`:

```cmd
call %USERPROFILE%\qnx800\qnxsdp-env.bat
make -C qnx all
```

This produces `qnx/bin/acq`, `qnx/bin/dsp`, `qnx/bin/state`, `qnx/bin/ui`, `qnx/bin/supervisor`, and `qnx/bin/loadgen`.

## 3. Deploy & Run on QNX 8.0 VM

```powershell
Copy-Item config\qnx_target.env.example config\qnx_target.env
# Edit config\qnx_target.env with QNX_VM_IP=<VM_IP>

# Copy binaries and scripts via scp
ssh root@<VM_IP> "mkdir -p /tmp/crewtwin/qnx/bin /tmp/crewtwin/qnx/run /tmp/crewtwin/config"
scp qnx/bin/* root@<VM_IP>:/tmp/crewtwin/qnx/bin/
scp qnx/run/*.sh root@<VM_IP>:/tmp/crewtwin/qnx/run/
scp config/crewtwin.conf root@<VM_IP>:/tmp/crewtwin/config/
ssh root@<VM_IP> "chmod +x /tmp/crewtwin/qnx/bin/* /tmp/crewtwin/qnx/run/*.sh"
```

Or run the helper script:

```powershell
powershell -ExecutionPolicy Bypass -File tools\deploy.ps1
```

On the QNX VM (via `ssh root@<VM_IP>`):

```sh
cd /tmp/crewtwin
./qnx/run/start.sh
```

On the Windows host:

```powershell
py -m bridge.bridge --source synthetic --host <VM_IP> --port 5005 --rate 250 --channels 4
```

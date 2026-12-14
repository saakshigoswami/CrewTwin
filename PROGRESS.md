# CrewTwin Progress Log

## Phase 1: Host Bridge & Packet Spec
- **Status:** DONE
- **Completed:**
  - Repository skeleton (`README.md`, `LICENSE`, `.gitignore`, `Makefile`, `config/qnx_target.env.example`, `config/crewtwin.conf`, `qnx/` stubs).
  - Packet format documented in `docs/PACKET_FORMAT.md` and defined in `qnx/common/msg.h` (packed, little-endian, default 4 ch, 250 Hz, 25 samples/pkt, UDP port 5005).
  - Python bridge (`bridge/packet.py`, `bridge/synthetic.py`, `bridge/eeg_source.py`, `bridge/bridge.py`) and diagnostic listener (`tools/udp_listen.py`).
  - Unit tests in `bridge/tests/` (`6 passed` via pytest).

## Phase 2: Processing & Decision Libraries (Plain C99) + Host Harness
- **Status:** IN PROGRESS
- **Next:** Implement `qnx/dsp/dsp_lib.{h,c}`, `qnx/state/state_lib.{h,c}`, `host/pipeline/`, `host/tests/`, and run end-to-end host synthetic check.

## Phase 3: QNX Processes (`acq`, `dsp`, `state`, `ui`, `supervisor`)
- **Status:** PENDING

## Phase 4: Latency & Load Tools
- **Status:** PENDING

## Phase 5: Live Amplifier (`docs/AMPLIFIER.md` check)
- **Status:** PENDING (skipped unless `docs/AMPLIFIER.md` is provided)

## Phase 6: Documentation & Submission Pack
- **Status:** PENDING

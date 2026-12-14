# CrewTwin Design Assumptions

1. **Research prototype only:** All indices (`D`, `L`, `E`), blink thresholds, and state machine z-score cutoffs are unvalidated research proxies tuned on synthetic data.
2. **UDP default port:** Standardized on UDP port `5005` (per master plan Section 4) across `bridge.py`, `udp_listen.py`, `config/crewtwin.conf`, and `qnx/acq`.
3. **Shared C99 libraries:** `qnx/dsp/dsp_lib.c` and `qnx/state/state_lib.c` use only C99 standard headers (`<stdint.h>`, `<stdbool.h>`, `<stddef.h>`, `<math.h>`, `<stdio.h>`, `<stdlib.h>`, `<string.h>`) with no QNX headers and no dynamic allocation in the processing path, so both `host/` (`gcc`) and `qnx/` (`qcc`) compile the exact same source files.
4. **Line noise & sampling:** Default sample rate is 250 Hz, 4 channels (`Fp1`, `Fp2`, `Fz`, `Pz`), 50 Hz mains notch. Biquad filter coefficients are computed analytically from `sample_rate_hz` so other sample rates work without hardcoding.
5. **Sustained eye closure:** As noted in `dsp_lib.c`, sustained eye closure cannot be reliably detected from frontal EEG alone; the eye-closure fraction metric is a heuristic based on prolonged blink-like deflections on `Fp1`/`Fp2`.
6. **QNX VM target:** `config/qnx_target.env` is not present yet; if the VM is unreachable during Phase 3/4, QNX binaries will be cross-compiled (if `qcc` is accessible) and `docs/QNX_RUN.md` will document exact deployment/run commands with `NOT YET RUN` markers in `docs/RESULTS.md`.

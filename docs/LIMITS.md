# CrewTwin Honest Limits

1. **Not a medical device:** CrewTwin is a hackathon research prototype. It must never be used for clinical diagnosis, medical monitoring, or safety-critical flight/spacecraft decisions.
2. **Research proxies only:** The indices `D = (theta + alpha) / beta`, `L = theta(Fz) / alpha(Pz)`, and `E = beta / (alpha + theta)` are published research proxies, not direct measurements of neurological state.
3. **Unvalidated thresholds:** All z-score thresholds (`d_caution_z`, `d_alert_z`, `l_caution_z`), confirmation windows (`10 s`), clear margins (`0.5`), and signal-quality cutoffs are placeholders tuned on synthetic data and limited personal testing.
4. **Eye closure limitation:** Sustained eye closure cannot be reliably detected from frontal EEG (`Fp1`, `Fp2`) alone; the `eye_closure_fraction_30s` metric is only a coarse heuristic based on prolonged blink-like deflections.
5. **No hypoxia, breathing, or G-LOC detection:** CrewTwin has no pulse oximetry, respiratory, or hemodynamic sensors and makes no claim to detect hypoxia, breathing problems, or G-induced loss of consciousness (G-LOC).
6. **Latency scope:** Reported `hop_latency_us` measures processing latency on QNX only (from arrival of the last UDP packet of a hop in `acq` to state completion in `state`), excluding the host Python bridge and UDP network. In addition, the algorithm itself requires a 2-second FFT window and 10-second confirmation rules.
7. **Hardware & sample size:** Current validation is based on synthetic 6-channel EEG scenarios (and, when connected, single-person recordings), not multi-subject clinical trials.

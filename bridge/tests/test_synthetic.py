"""Tests for synthetic EEG generator, band-power shifts, and EEGSource."""

import csv
import math
from pathlib import Path
import pytest

from bridge.eeg_source import AmplifierSource, ReplaySource, SyntheticSource
from bridge.synthetic import DEFAULT_CONFIG, SyntheticEEGGenerator


def _band_power_goertzel(signal: list[float], sample_rate_hz: int, target_hz: float) -> float:
    """Compute single-frequency DFT power (mean squared magnitude) at target_hz."""
    n = len(signal)
    if n == 0:
        return 0.0
    cos_sum = 0.0
    sin_sum = 0.0
    two_pi_f_dt = 2.0 * math.pi * target_hz / float(sample_rate_hz)
    for k, x in enumerate(signal):
        angle = two_pi_f_dt * k
        cos_sum += x * math.cos(angle)
        sin_sum += x * math.sin(angle)
    return (cos_sum * cos_sum + sin_sum * sin_sum) / (n * n)


def _short_phase_config(duration_s: float = 4.0, rate_hz: int = 250) -> dict:
    phases = []
    for p in DEFAULT_CONFIG["phases"]:
        p_copy = dict(p)
        p_copy["duration_s"] = duration_s
        phases.append(p_copy)
    return {
        "sample_rate_hz": rate_hz,
        "blink_rate_per_min": 0.0,  # isolate oscillatory bands cleanly
        "phases": phases,
    }


def test_synthetic_sample_count_and_rate() -> None:
    rate_hz = 250
    phase_dur_s = 2.0
    cfg = _short_phase_config(duration_s=phase_dur_s, rate_hz=rate_hz)
    gen = SyntheticEEGGenerator(config=cfg)

    samples = gen.generate_all()
    expected_count = int(round(4 * phase_dur_s * rate_hz))
    assert len(samples) == expected_count
    assert gen.channel_count == 6
    assert gen.channel_names[-2:] == ["O1", "O2"]

    # Verify timestamps match requested sample rate
    dt = samples[1][0] - samples[0][0]
    assert dt == pytest.approx(1.0 / rate_hz, rel=1e-6)
    assert samples[-1][0] == pytest.approx((expected_count - 1) / rate_hz, rel=1e-6)


def test_band_powers_move_in_expected_directions() -> None:
    rate_hz = 250
    phase_dur_s = 5.0
    cfg = _short_phase_config(duration_s=phase_dur_s, rate_hz=rate_hz)
    gen = SyntheticEEGGenerator(config=cfg)
    samples = gen.generate_all()

    n_per_phase = int(round(phase_dur_s * rate_hz))
    phase_slices = {
        "baseline": samples[0:n_per_phase],
        "eyes_closed": samples[n_per_phase : 2 * n_per_phase],
        "workload": samples[2 * n_per_phase : 3 * n_per_phase],
        "drowsy": samples[3 * n_per_phase : 4 * n_per_phase],
    }

    def ch_series(phase_name: str, ch_idx: int) -> list[float]:
        return [row[1][ch_idx] for row in phase_slices[phase_name]]

    # 1. Alpha (10 Hz) higher in eyes_closed than baseline (check Pz = index 3)
    alpha_base_pz = _band_power_goertzel(ch_series("baseline", 3), rate_hz, 10.0)
    alpha_closed_pz = _band_power_goertzel(ch_series("eyes_closed", 3), rate_hz, 10.0)
    assert alpha_closed_pz > alpha_base_pz * 3.0

    # 2. Theta (6 Hz) at Fz (index 2) higher in workload than baseline
    theta_base_fz = _band_power_goertzel(ch_series("baseline", 2), rate_hz, 6.0)
    theta_work_fz = _band_power_goertzel(ch_series("workload", 2), rate_hz, 6.0)
    assert theta_work_fz > theta_base_fz * 3.0

    # 3. Alpha (10 Hz) at Pz (index 3) lower in workload than baseline
    alpha_work_pz = _band_power_goertzel(ch_series("workload", 3), rate_hz, 10.0)
    assert alpha_work_pz < alpha_base_pz * 0.5

    # 4. Drowsy: theta (6 Hz) and alpha (10 Hz) up, beta (20 Hz) down vs baseline (at Fz)
    theta_drowsy_fz = _band_power_goertzel(ch_series("drowsy", 2), rate_hz, 6.0)
    beta_base_fz = _band_power_goertzel(ch_series("baseline", 2), rate_hz, 20.0)
    beta_drowsy_fz = _band_power_goertzel(ch_series("drowsy", 2), rate_hz, 20.0)
    assert theta_drowsy_fz > theta_base_fz * 3.0
    assert beta_drowsy_fz < beta_base_fz * 0.5


def test_replay_source_and_amplifier_placeholder(tmp_path: Path) -> None:
    csv_file = tmp_path / "sample.csv"
    with csv_file.open("w", newline="", encoding="utf-8") as fh:
        writer = csv.writer(fh)
        writer.writerow(["timestamp_s", "Fp1", "Fp2", "Fz", "Pz"])
        writer.writerow([0.000, 1.0, 2.0, 3.0, 4.0])
        writer.writerow([0.004, 1.5, 2.5, 3.5, 4.5])

    replay = ReplaySource(csv_file)
    rows = list(replay.iter_samples())
    assert len(rows) == 2
    assert rows[0][1] == [1.0, 2.0, 3.0, 4.0]
    assert rows[1][0] == pytest.approx(0.004)

    synth = SyntheticSource(config=_short_phase_config(duration_s=0.5, rate_hz=100), sample_rate_hz=100)
    assert len(list(synth.iter_samples())) == 200

    with pytest.raises(NotImplementedError):
        AmplifierSource()


def test_occipital_channels_carry_strongest_alpha() -> None:
    """O1/O2 (indices 4, 5) must show the posterior dominant rhythm: alpha above Pz, and
    a clear eyes-closed increase and workload decrease."""
    rate_hz = 250
    phase_dur_s = 5.0
    cfg = _short_phase_config(duration_s=phase_dur_s, rate_hz=rate_hz)
    gen = SyntheticEEGGenerator(config=cfg)
    assert gen.channel_names == ["Fp1", "Fp2", "Fz", "Pz", "O1", "O2"]
    samples = gen.generate_all()
    n = int(round(phase_dur_s * rate_hz))

    def alpha(phase_idx: int, ch_idx: int) -> float:
        series = [row[1][ch_idx] for row in samples[phase_idx * n : (phase_idx + 1) * n]]
        return _band_power_goertzel(series, rate_hz, 10.0)

    for occ in (4, 5):
        assert alpha(0, occ) > alpha(0, 3) * 1.5          # baseline: occipital alpha > Pz
        assert alpha(1, occ) > alpha(0, occ) * 3.0        # eyes closed: strong rise
        assert alpha(2, occ) < alpha(0, occ) * 0.5        # workload: suppression


def test_four_channel_stream_still_supported() -> None:
    gen = SyntheticEEGGenerator(config=_short_phase_config(1.0, 100), channel_count=4)
    assert gen.channel_names == ["Fp1", "Fp2", "Fz", "Pz"]
    assert len(gen.generate_all()[0][1]) == 4

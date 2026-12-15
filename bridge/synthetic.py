"""Configurable synthetic 6-channel scalp EEG scenario generator (Fp1, Fp2, Fz, Pz, O1, O2)."""

from __future__ import annotations

from copy import deepcopy
import math
import random
from typing import Any, Iterator

DEFAULT_CONFIG: dict[str, Any] = {
    "sample_rate_hz": 250,
    "channel_names": ["Fp1", "Fp2", "Fz", "Pz", "O1", "O2"],
    "theta_hz": 6.0,
    "alpha_hz": 10.0,
    "beta_hz": 20.0,
    "mains_hz": 50.0,
    "mains_amplitude_uv": 2.5,
    "noise_std_uv": 3.0,
    "blink_rate_per_min": 15.0,
    "blink_amplitude_uv": 150.0,
    "blink_channel_weights": {
        "Fp1": 1.0,
        "Fp2": 1.0,
        "Fz": 0.15,
        "Pz": 0.0,
        "O1": 0.0,
        "O2": 0.0,
    },
    # Posterior dominant rhythm is strongest over the occipital cortex (O1/O2).
    "alpha_gain": {"O1": 1.5, "O2": 1.5},
    "seed": 42,
    "loop": False,
    "phases": [
        {
            "name": "baseline",
            "duration_s": 60.0,
            "theta_uv": 5.0,
            "alpha_uv": 12.0,
            "beta_uv": 10.0,
            "blink_duration_s": 0.25,
        },
        {
            "name": "eyes_closed",
            "duration_s": 30.0,
            "theta_uv": 5.0,
            "alpha_uv": 35.0,
            "beta_uv": 8.0,
            "blink_duration_s": 0.25,
        },
        {
            "name": "workload",
            "duration_s": 60.0,
            "theta_uv": {"Fp1": 6.0, "Fp2": 6.0, "Fz": 24.0, "Pz": 5.0, "O1": 5.0, "O2": 5.0},
            "alpha_uv": {"Fp1": 8.0, "Fp2": 8.0, "Fz": 8.0, "Pz": 4.0, "O1": 3.0, "O2": 3.0},
            "beta_uv": 16.0,
            "blink_duration_s": 0.25,
        },
        {
            "name": "drowsy",
            "duration_s": 60.0,
            "theta_uv": 24.0,
            "alpha_uv": 28.0,
            "beta_uv": 3.0,
            "blink_duration_s": 1.10,
        },
    ],
}


def merge_config(overrides: dict[str, Any] | None) -> dict[str, Any]:
    """Deep-merge user overrides onto DEFAULT_CONFIG."""
    cfg = deepcopy(DEFAULT_CONFIG)
    if not overrides:
        return cfg
    for key, val in overrides.items():
        if isinstance(val, dict) and isinstance(cfg.get(key), dict):
            cfg[key].update(val)
        else:
            cfg[key] = deepcopy(val)
    return cfg


def _channel_amp(spec: float | dict[str, float], ch_name: str, default: float = 0.0) -> float:
    if isinstance(spec, dict):
        return float(spec.get(ch_name, default))
    return float(spec)


class SyntheticEEGGenerator:
    """Generates realistic synthetic scalp EEG (in uV) across alertness phases."""

    def __init__(self, config: dict[str, Any] | None = None, channel_count: int | None = None) -> None:
        self.config = merge_config(config)
        self.sample_rate_hz = int(self.config["sample_rate_hz"])
        if self.sample_rate_hz <= 0:
            raise ValueError("sample_rate_hz must be positive")

        base_names = list(self.config["channel_names"])
        if channel_count is not None:
            if channel_count <= 0:
                raise ValueError("channel_count must be positive")
            if channel_count <= len(base_names):
                self.channel_names = base_names[:channel_count]
            else:
                self.channel_names = base_names + [
                    f"CH{i + 1}" for i in range(len(base_names), channel_count)
                ]
        else:
            self.channel_names = base_names

        self.channel_count = len(self.channel_names)
        self.phases = list(self.config["phases"])
        if not self.phases:
            raise ValueError("config['phases'] must not be empty")

        self._phase_bounds: list[tuple[float, float, dict[str, Any]]] = []
        cursor = 0.0
        for phase in self.phases:
            dur = float(phase["duration_s"])
            if dur <= 0:
                raise ValueError(f"Phase {phase.get('name')} duration_s must be > 0")
            self._phase_bounds.append((cursor, cursor + dur, phase))
            cursor += dur
        self.total_duration_s = cursor

        self._rng = random.Random(self.config.get("seed"))
        # Small per-channel phase offsets so channels are not identical copies
        self._ch_phase_offsets = [
            self._rng.uniform(0.0, 2.0 * math.pi) for _ in range(self.channel_count)
        ]

        # Pre-generate blink center times and durations across one full scenario cycle
        self._blinks = self._build_blink_schedule()

    def _build_blink_schedule(self) -> list[tuple[float, float]]:
        rate_per_min = float(self.config["blink_rate_per_min"])
        if rate_per_min <= 0.0:
            return []
        mean_interval = 60.0 / rate_per_min
        blinks: list[tuple[float, float]] = []
        t = mean_interval * 0.5
        while t < self.total_duration_s:
            phase = self._phase_dict_at(t)
            dur = float(phase.get("blink_duration_s", 0.25))
            blinks.append((t, dur))
            jitter = self._rng.uniform(-0.25 * mean_interval, 0.25 * mean_interval)
            t += max(0.8, mean_interval + jitter)
        return blinks

    def _phase_dict_at(self, t_s: float) -> dict[str, Any]:
        t_mod = t_s % self.total_duration_s if self.config.get("loop") else t_s
        for start, end, phase in self._phase_bounds:
            if start <= t_mod < end:
                return phase
        return self._phase_bounds[-1][2]

    def phase_at(self, t_s: float) -> str:
        return str(self._phase_dict_at(t_s)["name"])

    def _blink_deflection(self, t_mod_s: float) -> float:
        amp = float(self.config["blink_amplitude_uv"])
        total = 0.0
        for center, dur in self._blinks:
            half = 0.5 * dur
            if center - half <= t_mod_s <= center + half:
                u = (t_mod_s - (center - half)) / dur
                total += amp * 0.5 * (1.0 - math.cos(2.0 * math.pi * u))
        return total

    def generate_sample(self, sample_index: int) -> tuple[float, list[float]]:
        """Generate (timestamp_s, channel_values_uv) for a given sample index."""
        t_s = sample_index / float(self.sample_rate_hz)
        t_mod = t_s % self.total_duration_s if self.config.get("loop") else t_s
        phase = self._phase_dict_at(t_s)

        theta_hz = float(self.config["theta_hz"])
        alpha_hz = float(self.config["alpha_hz"])
        beta_hz = float(self.config["beta_hz"])
        mains_hz = float(self.config["mains_hz"])
        mains_amp = float(self.config["mains_amplitude_uv"])
        noise_std = float(self.config["noise_std_uv"])
        blink_weights = self.config["blink_channel_weights"]
        alpha_gain = self.config.get("alpha_gain", {})

        blink_val = self._blink_deflection(t_mod)
        mains_val = mains_amp * math.sin(2.0 * math.pi * mains_hz * t_s)

        values: list[float] = []
        for ch_idx, ch_name in enumerate(self.channel_names):
            phi = self._ch_phase_offsets[ch_idx]
            theta_amp = _channel_amp(phase["theta_uv"], ch_name)
            alpha_amp = _channel_amp(phase["alpha_uv"], ch_name) * float(alpha_gain.get(ch_name, 1.0))
            beta_amp = _channel_amp(phase["beta_uv"], ch_name)

            theta_sig = theta_amp * math.sin(2.0 * math.pi * theta_hz * t_s + phi)
            alpha_sig = alpha_amp * math.sin(2.0 * math.pi * alpha_hz * t_s + 0.7 * phi)
            beta_sig = beta_amp * math.sin(2.0 * math.pi * beta_hz * t_s + 1.3 * phi)
            blink_sig = float(blink_weights.get(ch_name, 0.0)) * blink_val
            noise = self._rng.gauss(0.0, noise_std) if noise_std > 0.0 else 0.0

            values.append(theta_sig + alpha_sig + beta_sig + blink_sig + mains_val + noise)

        return t_s, values

    def iter_samples(self) -> Iterator[tuple[float, list[float]]]:
        """Yield (timestamp_s, channel_values_uv) for the scenario (or forever if loop=True)."""
        loop = bool(self.config.get("loop"))
        total_samples = int(round(self.total_duration_s * self.sample_rate_hz))
        idx = 0
        while loop or idx < total_samples:
            yield self.generate_sample(idx)
            idx += 1

    def generate_all(self) -> list[tuple[float, list[float]]]:
        """Materialize one full scenario pass."""
        total_samples = int(round(self.total_duration_s * self.sample_rate_hz))
        return [self.generate_sample(i) for i in range(total_samples)]

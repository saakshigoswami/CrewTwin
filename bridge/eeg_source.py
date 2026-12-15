"""EEG source abstraction and implementations (synthetic, replay, amplifier)."""

from __future__ import annotations

from abc import ABC, abstractmethod
import csv
from pathlib import Path
from typing import Any, Iterator

from .packet import DEFAULT_CHANNELS, DEFAULT_SAMPLE_RATE_HZ
from .synthetic import SyntheticEEGGenerator


class EEGSource(ABC):
    """Abstract interface for a multi-channel EEG sample stream."""

    @property
    @abstractmethod
    def sample_rate_hz(self) -> int:
        raise NotImplementedError

    @property
    @abstractmethod
    def channel_count(self) -> int:
        raise NotImplementedError

    @property
    @abstractmethod
    def channel_names(self) -> list[str]:
        raise NotImplementedError

    @abstractmethod
    def iter_samples(self) -> Iterator[tuple[float, list[float]]]:
        """Yield (timestamp_s, [ch0, ch1, ...]) in microvolts."""
        raise NotImplementedError


class SyntheticSource(EEGSource):
    """EEG source backed by SyntheticEEGGenerator."""

    def __init__(
        self,
        sample_rate_hz: int = DEFAULT_SAMPLE_RATE_HZ,
        channel_count: int = len(DEFAULT_CHANNELS),
        config: dict[str, Any] | None = None,
        loop: bool = False,
    ) -> None:
        overrides = dict(config) if config else {}
        overrides["sample_rate_hz"] = int(sample_rate_hz)
        overrides["loop"] = bool(loop)
        self._gen = SyntheticEEGGenerator(config=overrides, channel_count=channel_count)

    @property
    def sample_rate_hz(self) -> int:
        return self._gen.sample_rate_hz

    @property
    def channel_count(self) -> int:
        return self._gen.channel_count

    @property
    def channel_names(self) -> list[str]:
        return list(self._gen.channel_names)

    def iter_samples(self) -> Iterator[tuple[float, list[float]]]:
        return self._gen.iter_samples()


class ReplaySource(EEGSource):
    """EEG source that replays samples from a CSV file (timestamp_s, Fp1, Fp2, Fz, Pz[, O1, O2])."""

    def __init__(
        self,
        csv_path: str | Path,
        sample_rate_hz: int = DEFAULT_SAMPLE_RATE_HZ,
        channel_count: int = len(DEFAULT_CHANNELS),
        loop: bool = False,
    ) -> None:
        self.csv_path = Path(csv_path)
        if not self.csv_path.is_file():
            raise FileNotFoundError(f"Replay CSV not found: {self.csv_path}")

        self._sample_rate_hz = int(sample_rate_hz)
        self._loop = bool(loop)
        self._rows: list[tuple[float, list[float]]] = []

        with self.csv_path.open("r", newline="", encoding="utf-8") as fh:
            reader = csv.DictReader(fh)
            if reader.fieldnames is None:
                raise ValueError(f"Replay CSV has no header row: {self.csv_path}")

            field_map = {name.strip(): name for name in reader.fieldnames}
            if "timestamp_s" not in field_map:
                raise ValueError(
                    f"Replay CSV must contain 'timestamp_s' column; found {reader.fieldnames}"
                )

            available_channels = [
                col.strip() for col in reader.fieldnames if col.strip() != "timestamp_s"
            ]
            if not available_channels:
                raise ValueError(f"Replay CSV has no channel columns: {self.csv_path}")
            if len(available_channels) < channel_count:
                # Legacy 4-channel recordings (no O1/O2) still replay; the receiver's
                # channel_count in config/crewtwin.conf must then be set to match.
                print(
                    f"[replay] note: CSV has {len(available_channels)} channels "
                    f"(requested {channel_count}); streaming {len(available_channels)}. "
                    f"Set channel_count={len(available_channels)} in config/crewtwin.conf.",
                    flush=True,
                )
            self._channel_names = available_channels[:channel_count]

            for row in reader:
                t_s = float(row[field_map["timestamp_s"]])
                vals = [float(row[field_map[ch]]) for ch in self._channel_names]
                self._rows.append((t_s, vals))

        if not self._rows:
            raise ValueError(f"Replay CSV contains no sample rows: {self.csv_path}")

        # Infer sample rate from timestamps if multiple rows exist and caller used default
        if len(self._rows) >= 2:
            dt = self._rows[1][0] - self._rows[0][0]
            if dt > 0 and sample_rate_hz == DEFAULT_SAMPLE_RATE_HZ:
                inferred = round(1.0 / dt)
                if inferred > 0:
                    self._sample_rate_hz = inferred

    @property
    def sample_rate_hz(self) -> int:
        return self._sample_rate_hz

    @property
    def channel_count(self) -> int:
        return len(self._channel_names)

    @property
    def channel_names(self) -> list[str]:
        return list(self._channel_names)

    def iter_samples(self) -> Iterator[tuple[float, list[float]]]:
        t0 = self._rows[0][0]
        cycle_offset = 0.0
        dt_step = 1.0 / float(self._sample_rate_hz)
        while True:
            for t_s, vals in self._rows:
                yield (t_s - t0) + cycle_offset, list(vals)
            if not self._loop:
                break
            cycle_offset += (self._rows[-1][0] - t0) + dt_step


class AmplifierSource(EEGSource):
    """Placeholder for live EEG amplifier integration."""

    def __init__(
        self,
        sample_rate_hz: int = DEFAULT_SAMPLE_RATE_HZ,
        channel_count: int = len(DEFAULT_CHANNELS),
    ) -> None:
        raise NotImplementedError(
            "AmplifierSource is not implemented yet. "
            "Implement this class with your EEG amplifier's SDK/serial/LSL/BLE connection "
            "once the hardware interface is known."
        )

    @property
    def sample_rate_hz(self) -> int:  # pragma: no cover
        raise NotImplementedError

    @property
    def channel_count(self) -> int:  # pragma: no cover
        raise NotImplementedError

    @property
    def channel_names(self) -> list[str]:  # pragma: no cover
        raise NotImplementedError

    def iter_samples(self) -> Iterator[tuple[float, list[float]]]:  # pragma: no cover
        raise NotImplementedError


def create_source(
    source_name: str,
    sample_rate_hz: int = DEFAULT_SAMPLE_RATE_HZ,
    channel_count: int = len(DEFAULT_CHANNELS),
    csv_path: str | None = None,
    loop: bool = False,
) -> EEGSource:
    """Factory for EEGSource by CLI name ('synthetic', 'replay', 'amp')."""
    name = source_name.lower().strip()
    if name == "synthetic":
        return SyntheticSource(
            sample_rate_hz=sample_rate_hz,
            channel_count=channel_count,
            loop=loop,
        )
    if name == "replay":
        if not csv_path:
            raise ValueError("--csv is required when --source replay is selected")
        return ReplaySource(
            csv_path=csv_path,
            sample_rate_hz=sample_rate_hz,
            channel_count=channel_count,
            loop=loop,
        )
    if name in ("amp", "amplifier"):
        return AmplifierSource(
            sample_rate_hz=sample_rate_hz,
            channel_count=channel_count,
        )
    raise ValueError(f"Unknown source '{source_name}'. Choose synthetic, replay, or amp.")

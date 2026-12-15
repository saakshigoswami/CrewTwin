"""Load-your-own-data support for the CrewTwin HUD: EDF/CSV ingestion and a background UDP streamer.

The QNX pipeline expects a 6-channel stream in the order Fp1, Fp2, Fz, Pz, O1, O2. A recording that
uses a different montage can be mapped with a montage spec such as

    "FP1,FP2,F3+F4,P3+P4,O1,O2"

where ``A+B`` means "average of channels A and B" (an approximation when the exact site was not
recorded, e.g. Fz ~ mean(F3, F4)).
"""

from __future__ import annotations

import csv
import importlib.util
from pathlib import Path
import socket
import tempfile
import threading
import time

from .eeg_source import ReplaySource
from .packet import DEFAULT_CHANNELS, encode_packet

DEFAULT_MONTAGE = ",".join(DEFAULT_CHANNELS)
MAX_UPLOAD_BYTES = 120 * 1024 * 1024


def parse_montage(spec: str, expected: int = len(DEFAULT_CHANNELS)) -> list[list[str]]:
    """Parse "Fp1,Fp2,F3+F4,..." into groups of source channel names."""
    groups = [[p.strip() for p in item.split("+") if p.strip()] for item in spec.split(",")]
    groups = [g for g in groups if g]
    if len(groups) != expected:
        raise ValueError(
            f"Montage needs exactly {expected} entries ({', '.join(DEFAULT_CHANNELS)}), got {len(groups)}"
        )
    return groups


def _load_edf_module():
    path = Path(__file__).resolve().parent.parent / "tools" / "edf_to_csv.py"
    spec = importlib.util.spec_from_file_location("crewtwin_edf_to_csv", path)
    if spec is None or spec.loader is None:  # pragma: no cover
        raise RuntimeError("tools/edf_to_csv.py not found")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def edf_to_csv_montage(edf_path: Path, spec: str, out_csv: Path, rate_hz: int = 250) -> None:
    """Convert an EDF/EDF+ file to a 6-channel CrewTwin CSV using a montage spec."""
    groups = parse_montage(spec)
    union: list[str] = []
    for g in groups:
        for ch in g:
            if ch not in union:
                union.append(ch)
    with tempfile.TemporaryDirectory() as tmp:
        raw_csv = Path(tmp) / "raw.csv"
        _load_edf_module().convert_edf_to_csv(edf_path, raw_csv, union, target_rate_hz=rate_hz)
        col = {ch: i + 1 for i, ch in enumerate(union)}  # column 0 is timestamp
        with raw_csv.open("r", newline="", encoding="utf-8") as fin, out_csv.open(
            "w", newline="", encoding="utf-8"
        ) as fout:
            reader, writer = csv.reader(fin), csv.writer(fout)
            next(reader)
            writer.writerow(["timestamp_s", *DEFAULT_CHANNELS])
            for row in reader:
                writer.writerow(
                    [row[0], *(f"{sum(float(row[col[c]]) for c in g) / len(g):.4f}" for g in groups)]
                )


def validate_csv(path: Path) -> dict:
    """Check a CrewTwin-format CSV (timestamp_s + 6 channels) and return basic facts."""
    with path.open("r", newline="", encoding="utf-8") as fh:
        reader = csv.reader(fh)
        header = [h.strip() for h in next(reader, [])]
        if not header or header[0] != "timestamp_s":
            raise ValueError("CSV must start with a 'timestamp_s' column")
        channels = header[1:]
        if len(channels) != len(DEFAULT_CHANNELS):
            raise ValueError(
                f"CSV has {len(channels)} channels; CrewTwin needs 6 in this order: "
                f"{', '.join(DEFAULT_CHANNELS)}"
            )
        first = second = last = None
        n = 0
        for row in reader:
            if not row:
                continue
            t = float(row[0])
            first = t if first is None else first
            second = t if second is None and n == 1 else second
            last = t
            n += 1
    if n < 500:
        raise ValueError("Recording is too short (need at least a few seconds of data)")
    rate = round((n - 1) / (last - first)) if last and first is not None and last > first else 250
    return {"channels": channels, "samples": n, "seconds": round(n / max(rate, 1), 1), "rate_hz": rate}


class StreamSession:
    """Streams a CSV recording to the QNX acq stage over UDP in a background thread."""

    def __init__(self) -> None:
        self._thread: threading.Thread | None = None
        self._stop = threading.Event()
        self._lock = threading.Lock()
        self._info: dict = {"state": "idle"}

    def status(self) -> dict:
        with self._lock:
            return dict(self._info)

    def start(self, csv_path: Path, host: str, port: int, loop: bool, name: str, facts: dict) -> None:
        self.stop()
        self._stop = threading.Event()
        with self._lock:
            self._info = {"state": "streaming", "name": name, "host": host, "port": port, "loop": loop,
                          "sent_s": 0.0, "total_s": facts["seconds"], "rate_hz": facts["rate_hz"]}
        self._thread = threading.Thread(
            target=self._run, args=(csv_path, host, port, loop, self._stop), daemon=True
        )
        self._thread.start()

    def stop(self) -> None:
        self._stop.set()
        t = self._thread
        if t is not None and t.is_alive():
            t.join(timeout=2.0)
        with self._lock:
            if self._info.get("state") == "streaming":
                self._info = {"state": "idle"}

    def _run(self, csv_path: Path, host: str, port: int, loop: bool, stop: threading.Event) -> None:
        spp = 25
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            source = ReplaySource(csv_path, loop=loop)
            rate = source.sample_rate_hz
            dur = spp / float(rate)
            start = time.perf_counter()
            base_us = time.time_ns() // 1000
            seq, chunk, first_t = 0, [], 0.0
            for t_s, sample in source.iter_samples():
                if stop.is_set():
                    break
                if not chunk:
                    first_t = t_s
                chunk.append(sample)
                if len(chunk) == spp:
                    wait = start + (seq + 1) * dur - time.perf_counter()
                    if wait > 0:
                        stop.wait(wait)
                    sock.sendto(
                        encode_packet(sequence=seq, timestamp_us=base_us + int(first_t * 1e6),
                                      samples=chunk, sample_rate_hz=rate),
                        (host, int(port)),
                    )
                    seq += 1
                    chunk = []
                    if seq % 10 == 0:
                        with self._lock:
                            if self._info.get("state") == "streaming":
                                self._info["sent_s"] = round(seq * dur, 1)
            with self._lock:
                if not stop.is_set():
                    self._info = {"state": "finished", "name": self._info.get("name", ""),
                                  "total_s": self._info.get("total_s", 0)}
        except Exception as exc:  # report to the UI instead of dying silently
            with self._lock:
                self._info = {"state": "error", "message": str(exc)}
        finally:
            sock.close()

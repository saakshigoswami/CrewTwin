"""CrewTwin vitals channel: encode/decode, sources, and a UDP sender CLI.

Vitals are the non-EEG physiological and environment signals (HR, SpO2, respiration,
temperature, G-load, cabin gas, ...). They are sent as one small JSON object per
datagram (default UDP port 5007, ~1 Hz) straight to the HUD server, which marks the
matching tiles LIVE as long as fresh values keep arriving. See docs/VITALS_FORMAT.md.

    py -m bridge.vitals --source synthetic --profile pilot --host 127.0.0.1 --port 5007
    py -m bridge.vitals --source replay --csv my_vitals.csv --host 127.0.0.1
"""

from __future__ import annotations

import argparse
import csv
import json
import math
from pathlib import Path
import socket
import sys
import time
from typing import Iterator

# field -> (min, max, unit). Values outside [min, max] or non-finite are rejected.
VITALS_FIELDS: dict[str, tuple[float, float, str]] = {
    "hr": (20, 250, "bpm"),
    "hrv": (1, 300, "ms"),
    "spo2": (50, 100, "%"),
    "rr": (2, 60, "br/min"),
    "sys": (50, 260, "mmHg"),
    "dia": (30, 160, "mmHg"),
    "core": (30, 43, "degC"),
    "skin": (20, 42, "degC"),
    "eda": (0, 60, "uS"),
    "hydr": (30, 100, "%"),
    "gz": (-5, 15, "G"),
    "cab_alt": (-1000, 60000, "ft"),
    "pvt": (100, 2000, "ms"),
    "sdr": (0, 100, "%"),
    "co2": (0, 30, "mmHg"),
    "ppo2": (5, 50, "kPa"),
    "rad": (0, 1000, "uSv/h"),
    "debt": (0, 48, "h"),
    "circ": (0, 24, "h"),
}
PILOT_FIELDS = ("gz", "cab_alt", "pvt", "sdr")
ASTRO_FIELDS = ("co2", "ppo2", "rad", "debt", "circ")
COMMON_FIELDS = ("hr", "hrv", "spo2", "rr", "sys", "dia", "core", "skin", "eda", "hydr")


def sanitize(values: dict) -> dict[str, float]:
    """Keep only known, finite, in-range numeric fields."""
    out: dict[str, float] = {}
    for key, raw in values.items():
        spec = VITALS_FIELDS.get(key)
        if spec is None or isinstance(raw, bool):
            continue
        try:
            v = float(raw)
        except (TypeError, ValueError):
            continue
        if math.isfinite(v) and spec[0] <= v <= spec[1]:
            out[key] = v
    return out


def encode_vitals(values: dict, t_s: float) -> bytes:
    msg = {"type": "vitals", "t": round(float(t_s), 3)}
    msg.update({k: round(v, 3) for k, v in sanitize(values).items()})
    return json.dumps(msg, separators=(",", ":")).encode("utf-8")


def decode_vitals(data: bytes) -> dict:
    obj = json.loads(data.decode("utf-8"))
    if not isinstance(obj, dict) or obj.get("type") != "vitals":
        raise ValueError("not a vitals message")
    t = obj.get("t", 0.0)
    out: dict = {"type": "vitals", "t": float(t) if isinstance(t, (int, float)) else 0.0}
    out.update(sanitize(obj))
    return out


# ---------------------------------------------------------------------------
# Sources
# ---------------------------------------------------------------------------

# Phase profile aligned with bridge/synthetic.py (60/30/60/60 s) so vitals track the EEG story.
_PHASES = [
    ("baseline", 60, dict(hr=72, hrv=52, rr=14, spo2=98.4, sys=118, dia=76, core=36.9, skin=33.4, eda=3.2, pvt=250)),
    ("eyes_closed", 30, dict(hr=68, hrv=58, rr=13, spo2=98.3, sys=116, dia=74, core=36.8, skin=33.6, eda=2.6, pvt=260)),
    ("workload", 60, dict(hr=95, hrv=24, rr=19, spo2=98.2, sys=136, dia=88, core=37.2, skin=32.4, eda=9.0, pvt=320)),
    ("drowsy", 60, dict(hr=58, hrv=66, rr=11, spo2=97.1, sys=108, dia=68, core=36.55, skin=34.0, eda=1.7, pvt=380)),
]


class SyntheticVitals:
    """Deterministic-ish synthetic vitals following the EEG scenario phases."""

    def __init__(self, profile: str = "pilot", seed: int = 7) -> None:
        if profile not in ("pilot", "astro"):
            raise ValueError("profile must be 'pilot' or 'astro'")
        self.profile = profile
        self._rng_state = seed

    def _noise(self) -> float:
        # tiny LCG so tests are reproducible without importing random
        self._rng_state = (1103515245 * self._rng_state + 12345) & 0x7FFFFFFF
        return (self._rng_state / 0x7FFFFFFF) - 0.5

    def sample(self, t_s: float) -> dict[str, float]:
        cycle = sum(p[1] for p in _PHASES)
        tc = t_s % cycle
        acc, base = 0.0, _PHASES[0][2]
        for _, dur, vals in _PHASES:
            if tc < acc + dur:
                base = vals
                break
            acc += dur
        rel = {"core": 0.0015, "skin": 0.004, "spo2": 0.002, "sys": 0.02, "dia": 0.02}  # relative noise; default 4 %
        v = {k: x + self._noise() * (rel.get(k, 0.04) * abs(x)) for k, x in base.items()}
        v["hydr"] = max(60.0, 93.0 - t_s / 160.0)
        if self.profile == "pilot":
            cyc = (t_s % 40.0) / 40.0
            gz = 1.0 + (4.2 * math.sin((cyc - 0.72) / 0.14 * math.pi) if 0.72 < cyc < 0.86 else 0.0)
            v["gz"] = gz
            v["hr"] += (gz - 1.0) * 7.0
            v["spo2"] -= (gz - 1.0) * 0.35
            v["cab_alt"] = 7800.0 + 650.0 * math.sin(t_s / 60.0)
            v["sdr"] = 7.0 + (6.0 if base is _PHASES[2][2] else 0.0) + (20.0 if gz > 2.5 else 0.0)
        else:
            v.pop("pvt", None)  # reaction-time proxy is a pilot-profile field
            v["co2"] = 2.6 + 0.9 * math.sin(t_s / 90.0) + max(0.0, math.sin(t_s / 170.0)) * 1.1
            v["ppo2"] = 21.1 + 0.25 * math.sin(t_s / 75.0)
            v["rad"] = 0.6 + 2.0 * max(0.0, math.sin(t_s / 55.0)) ** 8
            v["debt"] = 1.2 + t_s / 900.0
            v["circ"] = 0.7 + t_s / 3000.0
        return sanitize(v)

    def iter_samples(self, rate_hz: float = 1.0) -> Iterator[tuple[float, dict[str, float]]]:
        t = 0.0
        while True:
            yield t, self.sample(t)
            t += 1.0 / rate_hz


class ReplayVitals:
    """Replay a CSV with columns: timestamp_s plus any VITALS_FIELDS names."""

    def __init__(self, csv_path: str | Path, loop: bool = False) -> None:
        self.rows: list[tuple[float, dict[str, float]]] = []
        self.loop = loop
        with Path(csv_path).open("r", newline="", encoding="utf-8") as fh:
            reader = csv.DictReader(fh)
            if not reader.fieldnames or "timestamp_s" not in reader.fieldnames:
                raise ValueError("vitals CSV needs a 'timestamp_s' column")
            known = [c for c in reader.fieldnames if c in VITALS_FIELDS]
            if not known:
                raise ValueError(f"vitals CSV has no known columns; expected some of {sorted(VITALS_FIELDS)}")
            for row in reader:
                vals = {c: row[c] for c in known if row.get(c, "") != ""}
                self.rows.append((float(row["timestamp_s"]), sanitize(vals)))
        if not self.rows:
            raise ValueError("vitals CSV has no rows")

    def iter_samples(self, rate_hz: float = 1.0) -> Iterator[tuple[float, dict[str, float]]]:
        t0 = self.rows[0][0]
        span = self.rows[-1][0] - t0 + 1.0
        offset = 0.0
        while True:
            for t, vals in self.rows:
                yield (t - t0) + offset, vals
            if not self.loop:
                return
            offset += span


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(description="Send CrewTwin vitals to the HUD server over UDP (JSON).")
    ap.add_argument("--source", choices=["synthetic", "replay"], default="synthetic")
    ap.add_argument("--csv", help="vitals CSV for --source replay")
    ap.add_argument("--profile", choices=["pilot", "astro"], default="pilot")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=5007)
    ap.add_argument("--rate", type=float, default=1.0, help="messages per second")
    ap.add_argument("--loop", action="store_true", help="loop replay source")
    ap.add_argument("--duration", type=float, default=0.0, help="stop after N seconds (0 = forever)")
    args = ap.parse_args(argv)

    if args.source == "replay":
        if not args.csv:
            ap.error("--csv is required for --source replay")
        src = ReplayVitals(args.csv, loop=args.loop)
    else:
        src = SyntheticVitals(profile=args.profile)

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    start = time.monotonic()
    sent = 0
    print(f"[vitals] {args.source} -> udp://{args.host}:{args.port} @ {args.rate:g} Hz", file=sys.stderr)
    try:
        for t, vals in src.iter_samples(args.rate):
            target = start + t if args.source == "replay" else start + sent / args.rate
            delay = target - time.monotonic()
            if delay > 0:
                time.sleep(delay)
            sock.sendto(encode_vitals(vals, t), (args.host, args.port))
            sent += 1
            if args.duration and time.monotonic() - start >= args.duration:
                break
    except KeyboardInterrupt:
        pass
    print(f"[vitals] sent {sent} messages", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

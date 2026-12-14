"""Compute latency and hop-period jitter statistics from CrewTwin flight-recorder CSV."""

from __future__ import annotations

import argparse
import csv
import math
from pathlib import Path


def percentile(sorted_vals: list[float], pct: float) -> float:
    if not sorted_vals:
        return 0.0
    idx = (pct / 100.0) * (len(sorted_vals) - 1)
    lo = int(math.floor(idx))
    hi = int(math.ceil(idx))
    if lo == hi:
        return sorted_vals[lo]
    frac = idx - lo
    return sorted_vals[lo] * (1.0 - frac) + sorted_vals[hi] * frac


def analyze_flight_log(csv_path: Path) -> dict[str, float]:
    latencies_us: list[float] = []
    timestamps_s: list[float] = []

    with csv_path.open("r", newline="", encoding="utf-8") as fh:
        reader = csv.DictReader(fh)
        for row in reader:
            lat = float(row["hop_latency_us"])
            ts = float(row["timestamp_s"])
            latencies_us.append(lat)
            timestamps_s.append(ts)

    if not latencies_us:
        raise ValueError(f"No rows found in {csv_path}")

    lat_sorted = sorted(latencies_us)
    median_us = percentile(lat_sorted, 50.0)
    p99_us = percentile(lat_sorted, 99.0)
    max_us = lat_sorted[-1]

    # Hop-period jitter: standard deviation of inter-hop timestamp deltas
    deltas_ms = [
        (timestamps_s[i] - timestamps_s[i - 1]) * 1000.0
        for i in range(1, len(timestamps_s))
    ]
    jitter_ms = 0.0
    if len(deltas_ms) >= 2:
        mean_dt = sum(deltas_ms) / len(deltas_ms)
        var_dt = sum((d - mean_dt) ** 2 for d in deltas_ms) / (len(deltas_ms) - 1)
        jitter_ms = math.sqrt(var_dt)

    return {
        "count": float(len(latencies_us)),
        "median_us": median_us,
        "p99_us": p99_us,
        "max_us": max_us,
        "jitter_ms": jitter_ms,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze CrewTwin flight-recorder CSV latency.")
    parser.add_argument("csv_path", help="Path to flight-recorder CSV (e.g. crewtwin_flight.csv)")
    args = parser.parse_args()

    stats = analyze_flight_log(Path(args.csv_path))
    print(f"Samples (hops): {int(stats['count'])}")
    print(f"Median hop latency: {stats['median_us']:.1f} us")
    print(f"99th pct hop latency: {stats['p99_us']:.1f} us")
    print(f"Max hop latency: {stats['max_us']:.1f} us")
    print(f"Hop-period jitter (std): {stats['jitter_ms']:.3f} ms")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

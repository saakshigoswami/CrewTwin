"""Convert a standard EDF/EDF+ EEG file into CrewTwin replay CSV (timestamp_s,Fp1,Fp2,Fz,Pz,O1,O2)."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path
import struct
import sys


def _read_ascii_fields(buf: bytes, count: int, width: int) -> list[str]:
    return [
        buf[i * width : (i + 1) * width].decode("ascii", errors="ignore").strip()
        for i in range(count)
    ]


def _unit_scale_to_uv(dim: str) -> float:
    d = dim.strip().lower()
    if d in ("uv", "µv", "microvolt", "microvolts", ""):
        return 1.0
    if d in ("mv", "millivolt", "millivolts"):
        return 1000.0
    if d in ("v", "volt", "volts"):
        return 1_000_000.0
    return 1.0


def _match_channel(labels: list[str], target: str) -> int | None:
    t = target.lower()
    for idx, raw in enumerate(labels):
        norm = raw.lower().replace("eeg ", "").replace("eeg_", "").strip()
        base = norm.split("-")[0].split("_")[0].strip()
        if base == t or norm == t:
            return idx
    for idx, raw in enumerate(labels):
        if t in raw.lower():
            return idx
    return None


def _resample_linear(samples: list[float], src_rate: float, dst_rate: float) -> list[float]:
    if abs(src_rate - dst_rate) < 1e-6 or not samples:
        return samples
    duration_s = len(samples) / src_rate
    out_len = int(round(duration_s * dst_rate))
    if out_len <= 0:
        return []
    out: list[float] = []
    max_idx = len(samples) - 1
    for i in range(out_len):
        pos = (i / dst_rate) * src_rate
        lo = int(pos)
        if lo >= max_idx:
            out.append(samples[max_idx])
        else:
            frac = pos - lo
            out.append(samples[lo] * (1.0 - frac) + samples[lo + 1] * frac)
    return out


def convert_edf_to_csv(
    edf_path: Path,
    csv_path: Path,
    channels: list[str],
    target_rate_hz: int = 250,
    list_only: bool = False,
) -> None:
    with edf_path.open("rb") as fh:
        hdr = fh.read(256)
        if len(hdr) < 256:
            raise ValueError("File too small to be a valid EDF")

        num_records = int(hdr[236:244].decode("ascii").strip())
        record_dur_s = float(hdr[244:252].decode("ascii").strip())
        ns = int(hdr[252:256].decode("ascii").strip())

        sig_hdr = fh.read(ns * 256)
        if len(sig_hdr) < ns * 256:
            raise ValueError("Truncated EDF signal header")

        off = 0
        labels = _read_ascii_fields(sig_hdr[off : off + 16 * ns], ns, 16); off += 16 * ns
        off += 80 * ns  # transducer
        phys_dims = _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8); off += 8 * ns
        phys_mins = [float(x) for x in _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8)]; off += 8 * ns
        phys_maxs = [float(x) for x in _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8)]; off += 8 * ns
        dig_mins = [float(x) for x in _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8)]; off += 8 * ns
        dig_maxs = [float(x) for x in _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8)]; off += 8 * ns
        off += 80 * ns  # prefiltering
        spr_list = [int(x) for x in _read_ascii_fields(sig_hdr[off : off + 8 * ns], ns, 8)]

        if list_only:
            print(f"EDF channels ({ns}), record_dur={record_dur_s}s, records={num_records}:")
            for idx, lbl in enumerate(labels):
                rate = spr_list[idx] / record_dur_s if record_dur_s > 0 else 0.0
                print(f"  [{idx}] {lbl!r} ({phys_dims[idx]}, {rate:.1f} Hz)")
            return

        selected_indices: list[int] = []
        for ch in channels:
            idx = _match_channel(labels, ch)
            if idx is None:
                raise ValueError(
                    f"Channel '{ch}' not found in EDF labels {labels}. "
                    "Re-run with --list-channels and pass --channels <Fp1,Fp2,Fz,Pz,O1,O2 in order>."
                )
            selected_indices.append(idx)

        total_spr = sum(spr_list)
        rec_bytes = total_spr * 2
        ch_offsets: list[tuple[int, int]] = []
        cursor = 0
        for spr in spr_list:
            ch_offsets.append((cursor, spr))
            cursor += spr

        raw_series: list[list[float]] = [[] for _ in selected_indices]
        scales = []
        for idx in selected_indices:
            d_span = dig_maxs[idx] - dig_mins[idx]
            p_span = phys_maxs[idx] - phys_mins[idx]
            gain = (p_span / d_span) if d_span != 0 else 1.0
            unit_scale = _unit_scale_to_uv(phys_dims[idx])
            scales.append((gain, dig_mins[idx], phys_mins[idx], unit_scale))

        for _ in range(num_records):
            rec = fh.read(rec_bytes)
            if len(rec) < rec_bytes:
                break
            ints = struct.unpack(f"<{total_spr}h", rec)
            for out_i, sig_i in enumerate(selected_indices):
                start, spr = ch_offsets[sig_i]
                gain, dmin, pmin, uscale = scales[out_i]
                raw_series[out_i].extend(
                    ((val - dmin) * gain + pmin) * uscale
                    for val in ints[start : start + spr]
                )

    resampled: list[list[float]] = []
    for out_i, sig_i in enumerate(selected_indices):
        src_rate = spr_list[sig_i] / record_dur_s
        resampled.append(_resample_linear(raw_series[out_i], src_rate, float(target_rate_hz)))

    n_samples = min(len(s) for s in resampled)
    csv_path.parent.mkdir(parents=True, exist_ok=True)
    with csv_path.open("w", newline="", encoding="utf-8") as out_fh:
        writer = csv.writer(out_fh)
        # Output columns follow the CrewTwin stream order regardless of the EDF label spelling.
        canonical = ["Fp1", "Fp2", "Fz", "Pz", "O1", "O2"]
        writer.writerow(["timestamp_s", *(canonical[c] if c < len(canonical) else f"CH{c + 1}" for c in range(len(channels)))])
        for i in range(n_samples):
            t_s = i / float(target_rate_hz)
            writer.writerow([f"{t_s:.6f}", *(f"{resampled[c][i]:.4f}" for c in range(len(channels)))])

    print(
        f"Converted {edf_path} -> {csv_path} "
        f"({n_samples} samples, {n_samples / target_rate_hz:.1f}s at {target_rate_hz} Hz, "
        f"mapped {[labels[i] for i in selected_indices]})"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description="Convert EDF EEG recording to CrewTwin CSV.")
    parser.add_argument("edf_path", help="Input .edf file path")
    parser.add_argument("--out", default="data/axxonet_session.csv", help="Output CSV path")
    parser.add_argument(
        "--channels",
        default="Fp1,Fp2,Fz,Pz,O1,O2",
        help="Comma-separated channel names to extract, in CrewTwin order (default: Fp1,Fp2,Fz,Pz,O1,O2)",
    )
    parser.add_argument("--rate", type=int, default=250, help="Target sample rate Hz (default: 250)")
    parser.add_argument(
        "--list-channels",
        action="store_true",
        help="List channels in the EDF file and exit",
    )
    args = parser.parse_args()

    try:
        convert_edf_to_csv(
            edf_path=Path(args.edf_path),
            csv_path=Path(args.out),
            channels=[c.strip() for c in args.channels.split(",") if c.strip()],
            target_rate_hz=args.rate,
            list_only=args.list_channels,
        )
    except Exception as exc:
        print(f"[edf_to_csv] error: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

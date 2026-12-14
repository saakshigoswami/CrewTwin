"""CrewTwin host-side UDP bridge CLI."""

from __future__ import annotations

import argparse
import csv
from pathlib import Path
import socket
import sys
import time
from typing import TextIO

from .eeg_source import create_source
from .packet import (
    DEFAULT_CHANNEL_COUNT,
    DEFAULT_SAMPLE_RATE_HZ,
    DEFAULT_SAMPLES_PER_PACKET,
    encode_packet,
)


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Stream EEG samples over UDP to the CrewTwin QNX target."
    )
    parser.add_argument(
        "--source",
        choices=["synthetic", "replay", "amp"],
        default="synthetic",
        help="EEG input source (default: synthetic)",
    )
    parser.add_argument(
        "--host",
        default="127.0.0.1",
        help="Destination UDP host/IP (default: 127.0.0.1)",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=5005,
        help="Destination UDP port (default: 5005)",
    )
    parser.add_argument(
        "--rate",
        type=int,
        default=DEFAULT_SAMPLE_RATE_HZ,
        help=f"Sample rate in Hz (default: {DEFAULT_SAMPLE_RATE_HZ})",
    )
    parser.add_argument(
        "--channels",
        type=int,
        default=DEFAULT_CHANNEL_COUNT,
        help=f"Number of EEG channels (default: {DEFAULT_CHANNEL_COUNT})",
    )
    parser.add_argument(
        "--samples-per-packet",
        type=int,
        default=DEFAULT_SAMPLES_PER_PACKET,
        help=f"Samples per UDP packet (default: {DEFAULT_SAMPLES_PER_PACKET})",
    )
    parser.add_argument(
        "--csv",
        default=None,
        help="Input CSV path (required when --source replay)",
    )
    parser.add_argument(
        "--record",
        default=None,
        help="Optional CSV path to record all sent samples",
    )
    parser.add_argument(
        "--loop",
        action="store_true",
        help="Loop the source continuously",
    )
    return parser.parse_args(argv)


def run_bridge(args: argparse.Namespace) -> int:
    source = create_source(
        source_name=args.source,
        sample_rate_hz=args.rate,
        channel_count=args.channels,
        csv_path=args.csv,
        loop=args.loop,
    )

    samples_per_pkt = int(args.samples_per_packet)
    if samples_per_pkt <= 0:
        raise ValueError("--samples-per-packet must be positive")

    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    dest = (args.host, int(args.port))

    rec_file: TextIO | None = None
    rec_writer: csv.writer | None = None
    if args.record:
        rec_path = Path(args.record)
        rec_path.parent.mkdir(parents=True, exist_ok=True)
        rec_file = rec_path.open("w", newline="", encoding="utf-8")
        rec_writer = csv.writer(rec_file)
        rec_writer.writerow(["timestamp_s", *source.channel_names])

    print(
        f"[bridge] source={args.source} dest={args.host}:{args.port} "
        f"rate={source.sample_rate_hz} Hz channels={source.channel_count} "
        f"({','.join(source.channel_names)}) spp={samples_per_pkt}"
    )

    seq = 0
    pkt_duration_s = samples_per_pkt / float(source.sample_rate_hz)
    start_wall = time.perf_counter()
    base_epoch_us = time.time_ns() // 1000

    chunk: list[list[float]] = []
    chunk_first_t_s = 0.0

    try:
        for t_s, sample in source.iter_samples():
            if not chunk:
                chunk_first_t_s = t_s
            chunk.append(sample)

            if rec_writer is not None:
                rec_writer.writerow([f"{t_s:.6f}", *(f"{v:.4f}" for v in sample)])

            if len(chunk) == samples_per_pkt:
                # Pace transmission at real-time speed
                target_wall = start_wall + (seq + 1) * pkt_duration_s
                now = time.perf_counter()
                if target_wall > now:
                    time.sleep(target_wall - now)

                ts_us = base_epoch_us + int(round(chunk_first_t_s * 1_000_000.0))
                pkt = encode_packet(
                    sequence=seq,
                    timestamp_us=ts_us,
                    samples=chunk,
                    sample_rate_hz=source.sample_rate_hz,
                )
                sock.sendto(pkt, dest)
                seq += 1
                chunk.clear()

        if chunk:
            ts_us = base_epoch_us + int(round(chunk_first_t_s * 1_000_000.0))
            pkt = encode_packet(
                sequence=seq,
                timestamp_us=ts_us,
                samples=chunk,
                sample_rate_hz=source.sample_rate_hz,
            )
            sock.sendto(pkt, dest)
            seq += 1

    except KeyboardInterrupt:
        print("\n[bridge] interrupted by user")
    finally:
        sock.close()
        if rec_file is not None:
            rec_file.close()

    print(f"[bridge] finished, sent {seq} packets")
    return 0


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    try:
        return run_bridge(args)
    except NotImplementedError as exc:
        print(f"[bridge] error: {exc}", file=sys.stderr)
        return 2
    except Exception as exc:
        print(f"[bridge] error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

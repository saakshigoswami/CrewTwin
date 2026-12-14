"""Diagnostic UDP listener for verifying CrewTwin EEG packets."""

from __future__ import annotations

import argparse
from pathlib import Path
import socket
import sys
import time

# Allow running directly as `python tools/udp_listen.py` from repo root or elsewhere
_REPO_ROOT = Path(__file__).resolve().parent.parent
if str(_REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(_REPO_ROOT))

from bridge.packet import decode_packet  # noqa: E402


def parse_args(argv: list[str] | None = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description="Listen for CrewTwin UDP EEG packets and check for sequence drops."
    )
    parser.add_argument(
        "--host",
        default="0.0.0.0",
        help="Local IP/interface to bind (default: 0.0.0.0)",
    )
    parser.add_argument(
        "--port",
        type=int,
        default=5005,
        help="Local UDP port to listen on (default: 5005)",
    )
    parser.add_argument(
        "--print-interval",
        type=float,
        default=1.0,
        help="Status print interval in seconds (default: 1.0)",
    )
    return parser.parse_args(argv)


def main(argv: list[str] | None = None) -> int:
    args = parse_args(argv)
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind((args.host, int(args.port)))
    sock.settimeout(0.5)

    print(f"[udp_listen] listening on {args.host}:{args.port} (Ctrl+C to stop)")

    expected_seq: int | None = None
    total_packets = 0
    dropped_packets = 0
    window_packets = 0
    window_start = time.perf_counter()

    try:
        while True:
            try:
                data, _addr = sock.recvfrom(65535)
            except socket.timeout:
                continue

            try:
                pkt = decode_packet(data)
            except ValueError as exc:
                print(f"[udp_listen] invalid packet: {exc}", file=sys.stderr)
                continue

            total_packets += 1
            window_packets += 1

            if expected_seq is not None and pkt.sequence != expected_seq:
                if pkt.sequence > expected_seq:
                    gap = pkt.sequence - expected_seq
                    dropped_packets += gap
                    print(
                        f"[udp_listen] DROP detected: expected seq={expected_seq}, "
                        f"got seq={pkt.sequence} (dropped {gap})"
                    )
                else:
                    print(
                        f"[udp_listen] OUT-OF-ORDER/DUPLICATE: expected seq={expected_seq}, "
                        f"got seq={pkt.sequence}"
                    )
            expected_seq = (pkt.sequence + 1) & 0xFFFFFFFF

            now = time.perf_counter()
            elapsed = now - window_start
            if total_packets == 1 or elapsed >= args.print_interval:
                pps = window_packets / elapsed if elapsed > 0 else 0.0
                first_vals = ", ".join(f"{v:7.2f}" for v in pkt.samples[0])
                print(
                    f"seq={pkt.sequence:6d} | ch={pkt.channel_count} | "
                    f"rate={pkt.sample_rate_hz} Hz | pps={pps:5.1f} | "
                    f"drops={dropped_packets} | s0=[{first_vals}] uV"
                )
                window_packets = 0
                window_start = now

    except KeyboardInterrupt:
        print(
            f"\n[udp_listen] stopped: total_packets={total_packets}, "
            f"dropped_packets={dropped_packets}"
        )
    finally:
        sock.close()

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

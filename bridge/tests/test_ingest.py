import csv
import socket
import time

import pytest

from bridge.ingest import StreamSession, parse_montage, validate_csv
from bridge.packet import decode_packet


def _write_csv(path, channels=6, n=1000):
    with path.open("w", newline="", encoding="utf-8") as fh:
        w = csv.writer(fh)
        names = ["Fp1", "Fp2", "Fz", "Pz", "O1", "O2"][:channels]
        w.writerow(["timestamp_s", *names])
        for i in range(n):
            w.writerow([f"{i / 250:.6f}", *[f"{(i + c) % 7:.2f}" for c in range(channels)]])


def test_parse_montage_averages_and_count():
    g = parse_montage("FP1,FP2,F3+F4,P3+P4,O1,O2")
    assert g[2] == ["F3", "F4"] and len(g) == 6
    with pytest.raises(ValueError):
        parse_montage("Fp1,Fp2,Fz,Pz")


def test_validate_csv_accepts_six_rejects_four(tmp_path):
    ok = tmp_path / "ok.csv"
    _write_csv(ok)
    facts = validate_csv(ok)
    assert facts["rate_hz"] == 250 and len(facts["channels"]) == 6
    bad = tmp_path / "bad.csv"
    _write_csv(bad, channels=4)
    with pytest.raises(ValueError):
        validate_csv(bad)


def test_stream_session_sends_six_channel_packets(tmp_path):
    src = tmp_path / "s.csv"
    _write_csv(src, n=1000)
    rx = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    rx.bind(("127.0.0.1", 0))
    rx.settimeout(3.0)
    port = rx.getsockname()[1]
    sess = StreamSession()
    sess.start(src, "127.0.0.1", port, False, "t", validate_csv(src))
    pkt = decode_packet(rx.recvfrom(65535)[0])
    assert pkt.channel_count == 6 and pkt.samples_per_packet == 25 and pkt.sample_rate_hz == 250
    sess.stop()
    assert sess.status()["state"] in ("idle", "finished")
    rx.close()

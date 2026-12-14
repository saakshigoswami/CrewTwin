"""Tests for UDP packet encoding and decoding."""

import struct
import pytest

from bridge.packet import HEADER_SIZE, decode_packet, encode_packet


def test_packet_round_trip_default_shape() -> None:
    samples = [
        [float(s * 4 + c) * 0.5 for c in range(4)]
        for s in range(25)
    ]
    raw = encode_packet(
        sequence=42,
        timestamp_us=1_700_000_123_456,
        samples=samples,
        sample_rate_hz=250,
    )

    assert len(raw) == HEADER_SIZE + 4 * 25 * 4  # 17 + 400 = 417 bytes

    pkt = decode_packet(raw)
    assert pkt.sequence == 42
    assert pkt.timestamp_us == 1_700_000_123_456
    assert pkt.channel_count == 4
    assert pkt.sample_rate_hz == 250
    assert pkt.samples_per_packet == 25
    assert len(pkt.samples) == 25
    for s_idx in range(25):
        for c_idx in range(4):
            assert pkt.samples[s_idx][c_idx] == pytest.approx(
                samples[s_idx][c_idx], abs=1e-5
            )


def test_packet_wire_interleaving_and_endianness() -> None:
    samples = [
        [1.0, 2.0, 3.0, 4.0],
        [5.0, 6.0, 7.0, 8.0],
    ]
    raw = encode_packet(
        sequence=7,
        timestamp_us=999,
        samples=samples,
        sample_rate_hz=250,
    )
    seq, ts_us, ch, rate, spp = struct.unpack_from("<IQBHH", raw, 0)
    assert (seq, ts_us, ch, rate, spp) == (7, 999, 4, 250, 2)

    floats = struct.unpack_from("<8f", raw, HEADER_SIZE)
    assert floats == (1.0, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0)


def test_decode_rejects_truncated_packet() -> None:
    with pytest.raises(ValueError, match="too short"):
        decode_packet(b"\x00" * 10)

    valid = encode_packet(0, 0, [[1.0, 2.0, 3.0, 4.0]], sample_rate_hz=250)
    with pytest.raises(ValueError, match="size mismatch"):
        decode_packet(valid[:-4])

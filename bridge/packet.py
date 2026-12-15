"""Wire-format UDP packet codec matching qnx/common/msg.h."""

from __future__ import annotations

from dataclasses import dataclass
import struct
from typing import Iterable, Sequence

DEFAULT_CHANNELS = ("Fp1", "Fp2", "Fz", "Pz", "O1", "O2")
DEFAULT_CHANNEL_COUNT = 6
DEFAULT_SAMPLE_RATE_HZ = 250
DEFAULT_SAMPLES_PER_PACKET = 25

# Packed, little-endian:
#   uint32 sequence
#   uint64 timestamp_us
#   uint8  channel_count
#   uint16 sample_rate_hz
#   uint16 samples_per_packet
HEADER_FORMAT = "<IQBHH"
HEADER_STRUCT = struct.Struct(HEADER_FORMAT)
HEADER_SIZE = HEADER_STRUCT.size  # 17 bytes


@dataclass(frozen=True)
class EEGPacket:
    sequence: int
    timestamp_us: int
    channel_count: int
    sample_rate_hz: int
    samples_per_packet: int
    samples: tuple[tuple[float, ...], ...]

    @property
    def flat_samples(self) -> list[float]:
        return [val for sample in self.samples for val in sample]


def encode_packet(
    sequence: int,
    timestamp_us: int,
    samples: Sequence[Sequence[float]],
    sample_rate_hz: int = DEFAULT_SAMPLE_RATE_HZ,
) -> bytes:
    """Encode a block of multi-channel EEG samples into a packed little-endian UDP packet."""
    samples_per_packet = len(samples)
    if samples_per_packet == 0:
        raise ValueError("samples must contain at least one sample")

    channel_count = len(samples[0])
    if channel_count == 0 or channel_count > 255:
        raise ValueError(f"channel_count must be in 1..255, got {channel_count}")

    flat: list[float] = []
    for idx, sample in enumerate(samples):
        if len(sample) != channel_count:
            raise ValueError(
                f"Sample {idx} has {len(sample)} channels, expected {channel_count}"
            )
        flat.extend(float(v) for v in sample)

    header = HEADER_STRUCT.pack(
        sequence & 0xFFFFFFFF,
        int(timestamp_us),
        channel_count,
        int(sample_rate_hz),
        samples_per_packet,
    )
    payload = struct.pack(f"<{len(flat)}f", *flat)
    return header + payload


def decode_packet(data: bytes) -> EEGPacket:
    """Decode a packed little-endian UDP packet into an EEGPacket."""
    if len(data) < HEADER_SIZE:
        raise ValueError(
            f"Packet too short for header: {len(data)} bytes < {HEADER_SIZE}"
        )

    sequence, timestamp_us, channel_count, sample_rate_hz, samples_per_packet = (
        HEADER_STRUCT.unpack_from(data, 0)
    )
    expected_floats = channel_count * samples_per_packet
    expected_size = HEADER_SIZE + expected_floats * 4
    if len(data) != expected_size:
        raise ValueError(
            f"Packet size mismatch: got {len(data)} bytes, expected {expected_size} "
            f"(channels={channel_count}, samples={samples_per_packet})"
        )

    flat = struct.unpack_from(f"<{expected_floats}f", data, HEADER_SIZE)
    samples = tuple(
        tuple(flat[i * channel_count : (i + 1) * channel_count])
        for i in range(samples_per_packet)
    )
    return EEGPacket(
        sequence=sequence,
        timestamp_us=timestamp_us,
        channel_count=channel_count,
        sample_rate_hz=sample_rate_hz,
        samples_per_packet=samples_per_packet,
        samples=samples,
    )

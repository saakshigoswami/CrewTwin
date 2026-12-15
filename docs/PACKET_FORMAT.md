# CrewTwin UDP Packet Format

All multi-byte fields are **little-endian** and **packed** (no padding bytes).

## Defaults

| Parameter | Default | Notes |
| --- | --- | --- |
| Channels | `6` | `0: Fp1`, `1: Fp2`, `2: Fz`, `3: Pz`, `4: O1`, `5: O2` (occipital, for posterior alpha). A 4-channel stream is accepted if `channel_count=4` is set in `config/crewtwin.conf`; alpha then falls back to Pz. |
| Sample rate | `250 Hz` | |
| Samples per packet | `25` | 100 ms of data per packet at 250 Hz (10 packets/s) |
| Units | `µV` (microvolts) | IEEE 754 `float32` |

## Wire Layout

### Header (17 bytes)

| Offset | Size (bytes) | Type | Field | Description |
| --- | --- | --- | --- | --- |
| `0` | `4` | `uint32` | `sequence` | Monotonically increasing packet counter starting at `0` |
| `4` | `8` | `uint64` | `timestamp_us` | Timestamp of the first sample in this packet, in microseconds |
| `12` | `1` | `uint8` | `channel_count` | Number of EEG channels (`C`, default `4`) |
| `13` | `2` | `uint16` | `sample_rate_hz` | Sampling rate in Hz (default `250`) |
| `15` | `2` | `uint16` | `samples_per_packet` | Number of multi-channel samples in this packet (`N`, default `25`) |

### Payload (`4 * channel_count * samples_per_packet` bytes)

Immediately following the 17-byte header at offset `17`:

- `channel_count * samples_per_packet` values of IEEE 754 `float32` (little-endian), in microvolts (`µV`).
- **Interleaved by sample**:
  `[s0c0, s0c1, ..., s0c(C-1), s1c0, s1c1, ..., s(N-1)c(C-1)]`

For the default configuration (`C = 4`, `N = 25`):
- Payload = `4 * 25 * 4 = 400` bytes
- Total UDP datagram size = `17 + 400 = 417` bytes

## Python `struct` Format String

Header: `<IQBHH` (17 bytes)
Full packet for `C` channels and `N` samples: `<IQBHH{C*N}f`

## C Definition

See [qnx/common/msg.h](../qnx/common/msg.h).

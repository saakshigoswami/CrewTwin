# qnx/acq

QNX 8.0 acquisition process (`acquire`).
Will receive UDP EEG packets from the host bridge, validate sequence numbers/timestamps, and forward sample blocks to `dsp` via QNX message passing.

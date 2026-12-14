#!/bin/sh
# Stop all CrewTwin QNX processes.
slay -f supervisor acq dsp state ui loadgen 2>/dev/null || true
echo "[stop.sh] CrewTwin processes stopped."

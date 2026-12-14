#!/bin/sh
# Demo helper: kill dsp to demonstrate supervisor automatic restart.
echo "[demo] Killing 'dsp' with slay dsp..."
slay dsp
echo "[demo] Watch the UI terminal for the SUPERVISOR RESTART NOTICE banner."

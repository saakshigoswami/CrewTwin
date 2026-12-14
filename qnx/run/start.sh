#!/bin/sh
# Start CrewTwin on QNX 8.0 via supervisor.
# Usage: ./start.sh [config_path] [--no-rt]

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/../.." && pwd)"
CONF_PATH="${1:-$ROOT_DIR/config/crewtwin.conf}"
EXTRA_FLAG=""

if [ "${1:-}" = "--no-rt" ]; then
    CONF_PATH="$ROOT_DIR/config/crewtwin.conf"
    EXTRA_FLAG="--no-rt"
elif [ "${2:-}" = "--no-rt" ]; then
    EXTRA_FLAG="--no-rt"
fi

echo "[start.sh] Starting CrewTwin supervisor with config=$CONF_PATH $EXTRA_FLAG"
exec "$ROOT_DIR/qnx/bin/supervisor" --bin-dir "$ROOT_DIR/qnx/bin" --config "$CONF_PATH" $EXTRA_FLAG

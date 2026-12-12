#!/usr/bin/env bash
# Write only the application image at 0x10000. Does not touch bootloader,
# partitions, or otadata. Use this for routine updates on a working X4 Pro.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
PORT="${1:-/dev/ttyACM0}"
BIN="${2:-$ROOT/.pio/build/x4pro/firmware.bin}"
ESPTOOL="${HOME}/.platformio/penv/bin/esptool"

if [[ ! -c "$PORT" ]]; then
  echo "No serial device at $PORT. Wake the Pro and snap on USB." >&2
  exit 1
fi
if [[ ! -f "$BIN" ]]; then
  echo "Missing $BIN — build first: pio run -e x4pro" >&2
  exit 1
fi
# App partition is 0x640000 bytes. A full 16 MB dump at 0x10000 would overwrite
# otadata and the rest of the chip.
MAX_APP=6553600
SIZE=$(stat -c%s "$BIN")
if (( SIZE > MAX_APP )); then
  echo "$BIN is ${SIZE} bytes; app partition max is ${MAX_APP}. Refusing." >&2
  exit 1
fi

exec "$ESPTOOL" --chip esp32s3 --port "$PORT" --baud 921600 \
  --before default-reset --after hard-reset \
  write_flash 0x10000 "$BIN"

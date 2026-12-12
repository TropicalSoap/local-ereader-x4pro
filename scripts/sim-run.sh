#!/usr/bin/env bash
# Run the headless UI simulator against one or more command scripts.
# Screenshots from `screenshot path.png` use the reader's logical orientation
# (portrait 480x800 by default). `screenshot raw path.png` dumps the physical
# 800x480 framebuffer. Every logical screenshot also writes `path.layout.json`,
# and scripts/sim/layoutcheck.py fails the run if any frame has a collision.
# Usage:
#   ./scripts/sim-run.sh
#   ./scripts/sim-run.sh scripts/sim/scenarios/01-boot-home.txt
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
bin="${AURELIUS_SIM_BIN:-$root/.pio/build/sim/program}"
sd="${AURELIUS_SIM_SD:-$root/sim-sd}"
out="${AURELIUS_SIM_OUT:-$root/sim-out}"
fixture="$root/test/fixtures/books/pride-and-prejudice-sample.epub"

if [[ ! -x "$bin" ]]; then
  echo "sim: missing $bin — build it with: pio run -e sim" >&2
  exit 1
fi
if [[ ! -f "$fixture" ]]; then
  echo "sim: missing fixture $fixture" >&2
  exit 1
fi

mkdir -p "$out"
rm -f "$out"/*.png "$out"/*.layout.json
export AURELIUS_SIM_SD="$sd"

if [[ $# -gt 0 ]]; then
  scenarios=("$@")
else
  shopt -s nullglob
  scenarios=("$root"/scripts/sim/scenarios/*.txt)
  shopt -u nullglob
fi
if [[ ${#scenarios[@]} -eq 0 ]]; then
  echo "sim: no scenario scripts" >&2
  exit 1
fi

for scenario in "${scenarios[@]}"; do
  name="$(basename "$scenario" .txt)"
  echo "sim: scenario $name"
  rm -rf "$sd"
  mkdir -p "$sd"
  books="${scenario%.txt}.books"
  if [[ -d "$books" ]]; then
    cp "$books"/*.epub "$sd/"
    if [[ -f "$books/order.txt" ]]; then
      mapfile -t names <"$books/order.txt"
      ts=1700000000
      for ((i = ${#names[@]} - 1; i >= 0; i--)); do
        name="${names[$i]}"
        [[ -z "$name" || "$name" == \#* ]] && continue
        if [[ -f "$sd/$name" ]]; then
          touch -d "@$ts" "$sd/$name"
          ts=$((ts + 60))
        fi
      done
    fi
  else
    cp "$fixture" "$sd/pride-and-prejudice-sample.epub"
  fi
  seed="${scenario%.txt}.seed"
  if [[ -d "$seed" ]]; then
    cp -a "$seed"/. "$sd/"
  fi
  (cd "$out" && "$bin") <"$scenario"
  check="${scenario%.txt}.check.py"
  if [[ -f "$check" ]]; then
    python3 "$check" "$out"
  fi
done

python3 "$root/scripts/sim/layoutcheck.py" "$out"
echo "sim: screenshots in $out (logical orientation; use 'screenshot raw' for the physical buffer)"

#!/usr/bin/env bash
# Host-side safety test: the MCU reports an empty water tank, so the component
# must refuse to send a power-on command (the MCU interlock is the final line
# of defence, but the ESP should not even try).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SECONDS_TO_RUN="${1:-6}"
SIM_LOG="$(mktemp)"
RUN_LOG="$(mktemp)"
COMPILE_LOG="$(mktemp)"

cleanup() {
  if [[ -n "${SIM_PID:-}" ]]; then
    kill "$SIM_PID" 2>/dev/null || true
    wait "$SIM_PID" 2>/dev/null || true
  fi
}
trap cleanup EXIT

python3 "$ROOT/tools/mcu_simulator.py" --pty --water-empty >"$SIM_LOG" 2>&1 &
SIM_PID=$!

PTY=""
for _ in $(seq 1 100); do
  PTY="$(grep -o '/dev/pts/[0-9]*' "$SIM_LOG" | head -1 || true)"
  [[ -n "$PTY" ]] && break
  sleep 0.1
done

if [[ -z "$PTY" ]]; then
  echo "ERROR: simulator did not create a PTY" >&2
  cat "$SIM_LOG" >&2
  exit 1
fi

LINK="/tmp/levoit-a5-safety-pty"
rm -f "$LINK"
ln -s "$PTY" "$LINK"
sed "s|__PTY__|$LINK|" "$ROOT/tests/host_test_safety.yaml.template" > "$ROOT/tests/host_test_safety.yaml"

cd "$ROOT"
./venv/bin/esphome compile tests/host_test_safety.yaml >"$COMPILE_LOG" 2>&1 || {
  echo "ERROR: host compilation failed" >&2
  tail -60 "$COMPILE_LOG" >&2
  exit 1
}

BINARY="$(find "$ROOT/tests/.esphome/build/levoit-host-safety-test" -maxdepth 4 -type f -name 'program' -perm -111 | head -1)"
if [[ -z "$BINARY" ]]; then
  echo "ERROR: host binary not found" >&2
  exit 1
fi

echo "Running $BINARY for ${SECONDS_TO_RUN}s..."
timeout "$SECONDS_TO_RUN" "$BINARY" >"$RUN_LOG" 2>&1 || true

echo "--- relevant log ---"
grep -E "Power-on blocked|water_empty|First status|TX id|Comm" "$RUN_LOG" || tail -40 "$RUN_LOG"

if grep -q "Power-on blocked by safety policy" "$RUN_LOG"; then
  echo "SAFETY TEST: PASS (power-on blocked with water empty)"
else
  echo "SAFETY TEST: FAIL (power-on was not blocked)" >&2
  exit 1
fi

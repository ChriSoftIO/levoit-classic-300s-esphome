#!/usr/bin/env bash
# Host-side integration test: run the compiled component against the Python
# MCU simulator over a pseudo-terminal.
#
# Usage: tests/run_host_test.sh [seconds]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
SECONDS_TO_RUN="${1:-10}"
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

python3 "$ROOT/tools/mcu_simulator.py" --pty >"$SIM_LOG" 2>&1 &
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

echo "Simulator PTY: $PTY"
LINK="/tmp/levoit-a5-pty"
rm -f "$LINK"
ln -s "$PTY" "$LINK"
sed "s|__PTY__|$LINK|" "$ROOT/tests/host_test.yaml.template" > "$ROOT/tests/host_test.yaml"

cd "$ROOT"
./venv/bin/esphome compile tests/host_test.yaml >"$COMPILE_LOG" 2>&1 || {
  echo "ERROR: host compilation failed" >&2
  tail -60 "$COMPILE_LOG" >&2
  exit 1
}

BINARY="$(find "$ROOT/tests/.esphome/build/levoit-host-test" -maxdepth 4 -type f -name 'program' -perm -111 | head -1)"
if [[ -z "$BINARY" ]]; then
  echo "ERROR: host binary not found" >&2
  exit 1
fi

echo "Running $BINARY for ${SECONDS_TO_RUN}s..."
timeout "$SECONDS_TO_RUN" "$BINARY" >"$RUN_LOG" 2>&1 || true

echo "--- component log ---"
grep -E "levoit_classic_300s|First status|ACK|NACK|A5|Comm|power|humidity|target" "$RUN_LOG" || tail -40 "$RUN_LOG"

echo "--- simulator log ---"
cat "$SIM_LOG"

if grep -q "First status" "$RUN_LOG"; then
  echo "HOST TEST: PASS (status frame received and decoded)"
else
  echo "HOST TEST: FAIL (no status frame decoded)" >&2
  exit 1
fi

if grep -q "Target humidity set to 55% in AUTO mode" "$RUN_LOG" &&
   grep -q "ACK for auto_mode (0x4080)" "$RUN_LOG"; then
  echo "TARGET TEST: PASS (target humidity sent as 0x4080 in AUTO)"
else
  echo "TARGET TEST: FAIL (target humidity was not sent as 0x4080)" >&2
  exit 1
fi

if grep -q "Target humidity stored: 60% (MANUAL mode does not use it" "$RUN_LOG"; then
  echo "MANUAL TARGET TEST: PASS (target stored in MANUAL without sending)"
else
  echo "MANUAL TARGET TEST: FAIL (target was not stored in MANUAL)" >&2
  exit 1
fi

if grep -q "3C 37 41" "$RUN_LOG"; then
  echo "MANUAL->AUTO TARGET TEST: PASS (stored target applied when switching to AUTO)"
else
  echo "MANUAL->AUTO TARGET TEST: FAIL (stored target was not applied in AUTO)" >&2
  exit 1
fi

if grep -q "03 A0 00 01 64" "$RUN_LOG"; then
  echo "NIGHT LIGHT PRESET TEST: PASS (selector sent the 100% preset)"
else
  echo "NIGHT LIGHT PRESET TEST: FAIL (selector did not send the 100% preset)" >&2
  exit 1
fi

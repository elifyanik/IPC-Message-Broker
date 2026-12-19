#!/usr/bin/env bash

set -euo pipefail

cd "$(dirname "$0")/.."

TEST_DIR=$(mktemp -d /tmp/ipc-broker-test.XXXXXX)
SOCKET_PATH="$TEST_DIR/broker.sock"
LOG_FILE="$TEST_DIR/broker.log"

BROKER_PID=""

cleanup() {
    if [[ -n "$BROKER_PID" ]]; then
        kill "$BROKER_PID" 2>/dev/null || true
        wait "$BROKER_PID" 2>/dev/null || true
    fi

    rm -rf -- "$TEST_DIR"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

echo "=== IPC Message Broker Test Suite ==="

echo "[INFO] Starting broker..."

./broker --socket "$SOCKET_PATH" > "$LOG_FILE" 2>&1 &
BROKER_PID=$!

for ((i = 0; i < 50; i++)); do
    if [[ -S "$SOCKET_PATH" ]]; then
        break
    fi

    if ! kill -0 "$BROKER_PID" 2>/dev/null; then
        echo "[FAIL] Broker terminated unexpectedly"
        cat "$LOG_FILE"
        exit 1
    fi

    sleep 0.1
done

if [[ ! -S "$SOCKET_PATH" ]]; then
    echo "[FAIL] Broker startup timeout"
    cat "$LOG_FILE"
    exit 1
fi

echo "[PASS] Broker started"
echo "[INFO] Running Client SDK smoke tests..."

if ! timeout 10s ./client_smoke_test "$SOCKET_PATH"; then
    echo "[FAIL] Smoke tests failed"
    cat "$LOG_FILE"
    exit 1
fi

echo "[INFO] Running broker integration tests..."

if ! timeout 60s python3 tests/integration_test.py "$SOCKET_PATH"; then
    echo "[FAIL] Integration tests failed"
    cat "$LOG_FILE"
    exit 1
fi

echo "[INFO] Verifying slow consumer overflow log..."

if ! grep -Fq "çıkış kuyruğu taşmış" "$LOG_FILE"; then
    echo "[FAIL] Queue overflow was not confirmed"
    cat "$LOG_FILE"
    exit 1
fi

echo "[PASS] Queue overflow confirmed"

echo "[INFO] Running CLI tests..."

if ! timeout 30s python3 tests/cli_test.py "$SOCKET_PATH"; then
    echo "[FAIL] CLI tests failed"
    cat "$LOG_FILE"
    exit 1
fi

echo "[PASS] All tests completed successfully"
echo "[INFO] Cleaning up test resources..."

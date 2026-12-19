#!/usr/bin/env bash

set -euo pipefail

cd "$(dirname "$0")/.."

MODE="${1:-all}"

case "$MODE" in
    latency|throughput|all)
        ;;
    *)
        echo "Usage: $0 [latency|throughput|all]"
        exit 1
        ;;
esac

RESULT_DIR="$PWD/benchmarks/results"
mkdir -p "$RESULT_DIR"

WORK_DIR=$(mktemp -d /tmp/ipc-benchmark.XXXXXX)
BROKER_PID=""

stop_broker() {
    if [[ -n "$BROKER_PID" ]]; then
        kill "$BROKER_PID" 2>/dev/null || true
        wait "$BROKER_PID" 2>/dev/null || true
        BROKER_PID=""
    fi
}

cleanup() {
    stop_broker
    rm -rf -- "$WORK_DIR"
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

CXX="${CXX:-g++}"

COMMON_FLAGS=(
    -std=c++17
    -Wall
    -Wextra
    -Wpedantic
    -g
    -Iinclude
)

run_benchmark() {
    local kind="$1"
    local profile="$2"
    local optimization="$3"

    local socket_path="$WORK_DIR/${kind}_${profile}.sock"
    local broker_bin="$WORK_DIR/broker_${profile}"
    local benchmark_bin="$WORK_DIR/${kind}_${profile}"

    local log_file="$RESULT_DIR/broker_${kind}_${profile}.log"
    local csv_file="$RESULT_DIR/${kind}_${profile}.csv"

    echo
    echo "=== BENCHMARK: $kind / $profile ==="

    echo "[INFO] Compiling broker..."

    "$CXX" "${COMMON_FLAGS[@]}" "$optimization" \
        src/main.cpp \
        src/broker.cpp \
        src/connection.cpp \
        src/routing.cpp \
        -o "$broker_bin"

    echo "[INFO] Compiling benchmark client..."

    "$CXX" "${COMMON_FLAGS[@]}" "$optimization" \
        "benchmarks/${kind}_benchmark.cpp" \
        src/client.cpp \
        -o "$benchmark_bin"

    echo "[INFO] Starting isolated broker..."

    "$broker_bin" --socket "$socket_path" \
        > "$log_file" 2>&1 &

    BROKER_PID=$!

    for ((i = 0; i < 50; i++)); do
        if [[ -S "$socket_path" ]]; then
            break
        fi

        if ! kill -0 "$BROKER_PID" 2>/dev/null; then
            echo "[FAIL] Broker terminated unexpectedly"
            cat "$log_file"
            exit 1
        fi

        sleep 0.1
    done

    if [[ ! -S "$socket_path" ]]; then
        echo "[FAIL] Broker startup timeout"
        cat "$log_file"
        exit 1
    fi

    echo "[PASS] Broker started"
    echo "[INFO] Running $kind measurements..."

    if ! timeout 300s "$benchmark_bin" "$socket_path" \
        > "${csv_file}.tmp"; then

        echo "[FAIL] Benchmark failed"
        rm -f "${csv_file}.tmp"
        cat "$log_file"
        exit 1
    fi

    if grep -Fq "çıkış kuyruğu taşmış" "$log_file"; then
        echo "[FAIL] Unexpected queue overflow"
        rm -f "${csv_file}.tmp"
        cat "$log_file"
        exit 1
    fi

    mv "${csv_file}.tmp" "$csv_file"

    stop_broker

    echo "[PASS] Results saved: $csv_file"
}

echo "=== IPC Message Broker Benchmark Suite ==="

if [[ "$MODE" == "latency" || "$MODE" == "all" ]]; then
    run_benchmark "latency" "O0" "-O0"
    run_benchmark "latency" "O2" "-O2"
fi

if [[ "$MODE" == "throughput" || "$MODE" == "all" ]]; then
    run_benchmark "throughput" "O0" "-O0"
    run_benchmark "throughput" "O2" "-O2"
fi

echo
echo "[PASS] All requested benchmarks completed."

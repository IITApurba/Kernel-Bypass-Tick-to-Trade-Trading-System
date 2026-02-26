#!/usr/bin/env sh
# Linux: build with DPDK and run both processes over memif (needs root and
# huge pages, see setup_linux.sh).
set -eu
cd "$(dirname "$0")/.."
scripts/build.sh -DT2T_WITH_DPDK=ON
conf="--config=config/t2t.conf --config=config/dpdk.conf"
./build/t2t_exchange $conf "$@" &
exchange=$!
trap 'kill "$exchange" 2>/dev/null || true' EXIT INT TERM
sleep 2
./build/t2t_engine $conf "$@"
wait "$exchange"

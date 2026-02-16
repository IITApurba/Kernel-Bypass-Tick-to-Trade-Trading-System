#!/usr/bin/env sh
# Starts the exchange simulator, then the engine, over shared memory.
# Extra key=value arguments are passed to both.
set -eu
cd "$(dirname "$0")/.."
./build/t2t_exchange --config=config/t2t.conf "$@" &
exchange=$!
trap 'kill "$exchange" 2>/dev/null || true' EXIT INT TERM
sleep 1
./build/t2t_engine --config=config/t2t.conf "$@"
wait "$exchange"

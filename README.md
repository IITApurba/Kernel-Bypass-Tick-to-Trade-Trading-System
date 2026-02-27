# Kernel-Bypass Tick-to-Trade Trading System

A C++20 system that reads exchange market data, builds order books, evaluates a
signal, checks risk and sends orders, with no system calls on the hot path when
run over shared memory or DPDK.

## Features

- **Transports:** shared-memory rings (default), DPDK poll-mode (Linux, optional), kernel UDP (baseline)
- **Market data:** NASDAQ ITCH 5.0 over MoldUDP64, vector-shuffle decoding (NEON / SSSE3 / scalar)
- **Reliability:** A/B line arbitration, gap detection, retransmission, snapshot recovery with checksum
- **Books:** array price ladders with occupancy bitmaps, open-addressing order table, up to 8,191 symbols
- **Pipeline:** feed, signal, risk and order threads joined by wait-free SPSC queues; pinning and huge pages
- **Order entry:** OUCH 4.2 over SoupBinTCP on a user-space TCP stack, FIX 4.2 drop copy
- **Tooling:** exchange simulator with configurable packet loss, ITCH file replay

## Build

Needs CMake 3.20+ and a C++20 compiler. No third-party libraries.

```sh
scripts/build.sh                      # default
scripts/build.sh -DT2T_WITH_DPDK=ON   # Linux with libdpdk installed
```

## Run

```sh
scripts/run_demo.sh                                  # simulator + engine
scripts/run_demo.sh sim.loss_a=0.05 sim.rate=200000  # override settings
scripts/run_demo.sh --config=config/soak.conf         # 368M messages, 1% loss
scripts/run_dpdk.sh                                  # Linux, DPDK memif ports
./build/t2t_replay file=<NASDAQ ITCH file>           # offline book build
```

At exit the engine prints feed, recovery, book, order, risk and latency figures.
The simulator prints its reference book checksum; after a clean session with no
feed loss left unrecovered, it should match the engine's.

## Layout

```
apps/          engine, exchange simulator, replay tool
config/        t2t.conf
docs/          HLD.md, LLD.md
include/t2t/   common, concurrency, sys, net, proto, simd,
               book, feed, strategy, risk, order, engine, sim
src/           implementations, mirroring include/
scripts/       build, demo, Linux host tuning
```

## Status

Checked with short local runs over shared memory on an Apple arm64 laptop
(1.5-2M messages, 8,100 symbols, 1% loss per line): the engine's book checksum
matched the simulator's, with zero book errors, through both retransmission and
snapshot recovery. There is no test suite.

### Design targets (not yet measured)

| Target | How to measure |
|--------|----------------|
| p99 tick-to-order 15 µs (kernel UDP) to 5 µs (DPDK) | compare `transport=udp` and `dpdk` on tuned Linux |
| 2 µs median tick-to-order | `tick-to-order` line of the engine report, pinned cores |
| 0 book errors over 368M messages at 1% loss | `config/soak.conf` |

### Limitations

- The DPDK backend has **not been compiled or run** (DPDK needs Linux).
- macOS has no hard CPU pinning or explicit huge pages.
- The TCP stack is minimal and has only been exercised against this simulator.
- The simulator's fills are simplified and do not consume published liquidity.

## Documentation

- [High-level design](docs/HLD.md)
- [Low-level design](docs/LLD.md)

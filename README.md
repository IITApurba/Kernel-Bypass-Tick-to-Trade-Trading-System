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
- **Order entry:** OUCH 4.2 with session framing, FIX 4.2 drop copy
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

## Status and limitations

- The code compiles with Apple Clang on arm64. It has **not been run or
  tested**, and there are no unit tests or benchmarks.
- **No performance figures have been measured.** Latency and loss-recovery
  numbers must come from your own runs on the target hardware.
- The DPDK backend has not been compiled (DPDK is Linux only here).
- macOS has no hard CPU pinning or explicit huge pages; those paths take
  effect on Linux.
- OUCH runs over datagrams rather than TCP, and there is no login or resend
  handshake: a lost order reply trips the kill switch.
- The simulator's fills are simplified and do not consume published liquidity.

## Documentation

- [High-level design](docs/HLD.md)
- [Low-level design](docs/LLD.md)

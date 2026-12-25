# Kernel-Bypass Tick-to-Trade Trading System

A C++20 trading system that covers the full path from an exchange's market-data
packet to an outgoing order. It receives the feed, rebuilds the order books,
evaluates a signal, checks risk and sends the order. An exchange simulator is
included, so the whole loop runs on a single machine with no external services.

## How it works

```
                  ┌──────┐     ┌────────┐     ┌──────┐     ┌───────┐
 market data ───▶ │ feed │ ──▶ │ signal │ ──▶ │ risk │ ──▶ │ order │ ───▶ exchange
   (A and B)      └──────┘     └────────┘     └──────┘     └───────┘
```

The engine is a pipeline of four threads. Each owns its own state and passes
work to the next through wait-free single-producer, single-consumer queues.
Fills and rejects flow back so that every stage stays in step.

## Infrastructure

### Networking

All traffic goes through one `Port` interface with three interchangeable
backends: shared-memory rings (the default), DPDK poll-mode drivers for Linux,
and ordinary kernel UDP. Shared memory and DPDK keep the kernel out of the data
path. Order entry runs on the project's own user-space TCP stack, so orders can
take the same route as market data.

### Market-data feed

- Decodes NASDAQ ITCH 5.0 carried over MoldUDP64, using NEON or SSSE3 vector
  shuffles with a scalar fallback.
- Arbitrates between the redundant A and B lines, dropping duplicates and
  holding early packets until the gap before them is filled.
- Recovers from loss on both lines by requesting retransmission, then falling
  back to a checksummed snapshot. No new orders are sent while books are stale.

### Order books

Each symbol has a price ladder stored as an array, with a bitmap to find the
next best level quickly. Individual orders live in a compact open-addressing
hash table. Memory is allocated and pre-faulted at startup, on huge pages where
available.

### Strategy

A liquidity-taking signal built from order-book imbalance and microprice. When
both point strongly the same way and the spread is tight, it sends an
immediate-or-cancel order. It is deliberately simple: its purpose is to drive
the system end to end.

### Risk

Every order passes pre-trade checks before it leaves: size and notional limits,
a price collar, position and exposure limits, self-trade prevention, rate
limiting and a kill switch that trips on a loss limit.

### Order entry

Orders are encoded in OUCH 4.2 and carried over SoupBinTCP, with heartbeats,
sequence-numbered replay and automatic reconnection. Execution reports can also
be written out as a FIX 4.2 drop copy.

### Exchange simulator

Generates a market, publishes both feed lines with configurable packet loss,
serves retransmissions and snapshots, and answers orders. A separate replay tool
builds books from recorded ITCH files.

## Getting started

Requires CMake 3.20 or later and a C++20 compiler. The default build has no
third-party dependencies.

```sh
scripts/build.sh          # build
scripts/run_demo.sh       # run the simulator and engine together
```

For the DPDK backend (Linux with libdpdk), build with
`scripts/build.sh -DT2T_WITH_DPDK=ON` and run `scripts/run_dpdk.sh`. This backend
has not yet been compiled or run.

Settings live in [`config/t2t.conf`](config/t2t.conf), and any of them can be
overridden on the command line.

## Project layout

```
apps/          engine, exchange simulator, replay tool
config/        configuration files
docs/          design documents
include/t2t/   headers, grouped by component
src/           implementations
scripts/       build, demo and Linux host tuning
```

## Documentation

- [High-level design](docs/HLD.md)
- [Low-level design](docs/LLD.md)

# Low-Level Design

## 1. SPSC queue (`concurrency/spsc_queue.hpp`)

A power-of-two ring with 64-bit indices. The producer writes `tail_` (release),
the consumer writes `head_` (release). Each side caches the other index, so the
shared line is read only when the ring appears full or empty. Indices sit on
separate 128-byte lines.

## 2. Transport (`net/`)

`Port::rx_burst` returns datagram views; `release` returns the buffers.

- **shm:** one POSIX segment holding two rings of 8,192 slots of 2 KiB.
- **dpdk:** one rx and one tx queue; frames are built and parsed in `headers.cpp`.
- **udp:** one non-blocking socket per channel, port = `base_port + channel`.

## 3. ITCH decoding (`proto/itch_decoder.hpp`)

Order messages share bytes 3..18 (tracking, timestamp, reference). One 16-byte
shuffle yields the timestamp and reference in host order. Add and replace have a
second 16-byte block holding shares, price and symbol or new reference.

## 4. Order table (`book/order_map.*`)

Linear probing, multiplicative hashing, backward-shift deletion (no tombstones).
Reference 0 marks an empty slot. Entry: reference, price, quantity, locate, side.

## 5. Price ladder (`book/price_ladder.*`)

2,048 one-cent levels around a base price, plus a 32-word occupancy bitmap.
Finding the next best level is a `clz` / `ctz` scan. When a new best price falls
outside the window the ladder recentres. Far and sub-penny prices live in a
`std::map`.

## 6. Arbitration (`feed/arbitrator.*`)

With `expected` the next sequence and a packet covering `[first, end)`:

| Condition | Action |
|-----------|--------|
| `end <= expected` | duplicate, drop |
| `first <= expected < end` | deliver from `expected`, then drain parked packets |
| `first > expected` | park in one of 2,048 slots |

Heartbeats carry the next sequence, which exposes loss at the tail.

## 7. Recovery state machine (`feed/feed_handler.*`)

```
            gap older than reorder_timeout
   Live ─────────────────────────────────▶ Retransmitting
    ▲                                        │        │
    │              hole filled               │        │ attempts exhausted
    └────────────────────────────────────────┘        │ or window overflow
    ▲                                                 ▼
    └──────────── snapshot verified ───────────── Recovering
```

Snapshot stream: `Begin{last_seq, count, request_id}`, `StockDirectory*`, `Order*`,
`End{last_seq, count, checksum}`, numbered from 1. A hole in it, a count or
checksum mismatch, or an image older than what is still parked causes a new
request. After loading, parked packets after `last_seq` are replayed.

The checksum is the XOR of a 64-bit hash of every live order, maintained
incrementally.

## 8. Strategy (`strategy/`)

Signal = EMA (weight 1/4) of five-level size imbalance, in permille. Buy at the
ask when signal and touch imbalance are positive beyond the threshold and the
microprice is above mid; sell symmetrically. Gated by spread, per-symbol
cooldown, one order in flight and a position cap.

## 9. Risk (`risk/`)

Checks in order: kill switch, sanity, quantity, notional, price collar,
worst-case position, self-trade, open orders, gross notional, rate limit (GCRA).
Passing reserves exposure; fills, cancels and rejects release it.

## 10. Order entry (`order/`, `session/`, `net/tcp.*`)

OUCH 4.2 over SoupBinTCP over TCP. The TCP implementation is user-space and runs
on the same `Port` as the market data, so the order path stays off the kernel.

- **TCP:** three-way handshake, cumulative ACK, peer window, timeout and
  triple-duplicate-ACK retransmission (go-back-N), FIN teardown. Out-of-order
  segments are dropped. No congestion control or TCP options.
- **SoupBinTCP:** login with requested sequence number, one-second heartbeats,
  15-second silence timeout, reconnect and replay. The server stores every
  sequenced message.
- **On DPDK** order segments are sent as Ethernet/IPv4/TCP frames with checksums.
  On shared memory the TCP segment is carried directly.

Orders are immediate-or-cancel. Token = `T2` + 12-digit client id. Order states:
`Free → PendingNew → Live → PendingCancel → Done`. An order raised while the
session is not logged in is rejected locally and its exposure released.

## 11. Latency measurement

The packet's receive cycle count travels with the update, intent and command.
The order thread records `now - rx` after a successful send into a log-linear
histogram (32 sub-buckets per power of two). This excludes NIC and wire time.

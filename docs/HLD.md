# High-Level Design

## Goal

Turn a market-data packet into a risk-checked order with low and predictable
latency, while keeping books correct when packets are lost.

## System context

```
 Exchange simulator                         Trading engine
 ┌──────────────────┐   feed A (ITCH) ──▶ ┌──────────────────────┐
 │ market generator │   feed B (ITCH) ──▶ │ feed → signal → risk │
 │ retransmit store │   snapshot      ──▶ │            ↓         │
 │ snapshot server  │ ◀── requests        │          order       │
 │ order matcher    │ ◀── OUCH/TCP ─────  │                      │
 │                  │ ──  OUCH replies ─▶ └──────────┬───────────┘
 └──────────────────┘                          FIX drop copy
```

## Threads

```
          BookUpdate        OrderIntent        OrderCommand
  [feed] ───────────▶ [signal] ───────▶ [risk] ───────────▶ [order]
                         ▲                 ▲                   │
                         └─── ExecReport ──┴──── ExecReport ───┘
```

| Thread | Owns | Does |
|--------|------|------|
| feed   | market-data port, arbitrator, books | receive, arbitrate, decode, update books, recover |
| signal | strategy state | compute imbalance and microprice, raise intents |
| risk   | exposure and limits | pre-trade checks, assign client order ids |
| order  | order-entry port, TCP and SoupBinTCP session, order table | encode OUCH, send, apply replies |

Every mutable structure has one owner. Threads communicate only through
single-producer single-consumer queues. The exceptions are the kill switch and
stale flag (atomics) and the symbol directory, written by the feed thread at
session start and read by the order thread.

## Design choices

| Choice | Reason | Cost |
|--------|--------|------|
| Poll-mode transport behind a `Port` interface | no interrupts or syscalls; backends are swappable | busy cores |
| Array price ladder | O(1) level update, cache friendly | fixed memory per symbol; far prices go to a map |
| Separate signal and risk threads | isolation and clear ownership | a cache-line transfer per hop |
| Conflate on full update queue | the feed never blocks | strategy may skip intermediate states |
| Never drop after risk reservation | exposure stays consistent | risk may spin briefly |
| Retransmit before snapshot | cheap for small gaps | extra state |

## Failure handling

| Event | Response |
|-------|----------|
| Loss on one line | the other line fills it; no visible effect |
| Loss on both lines | retransmission request, then snapshot; no new orders while books are stale |
| Corrupt or partial snapshot | rejected by count and checksum, requested again |
| Lost order-entry segment | TCP retransmission |
| Order session drops | reconnect, log in with next expected sequence, replay |
| Loss limit breached | kill switch |

## Memory

Books, the order table and the queues are allocated and pre-faulted at startup,
on huge pages where available. The normal hot path does not allocate. Allocation
can occur for prices outside a ladder window.

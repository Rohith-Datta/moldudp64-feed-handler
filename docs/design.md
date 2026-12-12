# Design Walkthrough & Concurrency Invariants

This document traces a packet through each subsystem of the feed handler and documents the concurrency invariants and operating limits.

## Component Verification Map

Run `make -j4 test` first to build all binaries under `build/`.

| Component | Command / File | Expected Behavior |
| :--- | :--- | :--- |
| **Framing** | `build/phase1_demo --truncated`, `src/moldudp64.cpp` | A valid first block followed by a truncated second block causes the entire datagram to be rejected before exposing any payload views. |
| **Sequencing** | `build/sequence_demo`, `src/sequencer.cpp` | Arrivals `100, 102, 102, 101` emit `100, 101, 102`; duplicate `102` occupies a single slot in the 64-position reorder window. |
| **Gap Recovery** | `build/recovery_demo lost` / `timeout`, `src/replay.cpp` | Receiving `102` exposes gap `101`; unavailable history leaves only `100` delivered and terminates cleanly after the retry deadline. |
| **Dual-Feed A/B** | `build/recovery_demo backup` / `both-lost` | A timely Feed B copy suppresses the unicast resend request; when both feeds drop an update, a unicast reply fills the sequence slot. |
| **Batched Ingress** | `make bench`, `src/ingress.hpp` | On 32-packet bursts, moving from batch 1 to batch 16 reduces direct receive calls from 32 to 2 per burst (`8,192 -> 512` total). |
| **Crash Recovery** | `sh tests/journal_test.sh build/journal_demo`, `src/journal.cpp` | After an injected torn write on sequence `102`, startup trims the partial tail, retains `100–101`, and resumes at `102`. A complete record with a bad CRC32 fails startup. |
| **Ring Backpressure** | `make sanitize`, `tests/ingress_test.cpp` | When all 128 SPSC slots are unread, the producer pauses reads until the consumer drains slots and advances `tail`. |

## Integrated Multicast & Restart Flow

Run `build/multicast_demo /tmp/feed-demo.journal` with a fresh path:
- Feed A and Feed B drop sequences `120–122`. Later arrivals are buffered in the reorder window, while durable commits hold until the gap closes.
- The synthetic exchange serves 20-byte unicast retransmission replies from its history buffer.
- Heartbeat and end-of-session packets advertise the final sequence boundary so trailing losses are detected even without subsequent data packets.
- Re-running the same command against `/tmp/feed-demo.journal` scans the existing journal, resumes at `next=148`, and issues zero new requests.

## Concurrency Invariants & Limits

- **SPSC Ring Memory Ordering**: The producer publishes `head` with `memory_order_release` so slot contents become visible to the consumer's `memory_order_acquire` load. The consumer publishes `tail` with `memory_order_release` so the producer never overwrites an unread slot.
- **Backpressure vs. Kernel Drops**: A full ring stops user-space reads. Because UDP senders are independent, sustained bursts exceeding ring + kernel socket buffer capacity can drop packets in the kernel, which sequence recovery handles.
- **Bounded Reorder Window**: An arrival at distance `>= 64` beyond the expected sequence exceeds the reorder window and stops processing rather than skipping a gap.
- **Journal Scope**: Startup linearly scans and CRC32-verifies records from the beginning of the file. Process-crash tests validate torn appends; power-loss filesystem recovery and downstream consumer idempotence are outside the scope of this single-host journal.

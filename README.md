# MoldUDP64 Market Data Feed Handler

A C++20 market data receiver implementing the **MoldUDP64** framing protocol over redundant **Linux UDP multicast** feeds (Feed A + Feed B), with `epoll` + `recvmmsg` batched ingress, a lock-free SPSC ring buffer, bounded in-order sequencing, unicast gap recovery, and a crash-safe CRC32 journal.

![Resend counts and modeled p99 latency for immediate and delayed recovery on one or two feeds](docs/recovery-policies.png)

## Features

### Pipeline Stages
| Stage | Module | Description |
|-------|--------|-------------|
| **Receive** | `src/ingress.cpp`, `src/udp_socket.cpp` | Linux `epoll` + `recvmmsg` (up to 16 datagrams/call) writing into a fixed 128-slot SPSC ring with backpressure |
| **Decode** | `src/moldudp64.cpp`, `src/request.hpp` | Big-endian 20-byte MoldUDP64 header & length-prefixed block validation with zero-copy borrowed payload views, heartbeats, and end-of-session markers |
| **Sequence** | `src/sequencer.cpp` | Bounded 64-position reorder window, duplicate suppression, and contiguous in-order delivery |
| **Recover** | `src/replay.cpp` | Dual-feed A/B arbitration, configurable grace-period wait vs immediate unicast 20-byte resend requests, explicit retry and timeout |
| **Commit** | `src/journal.cpp` | Append-only binary journal (`length + sequence + payload + CRC32`) with `fdatasync`, torn-write truncation, and restart recovery |

### Systems & Concurrency Design
- **Dedicated Producer / Consumer**: Network ingress and journal commit run on separate threads using acquire/release atomics on the 128-slot SPSC ring.
- **Zero-Allocation Hot Path (Ingress/Framing)**: Preallocated slab slots and borrowed payload views on valid datagrams; explicit bounds checks reject truncated or oversize packets before exposing messages.
- **Fault Tolerance**: Handles seeded packet drops, burst loss, reverse-order arrivals, redundant copies, unavailable retransmissions, and mid-write process crashes.

## Benchmarks

### Recovery Policy Comparison (120 Deterministic Replay Scenarios)
| Policy | Resend Requests | Modeled p99 Gap Recovery | Modeled p99 Delivery |
|--------|----------------:|-------------------------:|---------------------:|
| **Feed A, immediate** | 120 | 8 µs | 13 µs |
| **Feed A, 7 µs wait** | 85 | 15 µs | 20 µs |
| **Feeds A+B, immediate** | 120 | 8 µs | 13 µs |
| **Feeds A+B, 7 µs wait** | **50 (-41.2%)** | 15 µs | 20 µs |

### Receive Path Throughput & Latency (Linux Loopback, 8,192-Packet Bursts)
| Receive Path | Batch Size | Throughput (pkt/s) | Successful `recvmmsg` Calls | p50 (µs) | p99 (µs) | p99.9 (µs) |
|--------------|-----------:|-------------------:|----------------------------:|---------:|---------:|-----------:|
| `direct` | 1 | 453,937 | 8,192 | 31.5 | 144.5 | 340.1 |
| **`direct`** | **16** | **569,538** | **512** | **27.6** | **123.1** | **321.7** |
| `spsc` | 1 | 283,498 | 8,192 | 50.0 | 190.4 | 268.2 |
| `spsc` | 16 | 455,180 | 1,344 | 27.3 | 166.3 | 320.6 |

Full methodology, hardware details, and reproduction commands are in [docs/benchmarks.md](docs/benchmarks.md).

## Repository Structure

```text
├── src/                                # Core C++20 feed handler library
│   ├── moldudp64.hpp / moldudp64.cpp   # Big-endian MoldUDP64 parser, encoder & payload views
│   ├── request.hpp                     # 20-byte unicast retransmission request framing
│   ├── udp_socket.hpp / udp_socket.cpp # Linux UDP multicast & unicast socket wrappers
│   ├── ingress.hpp / ingress.cpp       # epoll + recvmmsg batched ingress & 128-slot SPSC ring
│   ├── sequencer.hpp / sequencer.cpp   # 64-slot bounded reorder window & deduplication
│   ├── replay.hpp / replay.cpp         # Dual-feed A/B recovery state machine & event clock
│   └── journal.hpp / journal.cpp       # CRC32 append-only journal & crash-restart scanner
│
├── apps/                               # End-to-end executable demos
│   ├── multicast_demo.cpp              # Full dual-feed multicast + unicast recovery + journal demo
│   ├── phase1_demo.cpp                 # Loopback UDP framing & truncation rejection demo
│   ├── sequence_demo.cpp               # Out-of-order & duplicate sequence ordering demo
│   ├── recovery_demo.cpp               # Lost, timeout, backup-feed & both-lost recovery modes
│   └── journal_demo.cpp                # Crash-injection & restart-resume verification tool
│
├── tests/                              # Unit, mutation, fuzz & shell integration tests
│   ├── protocol_test.cpp               # MoldUDP64 framing & truncated-prefix checks
│   ├── sequencer_test.cpp              # 256 shuffled streams with duplicates & window bounds
│   ├── ingress_test.cpp                # Ring ownership, full-ring backpressure & slot reuse
│   ├── parser_mutation.cpp             # 10,000 deterministic seeded parser mutations
│   ├── fuzz_parser.cpp                 # Clang libFuzzer harness
│   ├── recovery_gtest.cpp              # Optional GoogleTest recovery suite
│   ├── multicast.sh                    # Dual-feed multicast & restart integration test
│   ├── journal_test.sh                 # Crash, resume & corruption detection test
│   └── demo_test.sh                    # Loopback UDP framing test
│
├── benchmarks/                         # Replay & loopback transport benchmark drivers
│   ├── replay_benchmark.cpp            # 120-scenario recovery policy benchmark
│   ├── transport_benchmark.cpp         # Direct vs SPSC loopback batch-size benchmark
│   └── parser_benchmark.cpp            # Optional Google Benchmark parser microbenchmark
│
├── scripts/
│   ├── plot_replay.py                  # Regenerates docs/recovery-policies.png from CSV
│   └── summarize.py                    # Computes per-configuration medians from transport CSV
│
├── results/                            # Captured benchmark CSVs & sanitizer/test logs
│   ├── replay.csv
│   ├── transport.csv
│   ├── tests.txt
│   ├── sanitizers.txt
│   └── tsan.txt
│
├── docs/
│   ├── benchmarks.md                   # Benchmark methodology & hardware environment
│   ├── design.md                       # Component walkthrough, concurrency invariants & limits
│   └── recovery-policies.png
│
├── .github/workflows/checks.yml        # GitHub Actions CI (Make, ASan/UBSan, TSan, fuzz, CMake)
├── CMakeLists.txt
├── Makefile
└── LICENSE
```

## Getting Started

### Prerequisites
- **Linux** (or Ubuntu under WSL2) with IPv4 multicast on loopback
- **C++20 compiler** (GCC 12+ or Clang 15+), **GNU Make**, and **Python 3**
- Optional: **CMake**, **Clang** (for `libFuzzer`), `libgtest-dev`, `libbenchmark-dev`

### Build, Test & Benchmark
```bash
# Build and run the full test suite (unit, mutation, multicast, journal crash/resume)
make -j4 test

# Run replay and loopback transport benchmarks
make bench

# Run end-to-end demos (UDP framing, recovery modes, dual-feed multicast, journal crash/restart)
make demo
```

### Sanitizers, Fuzzing & CMake
```bash
make -j4 sanitize     # AddressSanitizer + UndefinedBehaviorSanitizer
make -j4 tsan         # ThreadSanitizer on threaded multicast & restart path
make fuzz-smoke       # Clang libFuzzer (10,000 coverage-guided runs)

# Optional CMake build (add -DGOOGLE_TOOLS=ON if GTest/GBenchmark are installed)
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake -j4
ctest --test-dir build/cmake --output-on-failure
```

## Scope & Documentation

The exchange, payloads, 10-byte session ID, and starting sequence are synthetic, with a 2,048-byte datagram limit. Oversize packets, reorder-window overflow, unrecoverable gaps, and journal checksum corruption halt processing cleanly.

- [Design & Concurrency Invariants](docs/design.md) — End-to-end component walkthrough, atomic ring protocol, and design limits
- [Benchmark Methodology & Results](docs/benchmarks.md) — Replay trace definitions, loopback measurement setup, and reproduction steps
- Released under the [MIT License](LICENSE).

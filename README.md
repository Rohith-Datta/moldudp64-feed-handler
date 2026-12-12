# MoldUDP64 Market Data Feed Handler

A C++20 market data receiver for **MoldUDP64** over dual **Linux UDP multicast** feeds (Feed A and Feed B). It reads packets in batches with `epoll` and `recvmmsg`, passes them through a lock-free SPSC ring, reorders updates in a fixed window, requests missing sequences over unicast, and writes them to a CRC32 journal.

![Recovery policy comparison](docs/recovery-policies.png)

## How It Works

| Stage | Files | Role |
|-------|-------|------|
| **Receive** | `src/ingress.cpp`, `src/udp_socket.cpp` | `epoll` + `recvmmsg` (up to 16 packets per call) into a 128-slot SPSC ring |
| **Parse** | `src/moldudp64.cpp`, `src/request.hpp` | Validates the 20-byte big-endian header and message blocks; handles heartbeats and end-of-session |
| **Order** | `src/sequencer.cpp` | 64-slot reorder window that drops duplicates and releases contiguous sequences |
| **Recover** | `src/replay.cpp` | Uses Feed B to cover Feed A drops; sends 20-byte unicast resend requests with retries and timeouts |
| **Journal** | `src/journal.cpp` | Appends `length + seq + payload + CRC32` with `fdatasync`; trims torn writes on restart |

The network reader and journal writer run on separate threads using acquire/release atomics on the SPSC ring. Ingress and parsing use preallocated buffers and borrowed views.

## Results

### Recovery Policy (120 Replay Scenarios)

| Policy | Resend Requests | p99 Gap Recovery | p99 Delivery |
|--------|----------------:|-----------------:|-------------:|
| Feed A, immediate | 120 | 8 µs | 13 µs |
| Feed A, 7 µs wait | 85 | 15 µs | 20 µs |
| Feeds A+B, immediate | 120 | 8 µs | 13 µs |
| **Feeds A+B, 7 µs wait** | **50 (-41.2%)** | 15 µs | 20 µs |

### Loopback Receive Path (8,192-Packet Bursts)

| Path | Batch | Throughput (pkt/s) | `recvmmsg` Calls | p50 (µs) | p99 (µs) | p99.9 (µs) |
|------|------:|-------------------:|-----------------:|---------:|---------:|-----------:|
| `direct` | 1 | 453,937 | 8,192 | 31.5 | 144.5 | 340.1 |
| **`direct`** | **16** | **569,538** | **512** | **27.6** | **123.1** | **321.7** |
| `spsc` | 1 | 283,498 | 8,192 | 50.0 | 190.4 | 268.2 |
| `spsc` | 16 | 455,180 | 1,344 | 27.3 | 166.3 | 320.6 |

See [docs/benchmarks.md](docs/benchmarks.md) for machine details and reproduction steps.

## Repository Structure

```text
├── src/
│   ├── moldudp64.hpp / moldudp64.cpp   # MoldUDP64 parser & encoder
│   ├── request.hpp                     # Unicast resend request header
│   ├── udp_socket.hpp / udp_socket.cpp # Linux UDP multicast/unicast sockets
│   ├── ingress.hpp / ingress.cpp       # epoll + recvmmsg & 128-slot SPSC ring
│   ├── sequencer.hpp / sequencer.cpp   # 64-slot reorder window
│   ├── replay.hpp / replay.cpp         # Dual-feed recovery & event clock
│   └── journal.hpp / journal.cpp       # CRC32 append-only journal
├── apps/
│   ├── multicast_demo.cpp              # Dual-feed multicast + recovery + journal demo
│   ├── phase1_demo.cpp                 # Loopback UDP framing demo
│   ├── sequence_demo.cpp               # Out-of-order & duplicate demo
│   ├── recovery_demo.cpp               # Drop, timeout & backup-feed demos
│   └── journal_demo.cpp                # Crash & restart demo
├── tests/
│   ├── protocol_test.cpp               # Framing & truncated packet checks
│   ├── sequencer_test.cpp              # 256 shuffled streams with duplicates
│   ├── ingress_test.cpp                # Ring backpressure & slot reuse
│   ├── parser_mutation.cpp             # 10,000 seeded parser mutations
│   ├── fuzz_parser.cpp                 # libFuzzer harness
│   ├── recovery_gtest.cpp              # GoogleTest recovery suite
│   ├── multicast.sh                    # Multicast & restart integration test
│   ├── journal_test.sh                 # Crash, resume & corruption test
│   └── demo_test.sh                    # Loopback UDP test
├── benchmarks/
│   ├── replay_benchmark.cpp
│   ├── transport_benchmark.cpp
│   └── parser_benchmark.cpp
├── scripts/
│   ├── plot_replay.py
│   └── summarize.py
├── results/                            # Saved CSVs and test/sanitizer logs
├── docs/
│   ├── benchmarks.md
│   ├── design.md
│   └── recovery-policies.png
├── .github/workflows/checks.yml
├── CMakeLists.txt
├── Makefile
└── LICENSE
```

## Build & Run

Requires **Linux** (or WSL2 Ubuntu) with a C++20 compiler, GNU Make, and Python 3.

```bash
# Run unit, mutation, multicast, and journal tests
make -j4 test

# Run replay and loopback benchmarks
make bench

# Run all end-to-end demos
make demo
```

### Sanitizers, Fuzzing & CMake

```bash
make -j4 sanitize     # ASan + UBSan
make -j4 tsan         # ThreadSanitizer
make fuzz-smoke       # Clang libFuzzer (10,000 runs)

# Optional CMake build (add -DGOOGLE_TOOLS=ON for GTest/GBenchmark)
cmake -S . -B build/cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/cmake -j4
ctest --test-dir build/cmake --output-on-failure
```

## Docs

- [Design & Concurrency Notes](docs/design.md)
- [Benchmark Details](docs/benchmarks.md)
- [MIT License](LICENSE)

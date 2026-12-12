# Benchmark notebook

## Recovery policy on identical replay traces

Every configuration replays 40 late-A, 40 late-B and 40 both-lost scenarios. Each trace publishes sequences 100–103 at simulated times 0, 5, 10 and 11 µs. Receiving 102 exposes the missing 101. A redundant copy, when available, arrives at 12–18 µs. A request takes 8 µs to produce a response. Arrivals at the wait deadline are processed before the timer fires. Each successful trial verifies all four sequence numbers and payloads.

The harness counts requests and records the duration from first evidence of a gap until closure. Delivery delay runs from simulated publication to ordered release. Percentiles use nearest rank across all applicable observations. There are 480 delivery samples and 120 gap samples per configuration. Clean delivery refers to update 100. The three remaining updates arrive late or wait behind the gap. The replay CSV includes p99 for each subset and requests per gap.

**Where the 41.2% comes from.** At a fixed 7 µs grace period, 35 late-A traces avoid a request. With B enabled, another 35 late-B traces do the same. The five later copies in each group miss the deadline. The 40 both-lost traces still need repair. That changes the count from 85 to 50. Change the delay distribution or resend round trip and the balance can change.

## Receive path on Linux loopback

GCC 14.2.0, C++20, -O2, Linux 6.18.64 x86-64, virtualized AMD EPYC 7763. A single sender emits 8,192 pre-encoded 36-byte UDP payloads per trial. Each burst of 32 must drain before the next starts. There is one warm-up per configuration and five recorded trials per configuration, in rotating order. CPU affinity and frequency were unmanaged.

Throughput spans the first send through the final ordered decode. Latency starts immediately before each send and ends after validation in the consuming thread. Sending, userspace scheduling and queueing contribute to the timings. Encoding and disk I/O are outside the interval. The direct path sends and drains on one thread. The SPSC path can receive while the main thread is sending. Both paths use the same slab storage. The successful-read count covers nonempty recvmmsg calls.

| Receive path | Batch | Packets/s | Successful reads | p50 (µs) | p99 (µs) | p99.9 (µs) |
|---|---:|---:|---:|---:|---:|---:|
| direct | 1 | 453,937 | 8,192 | 31.5 | 144.5 | 340.1 |
| direct | 16 | 569,538 | 512 | 27.6 | 123.1 | 321.7 |
| spsc | 1 | 283,498 | 8,192 | 50.0 | 190.4 | 268.2 |
| spsc | 16 | 455,180 | 1,344 | 27.3 | 166.3 | 320.6 |

Each cell is the median of five per-trial statistics. Quantiles within each trial use nearest rank. The fastest median in this run came from direct batching. The extra receive thread had scheduling and handoff costs, and could also drain the socket before a full batch accumulated. These results characterize this synthetic burst workload. Production NIC latency requires hardware measurements.

## Reproduce

```sh
make -j4 all
build/replay_benchmark > /tmp/replay.csv
diff -u results/replay.csv /tmp/replay.csv
build/transport_benchmark > /tmp/transport.csv
python3 scripts/summarize.py /tmp/transport.csv
```

To profile system costs on a Linux host with perf counters enabled, run `perf stat -e cycles,instructions,context-switches build/transport_benchmark`. No hardware-counter data was used in the reported comparison. To redraw the README chart after replacing the replay CSV, run `python3 scripts/plot_replay.py` with matplotlib installed.

"""Summarize the five measured trials per path from the transport CSV."""
import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path

path = Path(sys.argv[1]) if len(sys.argv) > 1 else Path("results/transport.csv")
groups = defaultdict(list)
with path.open() as source:
    for row in csv.DictReader(source):
        groups[row["path"], int(row["batch"])].append(row)

print("| Receive path | Batch | Packets/s | Successful reads | p50 (µs) | p99 (µs) | p99.9 (µs) |")
print("|---|---:|---:|---:|---:|---:|---:|")
for (mode, batch), trials in sorted(groups.items()):
    def median(column):
        return statistics.median(int(row[column]) for row in trials)
    print(f"| {mode} | {batch} | {median('packets_per_s'):,} | {median('successful_reads'):,} | "
          f"{median('p50_ns') / 1000:.1f} | {median('p99_ns') / 1000:.1f} | "
          f"{median('p999_ns') / 1000:.1f} |")

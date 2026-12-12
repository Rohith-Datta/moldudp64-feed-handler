"""Regenerate the README figure. Optional dependency: matplotlib."""
import csv
from pathlib import Path
import matplotlib.pyplot as plt

root = Path(__file__).resolve().parents[1]
with (root / "results/replay.csv").open() as f:
    rows = list(csv.DictReader(f))
fig, axes = plt.subplots(1, 2, figsize=(8.6, 3.6), layout="constrained")
for axis, key, title in zip(axes, ["requests", "p99_delivery_us"],
                            ["Resend requests", "p99 delivery delay (µs)"]):
    for offset, policy, label, color in [(-0.18, "immediate", "Immediate", "#36556f"),
                                         (0.18, "wait", "7 µs wait", "#138779")]:
        values = [int(r[key]) for r in rows if r["policy"] == policy]
        bars = axis.bar([offset, 1 + offset], values, width=0.34, color=color, label=label)
        axis.bar_label(bars, padding=3)
    axis.set_xticks([0, 1], ["Feed A", "Feeds A + B"])
    axis.set_ylim(0, max(int(r[key]) for r in rows) * 1.28)
    axis.set_title(title, loc="left")
    axis.spines[["right", "top"]].set_visible(False)
fig.legend(*axes[0].get_legend_handles_labels(), loc="outside lower center", ncols=2, frameon=False)
fig.savefig(root / "docs/recovery-policies.png", dpi=160)

#!/usr/bin/env python3

from pathlib import Path

import matplotlib

matplotlib.use("Agg")

import matplotlib.pyplot as plt
import numpy as np
import pandas as pd


ROOT = Path(__file__).resolve().parent
RESULTS = ROOT / "results"
FIGURES = RESULTS / "figures"

FIGURES.mkdir(parents=True, exist_ok=True)

SIZES = [16, 64, 256, 512, 1024]
PROFILES = ["O0", "O2"]

plt.rcParams.update({
    "font.size": 11,
    "axes.titlesize": 15,
    "axes.labelsize": 12,
    "figure.dpi": 120,
    "savefig.dpi": 300,
    "axes.spines.top": False,
    "axes.spines.right": False,
})


def load_results(kind):
    frames = []

    for profile in PROFILES:
        path = RESULTS / f"{kind}_{profile}.csv"

        df = pd.read_csv(path)
        df["profile"] = profile

        if len(df) != 15:
            raise ValueError(
                f"Unexpected row count: {path}"
            )

        if df.duplicated(
            ["message_size_bytes", "run"]
        ).any():
            raise ValueError(
                f"Duplicate experiment: {path}"
            )

        if set(df["message_size_bytes"]) != set(SIZES):
            raise ValueError(
                f"Unexpected message sizes: {path}"
            )

        counts = df.groupby("message_size_bytes").size()

        if not counts.eq(3).all():
            raise ValueError(
                f"Missing experiment repetition: {path}"
            )

        if not df["delivery_rate_pct"].eq(100).all():
            raise ValueError(
                f"Delivery failure: {path}"
            )

        frames.append(df)

    return pd.concat(frames, ignore_index=True)


def summarize(df, metric, profile):
    return (
        df[df["profile"] == profile]
        .groupby("message_size_bytes")[metric]
        .agg(["mean", "std"])
        .reindex(SIZES)
    )


def save_figure(fig, filename):
    fig.tight_layout()

    for extension in ["png", "svg"]:
        path = FIGURES / f"{filename}.{extension}"

        fig.savefig(
            path,
            bbox_inches="tight",
            facecolor="white"
        )

        print(f"[PASS] Saved {path.name}")

    plt.close(fig)


def comparison_plot(
    df,
    metric,
    title,
    ylabel,
    filename,
    scale=1.0
):
    fig, ax = plt.subplots(figsize=(9, 5.2))

    x = np.arange(len(SIZES))
    width = 0.34

    for index, profile in enumerate(PROFILES):

        stats = summarize(df, metric, profile)

        position = x + (index - 0.5) * width

        ax.bar(
            position,
            stats["mean"] / scale,
            width,
            yerr=stats["std"] / scale,
            capsize=4,
            label=f"-{profile}"
        )

    ax.set_title(title, pad=15)
    ax.set_xlabel("Message payload size (bytes)")
    ax.set_ylabel(ylabel)

    ax.set_xticks(x)
    ax.set_xticklabels(SIZES)

    ax.set_ylim(bottom=0)

    ax.grid(
        axis="y",
        alpha=0.2,
        linestyle="--"
    )

    ax.set_axisbelow(True)
    ax.legend(frameon=False)

    save_figure(fig, filename)


latency = load_results("latency")
throughput = load_results("throughput")


comparison_plot(
    latency,
    "mean_us",
    "Mean End-to-End Message Latency",
    "Latency (microseconds)",
    "01_mean_latency"
)

comparison_plot(
    latency,
    "p95_us",
    "Mean of Run-Level P95 Latency",
    "Latency (microseconds)",
    "02_p95_latency"
)

comparison_plot(
    latency,
    "p99_us",
    "Mean of Run-Level P99 Latency",
    "Latency (microseconds)",
    "03_p99_latency"
)

comparison_plot(
    throughput,
    "messages_per_second",
    "Message Throughput",
    "Throughput (million messages/s)",
    "04_message_throughput",
    scale=1_000_000
)

comparison_plot(
    throughput,
    "payload_mib_per_second",
    "Payload Transfer Rate",
    "Payload throughput (MiB/s)",
    "05_payload_throughput"
)


# Optimization speedup.

baseline = summarize(
    throughput,
    "messages_per_second",
    "O0"
)["mean"]

optimized = summarize(
    throughput,
    "messages_per_second",
    "O2"
)["mean"]

speedup = optimized / baseline

fig, ax = plt.subplots(figsize=(9, 5.2))

bars = ax.bar(
    [str(size) for size in SIZES],
    speedup
)

ax.axhline(
    1.0,
    linestyle="--",
    label="Baseline (1x)"
)

ax.bar_label(
    bars,
    labels=[f"{value:.2f}x" for value in speedup],
    padding=5
)

ax.set_title(
    "Throughput Speedup with -O2",
    pad=15
)

ax.set_xlabel("Message payload size (bytes)")
ax.set_ylabel("Speedup factor")
ax.set_ylim(0, max(speedup) * 1.2)

ax.grid(
    axis="y",
    alpha=0.2,
    linestyle="--"
)

ax.set_axisbelow(True)
ax.legend(frameon=False)

save_figure(
    fig,
    "06_optimization_speedup"
)


# Export summary tables.

summary_rows = []

for size in SIZES:

    row = {"message_size_bytes": size}

    for profile in PROFILES:

        l = latency[
            (latency["profile"] == profile)
            & (latency["message_size_bytes"] == size)
        ]

        t = throughput[
            (throughput["profile"] == profile)
            & (throughput["message_size_bytes"] == size)
        ]

        row[f"{profile}_mean_latency_us"] = (
            l["mean_us"].mean()
        )

        row[f"{profile}_mean_p95_us"] = (
            l["p95_us"].mean()
        )

        row[f"{profile}_mean_p99_us"] = (
            l["p99_us"].mean()
        )

        row[f"{profile}_messages_per_second"] = (
            t["messages_per_second"].mean()
        )

        row[f"{profile}_payload_mib_per_second"] = (
            t["payload_mib_per_second"].mean()
        )

    row["latency_reduction_pct"] = (
        100 * (
            1 - row["O2_mean_latency_us"]
            / row["O0_mean_latency_us"]
        )
    )

    row["throughput_speedup"] = (
        row["O2_messages_per_second"]
        / row["O0_messages_per_second"]
    )

    summary_rows.append(row)

summary = pd.DataFrame(summary_rows)

summary.to_csv(
    RESULTS / "benchmark_summary.csv",
    index=False,
    float_format="%.6f"
)

print()
print("[PASS] Benchmark summary saved.")
print("[PASS] All performance figures generated.")

#!/usr/bin/env python3
"""
Generate publication-quality graphs from allocator shootout results.

Usage:
    python plot_allocator_experiment.py
    python plot_allocator_experiment.py --input results/allocator_shootout.json --output-dir graphs/
"""

import argparse
import json
import sys
from pathlib import Path

import matplotlib.pyplot as plt
import matplotlib.ticker as ticker
import numpy as np

SCRIPT_DIR = Path(__file__).resolve().parent

# Color palette: blue shades for C, red/orange shades for Java
C_COLORS = ["#2196F3", "#1565C0", "#0D47A1", "#42A5F5"]
JAVA_COLORS = ["#E53935", "#F57C00", "#7B1FA2", "#00897B"]

C_LABELS = ["C (system malloc)", "C (tcmalloc)", "C (mimalloc)", "C (jemalloc)"]
JAVA_LABELS = ["Java (G1GC)", "Java (SerialGC)", "Java (ParallelGC)", "Java (ZGC)"]


def load_results(path: Path) -> dict:
    with open(path) as f:
        return json.load(f)


def get_config_data(results: dict, labels: list[str]):
    """Extract median, stdev, and raw values for a list of config labels."""
    medians, stdevs, rss_medians, rss_stdevs = [], [], [], []
    valid_labels = []
    for label in labels:
        data = results.get("results", {}).get(label)
        if not data or data.get("skipped") or not data.get("times_ms"):
            continue
        valid_labels.append(label)
        medians.append(data.get("times_ms_median", 0))
        stdevs.append(data.get("times_ms_stdev", 0))
        rss_medians.append(data.get("peak_rss_bytes_median", 0) / (1024 * 1024))
        rss_stdevs.append(data.get("peak_rss_bytes_stdev", 0) / (1024 * 1024))
    return valid_labels, medians, stdevs, rss_medians, rss_stdevs


def short_label(label: str) -> str:
    """Shorten label for graph display."""
    return label.replace("C (", "").replace("Java (", "").replace(")", "").replace("system ", "sys ")


def plot_execution_time(results: dict, output_dir: Path):
    """Bar chart: execution time for all configs with error bars."""
    c_labels, c_med, c_std, _, _ = get_config_data(results, C_LABELS)
    j_labels, j_med, j_std, _, _ = get_config_data(results, JAVA_LABELS)

    all_labels = c_labels + j_labels
    all_medians = c_med + j_med
    all_stdevs = c_std + j_std
    n_c = len(c_labels)
    n_j = len(j_labels)
    colors = C_COLORS[:n_c] + JAVA_COLORS[:n_j]

    if not all_labels:
        print("No data for execution time graph")
        return

    fig, ax = plt.subplots(figsize=(10, 6))
    x = np.arange(len(all_labels))
    bars = ax.bar(x, all_medians, yerr=all_stdevs, capsize=4,
                  color=colors, edgecolor="black", linewidth=0.5)

    # Add value labels on bars
    for bar, med in zip(bars, all_medians):
        ax.text(bar.get_x() + bar.get_width() / 2, bar.get_height() + max(all_medians) * 0.01,
                f"{med:.0f}", ha="center", va="bottom", fontsize=9, fontweight="bold")

    # Visual separator between C and Java groups
    if n_c > 0 and n_j > 0:
        ax.axvline(x=n_c - 0.5, color="gray", linestyle="--", alpha=0.5)
        # Group labels
        ax.text(n_c / 2 - 0.5, ax.get_ylim()[1] * 0.95,
                "Explicit MM", ha="center", fontsize=11, fontstyle="italic", alpha=0.7)
        ax.text(n_c + n_j / 2 - 0.5, ax.get_ylim()[1] * 0.95,
                "Garbage Collection", ha="center", fontsize=11, fontstyle="italic", alpha=0.7)

    ax.set_xlabel("Configuration", fontsize=12)
    ax.set_ylabel("Execution Time (ms)", fontsize=12)
    ax.set_title("luindex: Explicit Memory Management vs Garbage Collection", fontsize=14)
    ax.set_xticks(x)
    ax.set_xticklabels([short_label(l) for l in all_labels], rotation=30, ha="right", fontsize=10)
    ax.grid(axis="y", alpha=0.3)
    ax.set_axisbelow(True)

    plt.tight_layout()
    out = output_dir / "execution_time.png"
    plt.savefig(out, dpi=150, bbox_inches="tight")
    plt.close()
    print(f"Saved: {out}")


def plot_peak_rss(results: dict, output_dir: Path):
    """Bar chart: peak RSS for all configs."""
    c_labels, _, _, c_rss, c_rss_std = get_config_data(results, C_LABELS)
    j_labels, _, _, j_rss, j_rss_std = get_config_data(results, JAVA_LABELS)

    all_labels = c_labels + j_labels
    all_rss = c_rss + j_rss
    all_rss_std = c_rss_std + j_rss_std
    n_c = len(c_labels)
    n_j = len(j_labels)
    colors = C_COLORS[:n_c] + JAVA_COLORS[:n_j]

    if not all_labels:
        print("No data for RSS graph")
        return

    fig, ax = plt.subplots(figsize=(10, 6))
    x = np.arange(len(all_labels))
    bars = ax.bar(x, all_rss, yerr=all_rss_std, capsize=4,
                  color=colors, edgecolor="black", linewidth=0.5)

    for bar, rss in zip(bars, all_rss):
        ax.text(bar.get_x() + bar.get_width() / 2, bar.get_height() + max(all_rss) * 0.01,
                f"{rss:.1f}", ha="center", va="bottom", fontsize=9, fontweight="bold")

    if n_c > 0 and n_j > 0:
        ax.axvline(x=n_c - 0.5, color="gray", linestyle="--", alpha=0.5)

    ax.set_xlabel("Configuration", fontsize=12)
    ax.set_ylabel("Peak RSS (MB)", fontsize=12)
    ax.set_title("luindex: Peak Memory Usage", fontsize=14)
    ax.set_xticks(x)
    ax.set_xticklabels([short_label(l) for l in all_labels], rotation=30, ha="right", fontsize=10)
    ax.grid(axis="y", alpha=0.3)
    ax.set_axisbelow(True)

    plt.tight_layout()
    out = output_dir / "peak_rss.png"
    plt.savefig(out, dpi=150, bbox_inches="tight")
    plt.close()
    print(f"Saved: {out}")


def plot_normalized(results: dict, output_dir: Path):
    """Normalized performance: everything relative to C system malloc = 1.0x."""
    c_labels, c_med, c_std, c_rss, _ = get_config_data(results, C_LABELS)
    j_labels, j_med, j_std, j_rss, _ = get_config_data(results, JAVA_LABELS)

    # Baseline = C system malloc
    if not c_med:
        print("No C baseline for normalized graph")
        return
    baseline_time = c_med[0]
    baseline_rss = c_rss[0] if c_rss[0] > 0 else 1

    all_labels = c_labels + j_labels
    all_med = c_med + j_med
    all_rss = c_rss + j_rss
    n_c = len(c_labels)
    n_j = len(j_labels)
    colors = C_COLORS[:n_c] + JAVA_COLORS[:n_j]

    norm_time = [t / baseline_time if baseline_time > 0 else 0 for t in all_med]
    norm_rss = [r / baseline_rss for r in all_rss]

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(14, 6))
    x = np.arange(len(all_labels))
    width = 0.6

    # Normalized time
    bars1 = ax1.bar(x, norm_time, width, color=colors, edgecolor="black", linewidth=0.5)
    ax1.axhline(y=1.0, color="black", linestyle="-", alpha=0.3, linewidth=1)
    for bar, val in zip(bars1, norm_time):
        ax1.text(bar.get_x() + bar.get_width() / 2, bar.get_height() + 0.02,
                 f"{val:.2f}x", ha="center", va="bottom", fontsize=9, fontweight="bold")
    ax1.set_ylabel("Normalized Time (1.0 = sys malloc)", fontsize=11)
    ax1.set_title("Execution Time (normalized)", fontsize=13)
    ax1.set_xticks(x)
    ax1.set_xticklabels([short_label(l) for l in all_labels], rotation=30, ha="right", fontsize=10)
    ax1.grid(axis="y", alpha=0.3)
    ax1.set_axisbelow(True)
    if n_c > 0 and n_j > 0:
        ax1.axvline(x=n_c - 0.5, color="gray", linestyle="--", alpha=0.5)

    # Normalized RSS
    bars2 = ax2.bar(x, norm_rss, width, color=colors, edgecolor="black", linewidth=0.5)
    ax2.axhline(y=1.0, color="black", linestyle="-", alpha=0.3, linewidth=1)
    for bar, val in zip(bars2, norm_rss):
        ax2.text(bar.get_x() + bar.get_width() / 2, bar.get_height() + 0.02,
                 f"{val:.2f}x", ha="center", va="bottom", fontsize=9, fontweight="bold")
    ax2.set_ylabel("Normalized RSS (1.0 = sys malloc)", fontsize=11)
    ax2.set_title("Peak Memory (normalized)", fontsize=13)
    ax2.set_xticks(x)
    ax2.set_xticklabels([short_label(l) for l in all_labels], rotation=30, ha="right", fontsize=10)
    ax2.grid(axis="y", alpha=0.3)
    ax2.set_axisbelow(True)
    if n_c > 0 and n_j > 0:
        ax2.axvline(x=n_c - 0.5, color="gray", linestyle="--", alpha=0.5)

    plt.suptitle("luindex: Normalized to C System Malloc Baseline", fontsize=14, y=1.02)
    plt.tight_layout()
    out = output_dir / "normalized_comparison.png"
    plt.savefig(out, dpi=150, bbox_inches="tight")
    plt.close()
    print(f"Saved: {out}")


def main():
    parser = argparse.ArgumentParser(description="Plot allocator shootout results")
    parser.add_argument("--input", default=None, help="Input JSON file")
    parser.add_argument("--output-dir", default=None, help="Output directory for graphs")
    args = parser.parse_args()

    if args.input is None:
        args.input = str(SCRIPT_DIR / "results" / "allocator_shootout.json")
    if args.output_dir is None:
        args.output_dir = str(SCRIPT_DIR / "graphs" / "allocator_shootout")

    input_path = Path(args.input)
    output_dir = Path(args.output_dir)

    if not input_path.exists():
        print(f"Error: {input_path} not found. Run run_allocator_experiment.py first.")
        sys.exit(1)

    output_dir.mkdir(parents=True, exist_ok=True)
    results = load_results(input_path)

    meta = results.get("metadata", {})
    print(f"Plotting results from {meta.get('date', '?')}")
    print(f"Benchmark: {meta.get('benchmark', '?')}, size: {meta.get('size', '?')}, "
          f"runs: {meta.get('runs', '?')}")
    print()

    plot_execution_time(results, output_dir)
    plot_peak_rss(results, output_dir)
    plot_normalized(results, output_dir)

    print(f"\nAll graphs saved to {output_dir}")


if __name__ == "__main__":
    main()

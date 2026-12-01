#!/usr/bin/env python3
"""
plot_stats.py - Reads results/stats.csv and generates comparison plots (owner: Hiba).
Reference: MESI Master Plan v2, Section 7.4 (Task H2A.3) & Section 9.
"""

import csv
import sys
from pathlib import Path
import matplotlib.pyplot as plt

BASE_DIR = Path(__file__).resolve().parent.parent
CSV_PATH = BASE_DIR / "results" / "stats.csv"
RESULTS_DIR = BASE_DIR / "results"


def read_stats(csv_file):
    rows = []
    if not csv_file.exists():
        print(f"Error: {csv_file} does not exist. Run simulations first.")
        return rows

    with open(csv_file, "r") as f:
        reader = csv.DictReader(f)
        for r in reader:
            rows.append(r)
    return rows


def print_ascii_summary(rows):
    print("\n" + "=" * 90)
    print(f"{'Test':<22} {'Proto':<6} {'Cores':<6} {'Cycles':<10} {'BusBusy':<10} {'Hits (c0/c1)':<16} {'Misses (c0/c1)'}")
    print("-" * 90)
    for r in rows:
        test = r.get("test", "unknown")
        proto = r.get("protocol", "MESI")
        cores = r.get("cores", "2")
        cycles = r.get("total_cycles", "0")
        busy = r.get("bus_busy_cycles", "0")
        c0_h = r.get("c0_hits", "0")
        c1_h = r.get("c1_hits", "0")
        c0_m = r.get("c0_misses", "0")
        c1_m = r.get("c1_misses", "0")

        hits = f"{c0_h}/{c1_h}"
        misses = f"{c0_m}/{c1_m}"
        print(f"{test:<22} {proto:<6} {cores:<6} {cycles:<10} {busy:<10} {hits:<16} {misses}")
    print("=" * 90 + "\n")


def generate_plots(rows):
    if not rows:
        return

    RESULTS_DIR.mkdir(parents=True, exist_ok=True)
    tests = [r["test"] for r in rows]

    # Style configuration
    plt.style.use('tableau-colorblind10' if 'tableau-colorblind10' in plt.style.available else 'default')

    # 1. Bus Transactions by Type (Stacked Bar Chart)
    bus_rd = [int(r.get("BusRd", 0)) for r in rows]
    bus_rdx = [int(r.get("BusRdX", 0)) for r in rows]
    bus_upgr = [int(r.get("BusUpgr", 0)) for r in rows]
    wb = [int(r.get("Writeback", 0)) for r in rows]

    fig, ax = plt.subplots(figsize=(10, 6))
    ax.bar(tests, bus_rd, label="BusRd (Read Miss)", color="#1f77b4")
    ax.bar(tests, bus_rdx, bottom=bus_rd, label="BusRdX (Write Miss)", color="#ff7f0e")
    bottom_upgr = [bus_rd[i] + bus_rdx[i] for i in range(len(tests))]
    ax.bar(tests, bus_upgr, bottom=bottom_upgr, label="BusUpgr (Upgrade S->M)", color="#2ca02c")
    bottom_wb = [bottom_upgr[i] + bus_upgr[i] for i in range(len(tests))]
    ax.bar(tests, wb, bottom=bottom_wb, label="Writeback (Eviction)", color="#d62728")

    ax.set_ylabel("Granted Bus Transactions", fontsize=11, fontweight="bold")
    ax.set_title("Bus Transactions by Type Across Benchmark Tests (MESI)", fontsize=13, fontweight="bold")
    ax.legend(frameon=True)
    plt.xticks(rotation=30, ha="right")
    ax.grid(axis='y', linestyle='--', alpha=0.6)
    plt.tight_layout()
    out1 = RESULTS_DIR / "bus_transactions.png"
    plt.savefig(out1, dpi=300)
    plt.close()
    print(f"Generated: {out1}")

    # 2. Per-Core Cache Hit Rates (%)
    def hit_rate(h_str, m_str):
        h = float(h_str) if h_str else 0.0
        m = float(m_str) if m_str else 0.0
        return (100.0 * h / (h + m)) if (h + m) > 0 else float('nan')

    c0_rates = [hit_rate(r.get("c0_hits"), r.get("c0_misses")) for r in rows]
    c1_rates = [hit_rate(r.get("c1_hits"), r.get("c1_misses")) for r in rows]

    fig, ax = plt.subplots(figsize=(10, 6))
    x = range(len(tests))
    width = 0.35
    ax.bar([p - width/2 for p in x], c0_rates, width, label="Core 0 Hit Rate (%)", color="#3366cc")
    ax.bar([p + width/2 for p in x], c1_rates, width, label="Core 1 Hit Rate (%)", color="#dc3912")
    for rates, offset in [(c0_rates, -width/2), (c1_rates, width/2)]:
        for index, rate in enumerate(rates):
            if rate != rate:  # NaN denotes a core with zero accesses.
                ax.text(index + offset, 2, "N/A", ha="center", fontsize=8)

    ax.set_xticks(x)
    ax.set_xticklabels(tests, rotation=30, ha="right")
    ax.set_ylabel("Hit Rate (%)", fontsize=11, fontweight="bold")
    ax.set_ylim(0, 105)
    ax.set_title("L1 Cache Hit Rates per Core Across Benchmarks", fontsize=13, fontweight="bold")
    ax.legend(frameon=True)
    ax.grid(axis='y', linestyle='--', alpha=0.6)
    plt.tight_layout()
    out2 = RESULTS_DIR / "hit_rates.png"
    plt.savefig(out2, dpi=300)
    plt.close()
    print(f"Generated: {out2}")

    # 3. Execution Cycles & Bus Busy Cycles
    total_cycles = [int(r.get("total_cycles", 0)) for r in rows]
    bus_busy = [int(r.get("bus_busy_cycles", 0)) for r in rows]

    fig, ax = plt.subplots(figsize=(10, 6))
    ax.bar([p - width/2 for p in x], total_cycles, width, label="Total Cycles", color="#4b0082")
    ax.bar([p + width/2 for p in x], bus_busy, width, label="Bus Busy Cycles", color="#e7711b")

    ax.set_xticks(x)
    ax.set_xticklabels(tests, rotation=30, ha="right")
    ax.set_ylabel("Cycles", fontsize=11, fontweight="bold")
    ax.set_title("Execution Cycles & Interconnect Contention Across Benchmarks", fontsize=13, fontweight="bold")
    ax.legend(frameon=True)
    ax.grid(axis='y', linestyle='--', alpha=0.6)
    plt.tight_layout()
    out3 = RESULTS_DIR / "cycles.png"
    plt.savefig(out3, dpi=300)
    plt.close()
    print(f"Generated: {out3}")


def generate_scaling_plot(rows_2c, rows_4c):
    """Generates 2-core vs 4-core total cycles comparison graph (Task H2B.4)."""
    if not rows_2c or not rows_4c:
        return

    map_2c = {r["test"]: int(r["total_cycles"]) for r in rows_2c}
    map_4c = {r["test"]: int(r["total_cycles"]) for r in rows_4c}

    labels = []
    cycles_2c = []
    cycles_4c = []

    pairs = [
        ("T3: Shared Counter", "shared_counter", "shared_counter_4c"),
        ("T7: False Sharing", "false_sharing", "false_sharing_4c"),
    ]
    for label, k2, k4 in pairs:
        if k2 in map_2c and k4 in map_4c:
            labels.append(label)
            cycles_2c.append(map_2c[k2])
            cycles_4c.append(map_4c[k4])

    if not labels:
        return

    fig, ax = plt.subplots(figsize=(8, 5))
    x = range(len(labels))
    width = 0.35
    ax.bar([p - width/2 for p in x], cycles_2c, width, label="2 cores, 200 operations", color="#1f77b4")
    ax.bar([p + width/2 for p in x], cycles_4c, width, label="4 cores, 400 operations", color="#d62728")

    ax.set_xticks(x)
    ax.set_xticklabels(labels, fontsize=11, fontweight="bold")
    ax.set_ylabel("Total Execution Cycles", fontsize=11, fontweight="bold")
    ax.set_title("Contended Workloads at 100 Operations per Core", fontsize=13, fontweight="bold")
    ax.legend(frameon=True)
    ax.grid(axis='y', linestyle='--', alpha=0.6)
    plt.tight_layout()
    out4 = RESULTS_DIR / "scaling_2c_vs_4c.png"
    plt.savefig(out4, dpi=300)
    plt.close()
    print(f"Generated: {out4}")


def generate_protocol_plot(mesi_rows, msi_rows):
    """Compare the two-core workloads selected for the protocol experiment."""
    if not mesi_rows or not msi_rows:
        return
    mesi = {row["test"]: row for row in mesi_rows}
    msi = {row["test"]: row for row in msi_rows}
    selected = [("T1 Private data", "private_data"),
                ("T2 Read sharing", "read_sharing"),
                ("T4 Producer-consumer", "producer_consumer")]
    labels, keys = zip(*selected)
    if any(key not in mesi or key not in msi for key in keys):
        return

    fig, axes = plt.subplots(1, 2, figsize=(10, 4), layout="constrained")
    x = range(len(keys))
    width = 0.32
    for ax, metric, title in [
        (axes[0], "total_cycles", "Execution time"),
        (axes[1], "bus_busy_cycles", "Bus occupancy"),
    ]:
        for rows, offset, label, color in [
            (mesi, -width/2, "MESI", "#1f77b4"),
            (msi, width/2, "MSI", "#d97706"),
        ]:
            bars = ax.bar([p + offset for p in x], [int(rows[key][metric]) for key in keys],
                          width, label=label, color=color)
            ax.bar_label(bars, padding=3)
        ax.set_xticks(x, labels, rotation=18, ha="right")
        ax.set_title(title)
        ax.set_ylabel("Cycles")
        ax.margins(y=0.22)
        ax.grid(axis="y", linestyle="--", alpha=0.35)
        ax.set_axisbelow(True)
    axes[0].legend()
    path = RESULTS_DIR / "mesi_vs_msi.png"
    fig.savefig(path, dpi=300)
    plt.close(fig)
    print(f"Generated: {path}")


def main():
    csv_file = Path(sys.argv[1]) if len(sys.argv) > 1 else CSV_PATH
    rows = read_stats(csv_file)
    if rows:
        print_ascii_summary(rows)
        generate_plots(rows)
        csv_4c = RESULTS_DIR / "stats_4c.csv"
        if csv_4c.exists():
            rows_4c = read_stats(csv_4c)
            generate_scaling_plot(rows, rows_4c)
        msi_file = RESULTS_DIR / "stats_msi.csv"
        if csv_file.resolve() == CSV_PATH.resolve() and msi_file.exists():
            generate_protocol_plot(rows, read_stats(msi_file))
    else:
        print("No stats data found to plot.")


if __name__ == "__main__":
    main()

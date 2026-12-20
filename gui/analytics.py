"""Read the frozen CSV schema and compute rates from the underlying counts."""

import csv
from dataclasses import dataclass
from pathlib import Path

from simulator_runner import ROOT

TRANSACTIONS = ("BusRd", "BusRdX", "BusUpgr", "Writeback")
COUNTERS = ("total_cycles", "bus_busy_cycles", *TRANSACTIONS, "invalidations", "c2c", "mem_reads", "mem_writes")
BASELINES = {
    ("mesi", 2): "stats.csv", ("msi", 2): "stats_msi.csv",
    ("mesi", 4): "stats_4c.csv", ("msi", 4): "stats_msi_4c.csv",
}


@dataclass(frozen=True)
class Stats:
    workload: str
    protocol: str
    cores: int
    counts: dict[str, int]
    accesses: tuple[tuple[int, int], ...]

    @property
    def occupancy(self) -> float | None:
        return rate(self.counts["bus_busy_cycles"], self.counts["total_cycles"])

    @property
    def hit_rate(self) -> float | None:
        hits = sum(hits for hits, _ in self.accesses)
        return rate(hits, hits + sum(misses for _, misses in self.accesses))

    @property
    def traffic(self) -> int:
        return sum(self.counts[name] for name in TRANSACTIONS)


def rate(numerator: int, denominator: int) -> float | None:
    return 100 * numerator / denominator if denominator else None


def read_stats(path: Path) -> list[Stats]:
    results = []
    with path.open(encoding="utf-8-sig", newline="") as source:
        for index, row in enumerate(csv.DictReader(source), 2):
            try:
                cores = int(row["cores"])
                protocol = row["protocol"]
                if cores not in range(1, 5) or protocol not in {"mesi", "msi"} or not row["test"]:
                    raise ValueError("invalid workload, protocol or core count")
                if None in row:
                    raise ValueError("unexpected extra CSV fields")
                counts = {name: int(row[name]) for name in COUNTERS}
                accesses = tuple((int(row[f"c{i}_hits"]), int(row[f"c{i}_misses"])) for i in range(cores))
                if min(counts.values()) < 0 or any(min(pair) < 0 for pair in accesses):
                    raise ValueError("negative counters")
                if counts["bus_busy_cycles"] > counts["total_cycles"]:
                    raise ValueError("bus occupancy exceeds runtime")
                results.append(Stats(row["test"], protocol, cores, counts, accesses))
            except (KeyError, TypeError, ValueError) as exc:
                raise ValueError(f"{path.name}, CSV row {index}: {exc}") from exc
    if not results:
        raise ValueError(f"{path.name} contains no statistics rows.")
    return results


def load_baselines() -> dict[tuple[str, str], Stats]:
    baselines = {}
    for (protocol, cores), filename in BASELINES.items():
        for row in read_stats(ROOT / "results" / filename):
            if row.protocol != protocol or row.cores != cores:
                raise ValueError(f"Unexpected protocol or core count in {filename}.")
            baselines[protocol, row.workload] = row
    return baselines

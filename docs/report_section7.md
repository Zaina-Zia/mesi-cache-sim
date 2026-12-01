# Section 7. Statistics

The simulator prints a summary and appends one row to the CSV selected by `--out`. The workload runner creates fresh files under the ignored `build` directory and groups rows by protocol and core count.

**Table 7.1. Statistics and accounting points.**

| Field | Definition |
|---|---|
| `total_cycles` | Number of simulation cycles executed from cycle zero through the final core tick |
| `bus_busy_cycles` | Cycles occupied by a granted transaction, including its grant and completion cycles |
| `BusRd`, `BusRdX`, `BusUpgr`, `Writeback` | Counts by final granted type. Cancelled requests contribute zero, and converted upgrades count as BusRdX. |
| `invalidations` | Valid line copies invalidated by a peer snoop. Ordinary conflict evictions do not contribute. |
| `c2c` | Fills receiving their data from an eligible cache supplier |
| `mem_reads`, `mem_writes` | Backing-store line operations. Writes include dirty eviction and overlapped M-to-S flushes. |
| `cN_hits`, `cN_misses` | Per-core accesses that complete locally or require one or more bus transactions |

Bus utilization is busy cycles divided by total cycles. Hit rate is hits divided by the sum of hits and misses. A core with zero accesses has no hit rate. A Shared upgrade is a miss because it requires the bus, and a silent E-to-M store is a hit. Each completed WAIT poll is a LOAD. Atomic INC counts once, and INC_NA accesses the cache separately for its LOAD and STORE.

The CSV begins with `test,protocol,cores`, followed by the timing, bus and memory fields in Table 7.1 and one pair of hit/miss columns per core.

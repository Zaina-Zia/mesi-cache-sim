# Section 9. Results and discussion

## 9.1 Two-core MESI baseline

All nine two-core cases and the two four-core cases passed under both protocols. The MESI runs reproduced every committed field. The MSI runs matched the prior verified outputs. Raw results are available for [two-core MESI](../results/stats.csv), [four-core MESI](../results/stats_4c.csv), [two-core MSI](../results/stats_msi.csv) and [four-core MSI](../results/stats_msi_4c.csv).

**Table 9.1. Two-core MESI timings and traffic. Transaction columns show BusRd / BusRdX / BusUpgr / Writeback.**

| Case | Cycles | Busy | Transactions | Invalidations | Cache transfers | Memory reads / writes |
|---|---:|---:|---|---:|---:|---|
| T1 Private data | 131 | 96 | 8 / 0 / 0 / 0 | 0 | 0 | 8 / 0 |
| T2 Read sharing | 55 | 16 | 2 / 0 / 0 / 0 | 0 | 1 | 1 / 0 |
| T3 Atomic counter | 409 | 408 | 0 / 100 / 0 / 0 | 99 | 99 | 1 / 0 |
| T4 Producer-consumer | 37 | 36 | 3 / 2 / 0 / 0 | 1 | 3 | 2 / 2 |
| T5 Dirty eviction | 59 | 58 | 1 / 2 / 0 / 2 | 0 | 0 | 3 / 2 |
| T6 Upgrade race | 107 | 22 | 2 / 1 / 1 / 0 | 2 | 2 | 1 / 0 |
| T7 False sharing | 409 | 408 | 0 / 100 / 0 / 0 | 99 | 99 | 1 / 0 |
| T7 Padded | 123 | 24 | 0 / 2 / 0 / 0 | 0 | 0 | 2 / 0 |
| T8 Non-atomic counter | 505 | 502 | 50 / 49 / 49 / 0 | 98 | 98 | 1 / 49 |

![Granted bus transactions by type for two-core MESI](../results/bus_transactions.png)

*Figure 5. Bus transaction counts across the nine two-core MESI workloads.*

![Per-core L1 hit rates for two-core MESI](../results/hit_rates.png)

*Figure 6. Per-core hit rates. T5's idle core has no measured hit rate.*

![Total and bus-busy cycles for two-core MESI](../results/cycles.png)

*Figure 7. Total cycles and bus occupancy across the two-core MESI workloads.*

## 9.2 MESI versus MSI

**Table 9.2. Protocol comparison. Each cell lists MESI / MSI.**

| Two-core workload | Total cycles | Busy cycles | BusUpgr | Cache transfers |
|---|---|---|---|---|
| T1 Private data | 131 / 135 | 96 / 112 | 0 / 8 | 0 / 0 |
| T2 Read sharing | 55 / 63 | 16 / 24 | 0 / 0 | 1 / 0 |
| T3 Atomic counter | 409 / 409 | 408 / 408 | 0 / 0 | 99 / 99 |
| T4 Producer-consumer | 37 / 45 | 36 / 44 | 0 / 0 | 3 / 2 |
| T5 Dirty eviction | 59 / 59 | 58 / 58 | 0 / 0 | 0 / 0 |
| T6 Upgrade race | 107 / 107 | 22 / 30 | 1 / 1 | 2 / 1 |
| T7 False sharing | 409 / 409 | 408 / 408 | 0 / 0 | 99 / 99 |
| T7 Padded | 123 / 123 | 24 / 24 | 0 / 0 | 0 / 0 |
| T8 Non-atomic counter | 505 / 521 | 502 / 520 | 49 / 50 | 98 / 99 |

In T1, each of the eight private lines gets one silent E-to-M transition, on its first store. The remaining stores hit in M. MSI uses one BusUpgr on each of those first writes, producing 40 hits and eight misses per core versus 44 hits and four misses in MESI. In T2 the second reader receives data from an E owner in MESI. In MSI the first reader holds S, and this implementation uses memory for that fill. The same supplier policy explains the one-transfer difference in T4 and T6. T6's extra busy cycles occur before the stores scheduled at cycle 100, so both runs end at 107 cycles.

![MESI and MSI total and busy cycles in T1, T2 and T4](../results/mesi_vs_msi.png)

*Figure 8. Two-core protocol comparison on the selected read and synchronization workloads.*

## 9.3 False sharing and atomicity

T7's words at 0x500 and 0x504 occupy one 16-byte line. Moving the second word to 0x510 places it in the next line. In MESI, padding reduced cycles from 409 to 123, BusRdX from 100 to two, invalidations from 99 to zero, and cache transfers from 99 to zero. Per-core hit rate rose from 50% to 99%.

T3's two-core atomic counter reached 200. T8 executed the same number of logical increments using separate LOAD and STORE operations, and its two-core MESI counter ended at 102. Both cores can legitimately read the same current value before either stores; the two stores can then write the same incremented value. The lost updates are consistent with the cache checks. T8 took 505 MESI cycles and 521 MSI cycles.

## 9.4 Workload growth from two to four cores

**Table 9.3. Contended T3 and unpadded T7 at 100 operations per core. Both protocols produced the listed timing and traffic.**

| Workload | Cores | Total operations | Cycles / busy cycles | BusRdX / invalidations | Final counter |
|---|---:|---:|---|---|---|
| T3 Atomic counter | 2 | 200 | 409 / 408 | 100 / 99 | 200 |
| T3 Atomic counter | 4 | 400 | 809 / 808 | 200 / 199 | 400 |
| T7 False sharing | 2 | 200 | 409 / 408 | 100 / 99 | — |
| T7 False sharing | 4 | 400 | 809 / 808 | 200 / 199 | — |

Both workloads keep the shared bus occupied over 99% of the time. The four-core cases double both the number of cores and the total work, so they show how runtime changes with constant work per core. A fixed-workload speedup experiment would hold the total operations fixed and redistribute them across cores.

![Two-core and four-core cycles for the atomic counter and false sharing](../results/scaling_2c_vs_4c.png)

*Figure 9. Contended workloads at constant operations per core. Total work grows from 200 to 400 operations.*

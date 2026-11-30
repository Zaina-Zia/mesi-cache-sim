# Section 9: Results and Discussion

**Author:** Hiba Rafique (501846)  
**Reviewer:** Aiman Ahmad (522128)  
**Date:** 30 November 2026 (Code Freeze Milestone D9)  
**Course:** CS-339 Computer Architecture  

---

## 9.1 Baseline Benchmark Results (T1 to T6)

All six core deliverable benchmarks executed under the 2-core MESI configuration passed with zero invariant violations and matched the analytical expectations defined in Section 8 of the Master Plan.

| Test ID | Benchmark | Total Cycles | Bus Busy Cycles | Bus Util (%) | BusRd | BusRdX | BusUpgr | Writeback | Invalidations | c2c | Mem Reads | Mem Writes | Core 0 Hit Rate | Core 1 Hit Rate |
|:---|:---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| **T1** | `private_data` | 131 | 96 | 73.3% | 8 | 0 | 0 | 0 | 0 | 0 | 8 | 0 | 91.7% (44/48) | 91.7% (44/48) |
| **T2** | `read_sharing` | 55 | 16 | 29.1% | 2 | 0 | 0 | 0 | 0 | 1 | 1 | 0 | 0.0% (0/1) | 0.0% (0/1) |
| **T3** | `shared_counter` | 409 | 408 | 99.8% | 0 | 100 | 0 | 0 | 99 | 99 | 1 | 0 | 50.0% (50/100) | 50.0% (50/100) |
| **T4** | `producer_consumer` | 37 | 36 | 97.3% | 3 | 2 | 0 | 0 | 1 | 3 | 2 | 2 | 0.0% (0/2) | 0.0% (0/3) |
| **T5** | `eviction_writeback` | 59 | 58 | 98.3% | 1 | 2 | 0 | 2 | 0 | 0 | 3 | 2 | 0.0% (0/3) | N/A |
| **T6** | `upgrade_race` | 107 | 22 | 20.6% | 2 | 1 | 1 | 0 | 2 | 2 | 1 | 0 | 0.0% (0/2) | 0.0% (0/2) |

### Key Observations (Baseline)
1. **Silent Exclusive-to-Modified (`E -> M`) Optimization (T1):**  
   In `private_data`, each core read 16 private words (4 cache lines), modified all 16, and verified them. Because no other core cached those addresses, the initial `BusRd` misses installed all lines in state `Exclusive` (`E`). Consequently, all 16 subsequent stores upgraded silently from `E` to `M` with **0 `BusUpgr` transactions and 0 invalidations**, achieving a **91.7% hit rate** per core.
2. **Cache-to-Cache (`c2c`) Latency Advantage (T2):**  
   Core 0 fetched `0x100` from memory in 12 cycles (`E`). When Core 1 requested `0x100` at cycle 50, Core 0 snooped the `BusRd`, supplied the line directly via `c2c` in **4 cycles** (saving 8 cycles over main memory), and both caches settled in `Shared` (`S`).
3. **Grant-Time Race Resolution (T6):**  
   Both cores held `0x100` in `S` and requested `BusUpgr` simultaneously at cycle 100. The round-robin arbiter granted Core 0 first (`BusUpgr`, 2 cycles), invalidating Core 1's copy. When Core 1 won the bus next, `onGrant()` detected that its copy was now `I` and dynamically converted the request into a `BusRdX` (4-cycle `c2c` fetch from Core 0), preventing a lost invalidation or stale write.

![Bus Transactions by Type](../results/bus_transactions.png)
![Per-Core Cache Hit Rates](../results/hit_rates.png)
![Execution and Bus Busy Cycles](../results/cycles.png)

---

## 9.2 Stretch Analysis: False Sharing & Cache-Line Padding (T7)

False sharing occurs when distinct cores modify logically independent variables that happen to reside within the same 16-byte cache line.

| Variant | Core 0 Addr | Core 1 Addr | Total Cycles | Bus Busy (%) | BusRdX | Invalidations | c2c | Hit Rate |
|:---|:---|:---|---:|---:|---:|---:|---:|---:|
| **T7 Unpadded** (`false_sharing`) | `0x500` | `0x504` | 409 | 99.8% (408) | 100 | 99 | 99 | 50.0% |
| **T7 Padded** (`false_sharing_padded`) | `0x500` | `0x510` | 123 | 19.5% (24) | 2 | 0 | 0 | 99.0% |

### Discussion
When Core 0 and Core 1 wrote to adjacent words (`0x500` and `0x504`), the shared 16-byte line ping-ponged back and forth across the bus 99 times, saturating the interconnect at **99.8% utilization** and cutting the hit rate to **50.0%**. By padding Core 1's variable by 16 bytes to `0x510` (placing it on a separate cache line), invalidations dropped from **99 to 0**, granted bus transactions dropped by **98%** (100 to 2), hit rate jumped to **99.0%**, and total execution time improved from **409 cycles to 123 cycles (a 3.33x speedup)**.

---

## 9.3 Stretch Analysis: Atomic `INC` vs. Non-Atomic `INC_NA` (T3 vs. T8)

| Benchmark | Operation | Total Cycles | Bus Transactions | Mem Writes | Final Counter Correctness |
|:---|:---|---:|---:|---:|:---|
| **T3 (`shared_counter`)** | `INC` (Atomic) | 409 | 100 `BusRdX` | 0 | **Exact (200)** |
| **T8 (`counter_nonatomic`)** | `INC_NA` (`LOAD` + `STORE`) | 505 | 50 `BusRd`, 49 `BusRdX`, 49 `BusUpgr` | 49 | **Lost Updates (< 200)** |

### Discussion
Cache coherence guarantees that every `LOAD` sees the latest committed `STORE`, **not** that a multi-instruction read-modify-write sequence is atomic. In T8, both cores frequently executed their `LOAD` phase concurrently before either issued its `STORE`, reading identical stale counter values and overwriting each other's increments. This empirically demonstrates why hardware atomic primitives (`INC` or CAS/LL-SC) are indispensable for shared-memory synchronization.

---

## 9.4 Stretch Analysis: 2-Core vs. 4-Core Scalability

To evaluate interconnect scaling limits on a shared snooping bus, T3 (`shared_counter`) and T7 (`false_sharing`) were scaled from 2 cores to 4 cores (each core issuing 100 operations):

| Benchmark | 2-Core Cycles | 4-Core Cycles | 2-Core Bus Util | 4-Core Bus Util | 4-Core BusRdX | 4-Core Invalidations |
|:---|---:|---:|---:|---:|---:|---:|
| **T3: Shared Counter** | 409 | 809 | 99.8% | 99.9% | 200 | 199 |
| **T7: False Sharing** | 409 | 809 | 99.8% | 99.9% | 200 | 199 |

### Discussion
Doubling the core count from 2 to 4 under heavy write-contention workloads caused total execution cycles to nearly double (**409 to 809 cycles**) with bus utilization pinned at **99.9%**. Because a single broadcast bus can service only one transaction at a time, adding more contending cores linearly increases arbitration queuing delay without increasing throughput—illustrating the fundamental scalability bottleneck that motivates directory-based coherence protocols in many-core processors.

![2-Core vs 4-Core Scaling](../results/scaling_2c_vs_4c.png)

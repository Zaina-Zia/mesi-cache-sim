# MESI Cache Coherence Simulator: Final Project Report

**Course:** CS-339 Computer Architecture  
**Team Members:**  
- **Aiman Ahmad (522128)** — Cache & MESI Controller  
- **Zaina Zia (501113)** — Bus, Arbiter, Memory, Checkers & Integration (Project Lead)  
- **Hiba Rafique (501846)** — Cores, Traces, Statistics, Analysis & Report Compilation  

**Date:** 30 November 2026  

---

## Table of Contents

1. [Introduction, Problem Statement, and Motivation](#section-1-introduction-problem-statement-and-motivation) *(Hiba)*
2. Background: Cache Coherence and MESI States *(Aiman — pending merge)*
3. System Architecture & Block Diagram *(Zaina — pending merge)*
4. Protocol Design: Transition Tables & MSI Differences *(Aiman — see `docs/mesi_table.md`)*
5. Bus, Arbiter, and Memory Timing Model *(Zaina — pending merge)*
6. Verification: Runtime Invariants and Bug Injection *(Zaina — pending merge)*
7. [Statistics Collected and Microarchitectural Definitions](#section-7-statistics-collected-and-microarchitectural-definitions) *(Hiba)*
8. [Test Programs and Verification Methodology](#section-8-test-programs-and-verification-methodology) *(Hiba)*
9. [Results and Discussion](#section-9-results-and-discussion) *(Hiba)*
10. [Conclusion, Future Work, and References](#section-10-conclusion-future-work-and-references) *(Hiba)*

---

> **Compilation Note (Task H3.3):** Sections 1, 7, 8, 9, and 10 (all sections owned by Hiba) are complete below. Sections 2, 3, 4, 5, and 6 will be slotted in from Aiman and Zaina's branches prior to final PDF export on Day 10.

---

# Section 1: Introduction, Problem Statement, and Motivation

*(Full text in [`docs/report_section1.md`](report_section1.md))*

## 1.1 Introduction
In modern symmetric multiprocessing (SMP) and multicore chip multiprocessor (CMP) architectures, each processing core is coupled with private Level-1 (L1) caches to reduce memory access latency and alleviate contention on shared interconnects. While private caching yields dramatic latency reductions and throughput improvements, it introduces the fundamental **cache coherence problem**: multiple local caches may concurrently hold copies of the same physical memory block, and uncoordinated modifications by one core can leave stale, out-of-date data in the caches of other cores.

To guarantee that a parallel execution observes a coherent, well-defined view of memory, hardware-enforced coherence protocols are employed. Among snooping-based protocols designed for broadcast-capable shared buses, the **MESI protocol** categorizes every cache line into one of four discrete states: **Modified (M)**, **Exclusive (E)**, **Shared (S)**, and **Invalid (I)**. This project implements a cycle-accurate C++ simulator for a 2-core (extensible to 4-core) snooping architecture operating the MESI protocol over a shared atomic bus.

## 1.2 Problem Statement
The goal is to model, implement, and formally verify a cycle-accurate hardware simulation of the MESI cache coherence protocol, resolving hardware challenges including:
1. Serialization and grant-time upgrade conversion (`BusUpgr -> BusRdX` via `onGrant()`).
2. Two-transaction dirty victim evictions (`Writeback` before allocation fill).
3. Direct cache-to-cache (`c2c`) transfers from `M`/`E` owners.
4. Atomic (`INC`) vs. non-atomic (`INC_NA`) synchronization primitives.
5. Continuous runtime verification via three formal hardware invariants.

## 1.3 Motivation
The primary motivation for MESI over 3-state MSI is the `Exclusive` (`E`) state, which allows a core that privately reads data to subsequently modify it silently (`E -> M`) in 1 cycle with zero bus traffic. Quantitative evaluation across workloads measures bus utilization, false sharing penalties, and multicore scalability limits.

---

# Section 2: Background *(Aiman — To Be Inserted)*

# Section 3: System Architecture *(Zaina — To Be Inserted)*

# Section 4: Protocol Design *(Aiman — To Be Inserted; reference `docs/mesi_table.md`)*

# Section 5: Bus, Arbiter, and Memory Timing Model *(Zaina — To Be Inserted)*

# Section 6: Verification *(Zaina — To Be Inserted)*

---

# Section 7: Statistics Collected and Microarchitectural Definitions

*(Full text in [`docs/report_section7.md`](report_section7.md))*

The simulator instruments cores, caches, the bus arbiter, and memory through a centralized `Stats` struct (`src/stats.h`, `src/stats.cpp`):
- **`total_cycles` / `bus_busy_cycles`:** Execution completion cycle and cycles with an active bus transaction.
- **Granted Bus Transactions:** `BusRd`, `BusRdX`, `BusUpgr`, `Writeback` (counted by final resolved type at grant time).
- **Coherence Events:** `invalidations` (snooped `BusRdX`/`BusUpgr`) and `c2c` (cache-to-cache fills).
- **Memory Traffic:** `mem_reads` and `mem_writes` (including overlapped M flushes).
- **Per-Core Hit/Miss Rates:** Hits complete with 0 bus transactions (including silent `E -> M`); misses require a bus transaction. Exported to `results/stats.csv`.

---

# Section 8: Test Programs and Verification Methodology

*(Full text in [`docs/report_section8.md`](report_section8.md))*

All benchmarks are verified against continuous invariants (Single Writer, Shadow Memory Latest-Write, Clean Copy Equality) and post-run `expect.txt` assertions:
- **T1 (`private_data`):** Validates silent `E -> M` upgrade with 0 coherence traffic.
- **T2 (`read_sharing`):** Validates `c2c` transfer from `E` and convergence to `S`.
- **T3 (`shared_counter`):** Validates atomic `INC` synchronization (200 exact).
- **T4 (`producer_consumer`):** Validates `WAIT` polling and snooped invalidation unblocking.
- **T5 (`eviction_writeback`):** Validates dirty victim `Writeback` prior to fill.
- **T6 (`upgrade_race`):** Validates dynamic `onGrant()` conversion (`BusUpgr -> BusRdX`).
- **T7 (`false_sharing`):** Compares unpadded vs. 16-byte padded memory layouts.
- **T8 (`counter_nonatomic`):** Demonstrates lost updates using `INC_NA`.

---

# Section 9: Results and Discussion

*(Full text in [`docs/report_section9.md`](report_section9.md))*

- **Baseline Results (T1–T6):** 6/6 core benchmarks pass with 0 invariant violations. T1 achieves 91.7% hit rate with 0 coherence traffic; T2 saves 8 memory cycles via `c2c`; T6 cleanly resolves concurrent upgrade races.
- **False Sharing (T7):** Padding eliminates all 99 invalidations, reduces bus transactions by 98% (100 to 2), raises hit rate from 50.0% to 99.0%, and speeds up execution by **3.33x** (409 to 123 cycles).
- **Atomic vs. Non-Atomic (T3 vs. T8):** Non-atomic `INC_NA` exhibits lost updates under concurrent interleaving, proving the necessity of atomic `INC`.
- **2-Core vs. 4-Core Scaling:** Scaling T3 and T7 to 4 cores doubles execution time (409 to 809 cycles) at 99.9% bus saturation, highlighting shared-bus bandwidth limits.

---

# Section 10: Conclusion, Future Work, and References

*(Full text in [`docs/report_section10.md`](report_section10.md))*

1. **Conclusion:** Successfully built and verified a cycle-accurate MESI coherence simulator passing all core benchmarks, stretch evaluations, and formal invariants.
2. **Future Work:** Set-associative caches with LRU, split-transaction pipelined buses, directory-based Mesh NoCs, and out-of-order cores with MSHRs.
3. **References:** Hennessy & Patterson (2017); Sorin, Hill & Wood (2011); Papamarcos & Patel (1984); Culler, Singh & Gupta (1999).

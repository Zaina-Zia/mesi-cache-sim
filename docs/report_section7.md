# Section 7: Statistics Collected and Microarchitectural Definitions

**Author:** Hiba Rafique (501846)  
**Reviewer:** Zaina Zia (501113)  
**Date:** 26 November 2026 (Milestone D5)  
**Course:** CS-339 Computer Architecture  

---

## 7.1 Overview of Performance Metrics

To quantitatively evaluate the behavior of the MESI cache coherence protocol and analyze microarchitectural bottlenecks, the simulator instruments every hardware component (cores, caches, bus arbiter, and main memory) with dedicated cycle and event counters. All metrics are aggregated within a shared, centralized `Stats` structure (defined in `src/stats.h` and implemented in `src/stats.cpp`).

At simulation completion, the statistics are printed as a formatted terminal dashboard and appended to `results/stats.csv` for cross-benchmark analysis and plotting.

---

## 7.2 Microarchitectural Counter Definitions

The statistics collected across each execution are defined below, matching the specification in Section 9 of the Master Plan:

### 7.2.1 Execution and Interconnect Latency
- **`total_cycles`:** The clock cycle at which the final core completes its trace and all outstanding memory requests have retired.
- **`bus_busy_cycles`:** The total number of clock cycles during which the shared bus was occupied by an in-flight transaction.
- **Bus Utilization:** Defined as:
  $$\text{Bus Utilization} = \frac{\text{bus\_busy\_cycles}}{\text{total\_cycles}} \times 100\%$$
  Measures interconnect contention and serves as an indicator of shared-bus scalability limits.

### 7.2.2 Granted Bus Transactions by Type
Transactions are recorded at the **serialization point (grant time)** by their final resolved type (accounting for any grant-time conversions via `onGrant()`):
- **`BusRd` (Read Miss):** Broadcast by a cache experiencing a read miss to fetch a line. If a peer cache holds a valid copy, that peer supplies the line and both end in `Shared` (`S`). If no peer holds the line, main memory supplies the data and the requester installs it in `Exclusive` (`E`).
- **`BusRdX` (Write Miss / Read-with-Intent-to-Modify):** Broadcast by a cache on a write miss or non-shared write. Invalidates all peer copies and transfers exclusive ownership to the requester in `Modified` (`M`).
- **`BusUpgr` (Upgrade):** Broadcast by a cache that holds the line in `Shared` (`S`) and desires to write. It invalidates peer copies without moving data payloads (consuming only 2 bus cycles: arbitration + snoop). If the line was invalidated while waiting for arbitration, `onGrant()` converts it to `BusRdX`.
- **`Writeback`:** Issued when an evicted victim cache line resides in state `Modified` (`M`). Flushes the dirty line to main memory before the replacement fill transaction proceeds.

### 7.2.3 Coherence Events
- **`invalidations`:** The number of cache lines transitioned from a valid state (`S`, `E`, or `M`) to `Invalid` (`I`) as a consequence of snooping a `BusRdX` or `BusUpgr` transaction initiated by another core. Normal evictions due to index collisions are **not** counted as invalidations.
- **`c2c` (Cache-to-Cache Transfers):** Occurrences where a read or write miss is serviced directly by another cache (holding the block in `M` or `E`) rather than fetching from slow main memory. Cache-to-cache transfers complete in 4 cycles, whereas memory accesses require 12 cycles.

### 7.2.4 Main Memory Traffic
- **`mem_reads`:** Number of 16-byte line fetches serviced by main memory (occurring when no peer cache can supply data).
- **`mem_writes`:** Number of 16-byte line updates committed to main memory. This includes both explicit `Writeback` transactions from evictions and simultaneous, overlapped memory updates when a `Modified` block is flushed on a snooped `BusRd`.

### 7.2.5 Cache Hit and Miss Definitions (Plan Section 4.9)
In a snooping coherence system, cache hits and misses are formally distinguished by interconnect activity:
- **Cache Hit:** An access that completes locally with **zero bus transactions**.
  - Read hits in states `M`, `E`, and `S`.
  - Store hits in state `M`.
  - Store hits in state `E` (the silent `E -> M` transition, requiring no bus request).
- **Cache Miss:** An access that requires one or more bus transactions to complete.
  - Read misses in state `I` (requires `BusRd`).
  - Store misses in state `I` (requires `BusRdX`).
  - Store accesses in state `Shared` (`S`) (requires `BusUpgr` or `BusRdX` to invalidate peers; thus classified as a miss).
- **Hit Rate Calculation:**
  $$\text{Hit Rate} = \frac{\text{hits}}{\text{hits} + \text{misses}} \times 100\%$$
  Every spin-wait (`WAIT`) poll counts as an individual `LOAD` access, and an atomic `INC` counts as exactly one memory access.

---

## 7.3 Consolidated CSV Schema

Simulation outputs are appended to `results/stats.csv` using the strict schema defined in Section 9:
```csv
test,protocol,cores,total_cycles,bus_busy_cycles,BusRd,BusRdX,BusUpgr,Writeback,invalidations,c2c,mem_reads,mem_writes,c0_hits,c0_misses,c1_hits,c1_misses
```
For 4-core extension runs, additional per-core hit/miss columns (`c2_hits,c2_misses,c3_hits,c3_misses`) are appended dynamically.

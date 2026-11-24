# Section 1: Introduction, Problem Statement, and Motivation

**Author:** Hiba Rafique (501846)  
**Reviewer:** Zaina Zia (501113)  
**Date:** 24 November 2026 (Draft Milestone D3)  
**Course:** CS-339 Computer Architecture  

---

## 1.1 Introduction

In modern symmetric multiprocessing (SMP) and multicore chip multiprocessor (CMP) architectures, each processing core is coupled with private Level-1 (L1) caches to reduce memory access latency and alleviate contention on shared interconnects. While private caching yields dramatic latency reductions and throughput improvements, it introduces the fundamental **cache coherence problem**: multiple local caches may concurrently hold copies of the same physical memory block, and uncoordinated modifications by one core can leave stale, out-of-date data in the caches of other cores.

To guarantee that a parallel execution observes a coherent, well-defined view of memory, hardware-enforced coherence protocols are employed. Among snooping-based protocols designed for broadcast-capable shared buses, the **MESI protocol** (also known as the Illinois protocol) is a widely adopted standard. MESI categorizes every cache line into one of four discrete states:
- **Modified (M):** The current cache possesses the exclusive copy of the block, which is dirty relative to main memory (main memory is stale).
- **Exclusive (E):** The current cache possesses the sole copy of the block, and the block is clean (identical to main memory).
- **Shared (S):** The block may be present in one or more other caches and is clean relative to memory.
- **Invalid (I):** The block does not contain valid data and must be fetched on an access.

This project implements a cycle-accurate C++ simulator for a dual-core (extensible to 4-core) snooping architecture operating the MESI coherence protocol over a shared atomic bus. Each core executes instruction traces of memory accesses (`LOAD`, `STORE`, atomic `INC`, and spin-polling `WAIT`), interacting with private direct-mapped L1 caches, an atomic bus arbiter, and a multi-cycle main memory subsystem.

---

## 1.2 Problem Statement

The goal of this project is to model, implement, and formally verify a cycle-accurate hardware simulation of the MESI cache coherence protocol without resorting to abstract, high-level behavioral approximations. 

Specifically, the design must resolve critical architectural challenges that arise in physical hardware:
1. **Serialization and Grant-Time Upgrades:** In a shared broadcast environment, bus access must be serialized. Multiple cores holding a line in state `Shared` (`S`) may simultaneously request an upgrade (`BusUpgr`) to perform a write. Because only one request can win the bus, the losing core's copy is invalidated while it is waiting in the arbiter queue. The simulation must dynamically convert stale upgrade requests into write-miss transactions (`BusRdX`) at grant time without causing deadlocks or invariant violations.
2. **Two-Transaction Evictions:** When a cache miss maps to an index currently occupied by a dirty block (`Modified`), the cache must perform a two-phase transaction: first issuing a `Writeback` to flush the victim block to main memory, followed by a `BusRd` or `BusRdX` to fetch the new block. The victim must remain visible to snoop queries until the writeback completes.
3. **Cache-to-Cache Transfers:** To minimize memory bus latency, lines requested via `BusRd` or `BusRdX` that reside in another cache's `Modified` or `Exclusive` state must be supplied directly by the peer cache (`c2c` transfer), concurrently updating memory on modified flushes.
4. **Synchronization and Atomic Primitives:** Standard read-modify-write sequences (load-add-store) are susceptible to lost updates even under a coherent cache system. The simulator must provide atomic primitives (`INC`) to evaluate synchronization scalability versus non-atomic operations (`INC_NA`).
5. **Continuous Invariant Verification:** Rather than relying solely on trace output diffs, the simulator must continually check formal hardware invariants every cycle:
   - *Invariant 1 (Single Writer / Multiple Readers):* At most one cache holds a block in `M`; if any cache holds `M` or `E`, no other cache may hold a valid copy.
   - *Invariant 2 (Latest Write / Shadow Memory):* Every completed read must return the most recently committed store across the entire system.
   - *Invariant 3 (Clean Copy Coherence):* Any cache line in state `E` or `S` must match the contents of main memory.

---

## 1.3 Motivation

### 1.3.1 The Value of the Exclusive (E) State
The primary motivation for adopting MESI over simpler three-state protocols (such as MSI) lies in the distinction between private read data and shared read data. 

In a basic MSI protocol, any read miss transitions the block to `Shared` (`S`), regardless of whether any other core holds the data. Consequently, when a processor subsequently modifies that private data, it is forced to issue a `BusUpgr` on the shared interconnect, creating unnecessary bus transactions and arbiter contention. 

In contrast, MESI utilizes a dedicated snoop feedback line (`shared` line). If a read miss detects that no other cache holds the requested block, the line transitions directly to **`Exclusive` (`E`)**. A subsequent store to an `Exclusive` line can upgrade silently to **`Modified` (`M`)** in a single clock cycle with **zero bus traffic and zero broadcast overhead**. In workloads dominated by private heap or stack data (as demonstrated in Test T1), the `E` state completely eliminates write-upgrade invalidation traffic.

### 1.3.2 Quantitative Evaluation and Performance Trade-offs
A cycle-accurate simulator provides granular visibility into architectural trade-offs that analytical models cannot capture:
- **Interconnect Contention:** By tracking `bus_busy_cycles`, granted transaction types (`BusRd`, `BusRdX`, `BusUpgr`, `Writeback`), and cache-to-cache transfers (`c2c`), we can quantify the bandwidth limits of broadcast snooping architectures.
- **False Sharing:** When independent variables used by different cores reside on the same 16-byte cache line, the coherence protocol causes the line to bounce repeatedly between caches in a storm of invalidations ("ping-pong" effect). Simulating padded versus unpadded memory layouts demonstrates how software engineering decisions impact underlying microarchitectural efficiency.
- **Scalability:** Evaluating bus arbitration delays across 2-core and 4-core configurations illustrates the physical scalability limits of shared-bus topologies, highlighting why modern high-core-count processors transition to directory-based protocols over non-broadcast networks-on-chip (NoCs).

### 1.3.3 Rigorous Hardware Verification Methodology
In complex multi-agent concurrent systems, subtle race conditions (such as concurrent upgrades or eviction-snoop races) are notoriously difficult to reproduce. By incorporating automated runtime assertion checkers and deterministic round-robin arbitration, our methodology mirrors industrial silicon pre-silicon verification, ensuring complete correctness across all edge cases.

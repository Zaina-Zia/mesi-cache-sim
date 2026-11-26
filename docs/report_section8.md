# Section 8: Test Programs and Verification Methodology

**Author:** Hiba Rafique (501846)  
**Reviewer:** Aiman Ahmad (522128)  
**Date:** 26 November 2026 (Milestone D5)  
**Course:** CS-339 Computer Architecture  

---

## 8.1 Verification Philosophy & Methodology

To ensure that the MESI cache simulator is cycle-accurate and completely free of subtle concurrency anomalies, our verification strategy pairs empirical trace replay with continuous formal invariant checking. 

Every test directory under `traces/<test>/` contains individual instruction traces per core (`core0.trace`, `core1.trace`) and an architectural expectation file (`expect.txt`).

### 8.1.1 Test Pass/Fail Criteria
A test run is deemed **PASS** if and only if all four conditions hold:
1. **Normal Termination:** The simulation runs to completion without triggering deadlock detection (10,000 cycles without progress) or spin-wait polling timeouts (100,000 cycles).
2. **Invariant 1 (Single Writer / Multiple Readers):** At any given clock cycle, for every cache line: at most one cache holds the line in `Modified` (`M`). If any cache holds the line in `M` or `Exclusive` (`E`), all other caches must hold it in `Invalid` (`I`).
3. **Invariant 2 (Latest Write via Shadow Memory):** A global shadow memory records the most recent write to each word address. Every completed `LOAD` or `WAIT` poll across all cores must match the shadow memory value.
4. **Invariant 3 (Clean Copy Equality):** Any line present in `Exclusive` (`E`) or `Shared` (`S`) across any cache must have bitwise identical contents to main memory.
5. **Architectural Assertions (`expect.txt`):** All post-simulation `VALUE` and `STATE` assertions evaluate to true.

---

## 8.2 The Core Benchmark Suites (T1 to T6)

### 8.2.1 Test T1: `private_data`
- **Architectural Purpose:** Evaluates independent memory streams and verifies the **silent `E -> M` upgrade**.
- **Trace Behavior:** Core 0 accesses addresses `0x1000..0x103C` (16 words, 4 cache lines); Core 1 accesses `0x2000..0x203C`. Each core performs 16 LOADs, 16 STOREs, and 16 verifying LOADs.
- **Microarchitectural Mechanics:** Initial read misses allocate lines in `Exclusive` (`E`) because no peer holds the data. Subsequent STOREs transition from `E` to `M` silently (1 cycle, 0 bus transactions, 0 invalidations).
- **Benchmark Result:** 44 hits, 4 misses per core (91.7% hit rate); zero coherence traffic; total BusRd = 8.

### 8.2.2 Test T2: `read_sharing`
- **Architectural Purpose:** Validates multi-core read sharing and **cache-to-cache (`c2c`) data transfer**.
- **Trace Behavior:** Core 0 issues a `LOAD 0x100` at cycle 0. Core 1 issues a `LOAD 0x100` at cycle 50.
- **Microarchitectural Mechanics:** Core 0 misses, fetches from memory, and installs `0x100` in `E`. When Core 1 reads `0x100` at cycle 50, Core 0 snoops the `BusRd`, asserts the shared signal, and supplies the line via `c2c` transfer (4 cycles). Both caches downgrade/install to `Shared` (`S`).
- **Benchmark Result:** 2 BusRd transactions; 1 cache-to-cache transfer; both caches finish in state `S`.

### 8.2.3 Test T3: `shared_counter`
- **Architectural Purpose:** Evaluates concurrent synchronization under heavy write contention using atomic operations.
- **Trace Behavior:** Both Core 0 and Core 1 issue 100 consecutive atomic increments (`INC 0x100 -`) starting at cycle 0.
- **Microarchitectural Mechanics:** Each `INC` acquires exclusive `M` ownership before incrementing the held data. Because bus transactions are atomic, updates serialize without interleaving.
- **Benchmark Result:** Final counter equals exactly 200 (`VALUE 0x100 200`). Exhibits 100 `BusRdX` transactions, 99 invalidations, and 99 `c2c` transfers.

### 8.2.4 Test T4: `producer_consumer`
- **Architectural Purpose:** Tests flag-based spin-wait synchronization (`WAIT`) and unblocking via snooped invalidations.
- **Trace Behavior:** Core 0 (producer) stores data `42` to `0x300`, then sets flag `0x410` to `1`. Core 1 (consumer) executes `WAIT 0x410 1`, followed by `LOAD 0x300` expecting `42`.
- **Microarchitectural Mechanics:** Core 1 spins on `0x410`. While the flag remains `0`, polls hit locally in `Shared` (`S`) with zero bus traffic. When Core 0 stores `1`, the snooped invalidation drops Core 1's copy to `I`. Core 1's next poll misses, observes `1`, unblocks, and loads data `42` without observing stale memory.
- **Benchmark Result:** Execution completes in 37 cycles without deadlock or timeout.

### 8.2.5 Test T5: `eviction_writeback`
- **Architectural Purpose:** Validates dirty line replacement and two-phase transaction ordering.
- **Trace Behavior:** Core 0 writes `0x100` (value 7), writes colliding address `0x200` (value 9), then reads `0x100` expecting 7. All three addresses map to cache index 0 (`bits 7:4 == 0`).
- **Microarchitectural Mechanics:** Writing `0x200` forces the eviction of dirty line `0x100`. The cache issues a `Writeback` (11 cycles) to flush dirty data to memory, followed by `BusRdX` for `0x200`. The final read of `0x100` flushes `0x200` and retrieves `7` from memory.
- **Benchmark Result:** Exactly 2 Writebacks, 2 BusRdX, 1 BusRd, and 2 memory writes.

### 8.2.6 Test T6: `upgrade_race`
- **Architectural Purpose:** Validates the grant-time rule (`onGrant()`) under simultaneous upgrade contention.
- **Trace Behavior:** Both cores hold `0x100` in `Shared` (`S`). At cycle 100, both cores simultaneously issue STORE operations.
- **Microarchitectural Mechanics:** Both caches request `BusUpgr`. The arbiter grants Core 0. Core 0's upgrade invalidates Core 1's line. When Core 1 is subsequently granted the bus, its `onGrant()` callback detects that its line is no longer `S` (it is `I`) and dynamically converts the request to `BusRdX`.
- **Benchmark Result:** BusRd = 2, BusUpgr = 1, BusRdX = 1, invalidations = 2, c2c = 2. Final state: Core 1 holds `M`, Core 0 holds `I`.

---

## 8.3 Stretch Benchmarks (T7 and T8)

- **Test T7 (`false_sharing`):** Compares unpadded stores (`0x500` and `0x504`, sharing a 16-byte line) against padded stores (`0x500` and `0x510`, occupying distinct lines). Quantifies the elimination of cache ping-pong invalidations.
- **Test T8 (`counter_nonatomic`):** Runs 100 non-atomic increments (`INC_NA`: separate `LOAD` and `STORE`) per core to empirically demonstrate lost updates and highlight why hardware atomic support is necessary.

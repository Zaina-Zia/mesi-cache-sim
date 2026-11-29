# Bug and Verification Tracking Log

**Log Owner:** Hiba Rafique (501846)  
**Project:** CS-339 Computer Architecture – MESI Cache Simulator  
**Reference:** MESI Master Plan v2, Tasks H1B.3 & H2A.2  

---

## 1. End-to-End Test Verification Status (Core Deliverables T1 to T6)

| Test ID | Test Directory | Run Date | Expected Outcome (Plan Section 8) | Actual Simulator Result | Status | Verification Notes |
|:---|:---|:---|:---|:---|:---:|:---|
| **T1** | `traces/private_data` | 24 Nov 2026 | Per core: BusRd = 4, BusRdX = 0, BusUpgr = 0, 44 hits, 4 misses (91.7% hit rate). Zero coherence traffic. | Core 0: 44 hits, 4 misses (91.7%). Core 1: 44 hits, 4 misses (91.7%). Total BusRd = 8, BusRdX = 0, BusUpgr = 0, c2c = 0, inv = 0. Total cycles = 131. | **PASS** | Validates silent `E -> M` upgrade with zero bus traffic. |
| **T2** | `traces/read_sharing` | 24 Nov 2026 | BusRd = 2, c2c = 1 (Core 0 supplies from E). Final state: `STATE 0 0x100 S`, `STATE 1 0x100 S`. Total cycles ~55. | BusRd = 2, c2c = 1, Memory Reads = 1. Core 0: 1 miss, Core 1: 1 miss. Final states verified S. Total cycles = 55. | **PASS** | Core 0 supplies line via cache-to-cache transfer; memory access bypassed. |
| **T3** | `traces/shared_counter` | 24 Nov 2026 | Both cores: 100 x `INC 0x100`. Final `VALUE 0x100 200` exactly. Heavy BusRdX / BusUpgr and c2c traffic. All invariants hold. | Final counter = 200. Total cycles = 409, Bus busy = 408 (99.8%). BusRdX = 100, invalidations = 99, c2c = 99. Each core: 50 hits, 50 misses. | **PASS** | Atomic `INC` guarantees sequential consistency with no lost updates. |
| **T4** | `traces/producer_consumer` | 24 Nov 2026 | Producer writes flag at 0x410. Consumer spins via `WAIT 0x410 1`, then reads data 0x300 expecting 42. No stale data. | `VALUE 0x300 42`, `VALUE 0x410 1`. Total cycles = 37. Consumer successfully unblocks on invalidation. All invariants hold. | **PASS** | Spin-wait (`WAIT`) polling resolves cleanly without timeout. |
| **T5** | `traces/eviction_writeback` | 24 Nov 2026 | STORE 0x100, STORE 0x200, LOAD 0x100. Writeback = 2, BusRdX = 2, BusRd = 1. Memory read gets 7 back. | Writeback = 2, BusRdX = 2, BusRd = 1, Memory writes = 2, Memory reads = 3. Final values 0x100=7, 0x200=9. Total cycles = 59. | **PASS** | Dirty victim in `M` completes Writeback before line allocation. |
| **T6** | `traces/upgrade_race` | 24 Nov 2026 | Simultaneous STORE 0x100 at cycle 100 from state `S`. Arbiter grants Core 0; Core 1's `BusUpgr` dynamically converts to `BusRdX`. Final: `VALUE 0x100 9`, Core 1 in `M`, Core 0 in `I`. | BusRd = 2, BusUpgr = 1, BusRdX = 1, c2c = 2, inv = 2. Final values and states match expect.txt exactly. Total cycles = 107. | **PASS** | Grant-time conversion rule (`onGrant()`) handles upgrade race flawlessly. |

---

## 2. Stretch Goals Verification Status (Phase 2B: T7 & T8)

| Test ID | Test Directory | Run Date | Expected Outcome (Plan Section 8) | Actual Simulator Result | Status | Verification Notes |
|:---|:---|:---|:---|:---|:---:|:---|
| **T7 (Unpadded)** | `traces/false_sharing` | 26 Nov 2026 | Core 0 writes 0x500, Core 1 writes 0x504 (same line). Severe ping-pong invalidations (~200 bus tx, ~199 inv). | BusRdX = 100, invalidations = 99, c2c = 99. Bus busy = 408 cycles (99.8% bus saturation). Total cycles = 409. Hit rate = 50.0%. | **PASS** | Demonstrates the extreme cost of unpadded false sharing across cores. |
| **T7 (Padded)** | `traces/false_sharing_padded` | 26 Nov 2026 | Core 0 writes 0x500, Core 1 writes 0x510 (different lines). 2 BusRdX, 0 invalidations, dramatic cycle reduction. | BusRdX = 2, invalidations = 0, c2c = 0. Bus busy = 24 cycles (19.5% bus utilization). Total cycles = 123 (70% faster!). Hit rate = 99.0%. | **PASS** | Proves that 16-byte padding eliminates false sharing completely. |
| **T8** | `traces/counter_nonatomic` | 30 Nov 2026 | Both cores: 100 x `INC_NA 0x100`. Demonstrates concurrent lost updates without atomic ops. | Total cycles = 505, Bus busy = 502 (99.4%). 50 BusRd, 49 BusRdX, 49 BusUpgr, 49 Mem Writes. No invariant violations. | **PASS** | Demonstrates the microarchitectural necessity of atomic `INC`. |
| **T3 (4-Core)** | `traces/shared_counter_4c` | 30 Nov 2026 | 4 cores x 100 `INC 0x100`. `VALUE 0x100 400` exactly. | Total cycles = 809, Bus busy = 808 (99.9%). 200 BusRdX, 199 inv, 199 c2c. Each core: 50% hit rate. | **PASS** | Validates 4-core arbiter scaling and bus saturation. |
| **T7 (4-Core)** | `traces/false_sharing_4c` | 30 Nov 2026 | 4 cores writing adjacent words on line `0x500` (`0x500`..`0x50C`). | Total cycles = 809, Bus busy = 808 (99.9%). 200 BusRdX, 199 inv, 199 c2c. | **PASS** | Confirms linear queuing delay on 4-core false sharing. |

---

## 3. Issues and Bugs Log

| Bug ID | Date Logged | Found By | Component | Description / Mismatch | Owner | Resolution / Status |
|:---|:---|:---|:---|:---|:---:|:---|
| **BUG-01** | 23 Nov 2026 | Aiman | `Stats::writeCsv` / `test_core.cpp` | `test_stats_and_csv` failed assertion at line 225. If an empty 0-byte `test_stats.csv` existed prior to test execution, `check.good()` returned `true`, causing `writeCsv()` to incorrectly assume the CSV header was already written, producing a headerless CSV. | Hiba | **RESOLVED**: Updated `Stats::writeCsv()` in `src/stats.cpp` to check `tellg() > 0` (file content size > 0) rather than mere existence. Added unit test for 0-byte file edge case in `test_core.cpp`. |
| **BUG-02** | 29 Nov 2026 | Aiman | `Core::tick` / `Core::handleResponse` | T8 (`INC_NA`) never issued its Step 2 `STORE` because `tick()` overwrote `current_req_.op = CpuOp::LOAD` for Step 1 before `handleResponse()` checked `current_req_.op == CpuOp::INC_NA`, leaving memory writes at 0. | Hiba | **RESOLVED**: Added dedicated `in_inc_na_` state flag in `core.h`/`core.cpp` and added `test_core_inc_na()` unit test in `tests/test_core.cpp`. Verified 49 memory writes on T8. |

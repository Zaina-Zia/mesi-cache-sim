# Trace and Expectation Format Specification

**Document Owner:** Hiba Rafique (501846)  
**Status:** Frozen after Day 0 (Sat 21 Nov 2026)  
**Reference:** MESI Master Plan v2, Section 4.4, 4.5, 4.6, 8, 9  

---

## 1. Directory Structure

Every test case resides under its own directory in `traces/<test>/`:

```
traces/<test>/
├── core0.trace      # Operations for Core 0
├── core1.trace      # Operations for Core 1
├── core2.trace      # (Optional) Core 2 for 4-core stretch tests
├── core3.trace      # (Optional) Core 3 for 4-core stretch tests
└── expect.txt       # End-of-run architectural assertions
```

---

## 2. Trace File Format (`core<N>.trace`)

Each trace file specifies a sequence of memory operations executed in-order by a specific core.

### 2.1 Line Syntax
```
<cycle> <OP> <addr> <value>
```

- Fields are separated by whitespace (spaces or tabs).
- `#` begins a comment extending to the end of the line.
- Blank lines and comment-only lines are ignored.

### 2.2 Fields Description

| Field | Type | Description |
|---|---|---|
| `<cycle>` | Decimal integer (`Cycle` / `uint64_t`) | Earliest cycle at which this operation may be issued. Cores are blocking and in-order: the actual issue cycle is $\max(\text{cycle}, \text{completion\_cycle\_of\_previous\_op} + 1)$. |
| `<OP>` | String (`CpuOp`) | Operation mnemonic: `LOAD`, `STORE`, `INC`, `WAIT`, `INC_NA`. |
| `<addr>` | Hexadecimal (`Addr` / `uint32_t`) | 16-bit word address, 4-byte aligned (bits `[1:0]` must be 0), e.g., `0x100`, `0x1000`. Memory space is `0x0000` to `0xFFFF` (64 KB). |
| `<value>` | Decimal integer or `-` | Data value to write, expected value to verify, or `-` when no value is applicable. |

For instruction scheduling, a cache hit completes in its issue cycle and a bus-serviced operation completes when its final cache response becomes available. The core can accept that response and issue the next eligible trace operation in the following tick.

### 2.3 Address Decomposition

Address breakdown according to cache architecture (Plan 4.1):
- **Offset (`bits 3:0`)**: Byte offset within the 16-byte cache line (word index is bits `[3:2]`).
- **Index (`bits 7:4`)**: Cache line index in the 16-line direct-mapped cache. Addresses sharing the same index collide (e.g., `0x100`, `0x200`, `0x300`).
- **Tag (`bits 15:8`)**: 8-bit cache tag.

---

## 3. Supported Operations (`<OP>`)

### 3.1 `LOAD <addr> <value>`
- **Description:** Read a 4-byte word at `<addr>`.
- **Value Field:**
  - `-` : No value verification is performed by the core.
  - `<decimal>` : The core verifies that the returned word equals `<decimal>`. A mismatch indicates stale or corrupted data and fails the test immediately.
- **Cache / Bus Behavior:**
  - If hit (state `M`, `E`, or `S`): completes in 1 cycle locally with no bus transaction.
  - If miss (state `I` or tag mismatch): issues `BusRd`.
    - An E or M peer can supply the line directly (`c2c`, 4 cycles). An S peer signals sharing without supplying data. The bus uses memory (12 cycles) when there is no eligible supplier.
    - The requester installs S if a peer signaled sharing or MSI mode is active. An unshared MESI fill installs E.

### 3.2 `STORE <addr> <value>`
- **Description:** Write `<value>` (decimal) to the 4-byte word at `<addr>`.
- **Value Field:** Decimal value to write into the cache line/memory.
- **Cache / Bus Behavior:**
  - If hit in `M`: completes in 1 cycle locally.
  - If hit in `E`: silent upgrade to `M` (1 cycle, 0 bus transactions, counted as a hit).
  - If hit in `S`: issues `BusUpgr` (2 cycles, invalidates other copies, transition to `M`). Counted as a miss.
  - If miss: issues `BusRdX` (4 cycles if c2c supplier, 12 cycles from memory). All other caches invalidate their copy (`invalidations++`). Line installed in state `M`.

### 3.3 `INC <addr> -`
- **Description:** Atomic increment of the word at `<addr>` by 1 (Plan 4.5).
- **Value Field:** Must be `-`.
- **Purpose:** Solves the read-modify-write coherence gap in multi-threaded counter benchmarks (Test T3).
- **Cache / Bus Behavior:**
  - The cache obtains the line in state `M` exclusively (via `BusRdX` if miss, `BusUpgr` if `S`, or hit if already `M`/`E`).
  - At the completion cycle, the cache increments the word currently held in the line by 1. Because the bus is atomic and the line is exclusively owned in `M`, no interleaving can occur.
  - Counted as one access.

### 3.4 `WAIT <addr> <value>`
- **Description:** Spin-wait polling operation for producer-consumer synchronization (Plan 4.6).
- **Value Field:** Decimal value `<value>` to wait for.
- **Cache / Bus Behavior:**
  - Performs a `LOAD` of `<addr>`.
  - If the loaded value matches `<value>`, the operation completes and the core proceeds to the next trace line.
  - If the loaded value does not match, the core issues another `LOAD` in the next cycle.
  - Each poll is a real `LOAD` that increments access/hit/miss counters in `Stats`.
  - While waiting and holding the line in state `S`, polls hit locally with 0 bus traffic. When the producer core stores to the flag, the snooped invalidation transitions the line to `I`. The consumer's subsequent poll misses, fetching the updated value via the bus.
  - **Timeout:** Elapsed cycles are measured from the first cycle in which this WAIT issues a load. Arbitration and bus stalls count toward the 100,000-cycle limit (`cfg::WAIT_TIMEOUT_CYCLES`). A response received at exactly 100,000 elapsed cycles can satisfy WAIT. At 100,001 elapsed cycles the core reports a timeout before accepting any response, even one with the requested value. Each WAIT starts its own deadline.

### 3.5 `INC_NA <addr> -`
- **Description:** Non-atomic increment (stretch goal demo T8).
- **Value Field:** Must be `-`.
- **Behavior:** The core issues a separate `LOAD`, computes `loaded_value + 1`, and issues a `STORE` in a distinct operation. Used to demonstrate lost updates and illustrate the necessity of atomic primitives like `INC`.

---

## 4. Expectation File Format (`expect.txt`)

`expect.txt` specifies end-of-simulation assertions evaluated by the `Checker` module at the end of the simulation run.

### 4.1 Syntax

Each line contains one assertion:
```
VALUE <addr> <number>
STATE <core_id> <addr> <M|E|S|I>
```

- Blank lines and comments starting with `#` are ignored.

### 4.2 Directive Definitions

1. `VALUE <addr> <number>`
   - Verifies the final value of the 32-bit word at hexadecimal `<addr>`.
   - The value is read from whichever cache holds the line in `M` state; if no cache holds the line in `M`, it is read from main memory.
   - Must equal decimal `<number>`.

2. `STATE <core_id> <addr> <M|E|S|I>`
   - Verifies the final MESI state of the cache line containing `<addr>` in core `<core_id>`'s L1 cache (`core_id` $\in \{0, 1\}$).
   - Expected state must be one of `M`, `E`, `S`, or `I`.

---

## 5. Pass / Fail Criteria

A test passes if and only if all of the following conditions are met:
1. **Normal Termination:** The simulation completes without hitting `DEADLOCK_CYCLES` (10,000 cycles without progress) or `WAIT_TIMEOUT_CYCLES` (100,000 cycles).
2. **Invariant 1 (Single Writer):** At most one cache holds a line in `M`, and if any cache holds `M` or `E`, no other cache holds the line in a valid state.
3. **Invariant 2 (Latest Write):** Every completed `LOAD` or `WAIT` poll returns the latest written value matching shadow memory.
4. **Invariant 3 (Clean Copies Match Memory):** Every cache line in state `E` or `S` has contents identical to main memory.
5. **Trace Load Checks:** Any `LOAD <addr> <val>` where `<val> != -` returned `<val>`.
6. **Expectations Verified:** Every assertion in `expect.txt` evaluates to true.

---

## 6. Test Suite Examples

### Example 1: T2 Read Sharing
`traces/read_sharing/core0.trace`:
```text
# Core 0 loads word at 0x100 at cycle 0
0 LOAD 0x100 -
```

`traces/read_sharing/core1.trace`:
```text
# Core 1 loads same word at cycle 50
50 LOAD 0x100 -
```

`traces/read_sharing/expect.txt`:
```text
STATE 0 0x100 S
STATE 1 0x100 S
```

### Example 2: T3 Shared Counter
`traces/shared_counter/core0.trace`:
```text
# 100 atomic increments on address 0x100
0 INC 0x100 -
0 INC 0x100 -
...
```

`traces/shared_counter/core1.trace`:
```text
# 100 atomic increments on address 0x100
0 INC 0x100 -
0 INC 0x100 -
...
```

`traces/shared_counter/expect.txt`:
```text
VALUE 0x100 200
```

### Example 3: T4 Producer-Consumer
`traces/producer_consumer/core0.trace`:
```text
# Producer: writes data to 0x300, then sets flag at 0x410 to 1
0 STORE 0x300 42
0 STORE 0x410 1
```

`traces/producer_consumer/core1.trace`:
```text
# Consumer: waits for flag at 0x410 to be 1, then reads 0x300 expecting 42
0 WAIT 0x410 1
0 LOAD 0x300 42
```

`traces/producer_consumer/expect.txt`:
```text
VALUE 0x300 42
VALUE 0x410 1
```

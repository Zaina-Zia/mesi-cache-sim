# MESI Cache Coherence Simulator

CS-339 Computer Architecture · NUST School of Electrical Engineering and Computer Science

Zaina Zia (501113) · Aiman Ahmad (522128) · Hiba Rafique (501846)

| Member | Project contributions |
|---|---|
| Zaina Zia | Bus, round-robin arbitration, memory, checker, integration and CLI, build, real-bus verification and waveforms. Report Sections 3, 5 and 6. |
| Aiman Ahmad | Private cache controller, MESI/MSI protocol, grant-time request handling and cache tests. Report Sections 2 and 4. |
| Hiba Rafique | Trace replay and parser, workloads, metrics, runner, plots and report assembly. Report Sections 1 and 7–10. |

## Abstract

This project models MSI and MESI for up to four cores with private direct-mapped L1 caches and a shared snooping bus. Trace replay and event-based checkers verify the tested ownership and data behavior. Eleven workload configurations passed in each protocol. The experiments show how cache-line layout and the Exclusive state affect latency and bus traffic, and how ordinary coherent accesses can lose updates when a read-modify-write sequence is split. A deliberate BusRdX snoop fault demonstrates the checker detecting two Modified owners.

## Section 1. Introduction and objectives

Private L1 caches allow cores to reuse nearby data with low latency. When several cores cache the same physical line, a write in one cache can leave obsolete copies elsewhere. A snooping coherence protocol coordinates the copies by broadcasting line requests on a shared interconnect.

This project implements a cycle-stepped C++17 model of MESI and MSI. Up to four in-order cores replay memory traces against private direct-mapped L1 caches. A shared round-robin bus serializes requests, moves data, and exposes transaction latency. The simulator checks ownership and data at defined events, then tests final word values and line states where the workload supplies expectations.

The experiments isolate silent private writes, shared reads, atomic increments, WAIT synchronization, dirty evictions and competing upgrades. Additional traces compare padded and unpadded layouts and show why atomic read-modify-write matters even in a coherent system. The deliberate BusRdX fault demonstrates that the checker detects a specific protocol violation.

## Section 2. Background

### 2.1 Cache coherence and ownership

Private caches can retain several copies of a shared physical cache line. A store in one cache can make the other copies stale unless the system coordinates reads and writes. A coherence protocol maintains a consistent order of writes to each location and ensures readers see the appropriate value for that order. A memory consistency model also specifies which orderings are visible across different locations. Coherence of individual accesses alone cannot make a software load-add-store sequence atomic. [Nagarajan et al., Chapters 2 and 6](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf)

### 2.2 Write-back and write-allocate

A write-back cache modifies its local line and delays updating backing memory. The line is dirty when the cache has a newer version than memory. An eviction or a coherence event can require that data to be written back. Write-allocate describes a separate decision: a write miss allocates space for the line in the cache. Fetching the old line on a write miss is another policy choice. This simulator uses write-back and write-allocate with fetch on write miss, preserving the other words when a store changes only one word of a line. [Jouppi, *Cache Write Policies and Performance*](https://archive.computerhistory.org/resources/access/text/2024/09/102749917-05-0002-acc.pdf#page=4)

### 2.3 Broadcast snooping and MSI/MESI

In a snooping design, peer caches observe a coherence request on a shared interconnect, consult their local tags, and respond or change their state. A shared bus provides a common request order. A write-invalidate protocol first acquires write permission by invalidating any peer copies. The permission applies to a line, so writes by different cores to different words in one line can still compete for ownership. [Nagarajan et al., Chapters 2 and 7](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf)

MSI uses Modified, Shared and Invalid states. MESI adds Exclusive to record that a clean line is held by exactly one cache. When that cache subsequently writes the line, it transitions to Modified locally. The optimization is useful for data first read and then written by the same core. The Illinois protocol is an early example of this approach on a time-shared bus. [Papamarcos and Patel, ISCA 1984](https://dl.acm.org/doi/10.1145/800015.808204) · [Nagarajan et al., §7.5](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf#page=145)

## Section 3. System architecture

The C++17 simulator replays one trace per core. It defaults to two cores and supports one to four. Each core issues trace operations in order and polls a stalled request until its private cache responds. The cache handles LOAD, STORE and atomic INC. The core implements WAIT by polling with loads and INC_NA by splitting the operation into a load and a store.

Each direct-mapped L1 cache has 16 lines of 16 bytes. Each line holds four 32-bit words. Shared main memory contains 64 KiB and starts at zero. Bits 15–8 of a 16-bit byte address encode the tag, bits 7–4 select the cache index, bits 3–0 select the byte within the line, and bits 3–2 give the word offset. Addresses 0x100 and 0x200 collide in a private cache because their indices match even though their tags differ.

```mermaid
flowchart LR
    T0["core0.trace"] --> C0["Core 0"]
    T1["core1.trace"] --> C1["Core 1"]
    C0 <--> L0["Private L1 cache 0"]
    C1 <--> L1["Private L1 cache 1"]
    L0 <--> B["Shared snooping bus and round-robin arbiter"]
    L1 <--> B
    B <--> M["64 KiB shared memory"]
    L0 -. completed accesses .-> K["Coherence checker"]
    L1 -. completed accesses .-> K
    B -. transaction completion .-> K
    M -. uncounted data inspection .-> K
    L0 -. cache events .-> S["Statistics and CSV"]
    L1 -. cache events .-> S
    B -. bus events .-> S
    M -. memory accesses .-> S
    B -. transaction signals .-> V["VCD writer"]
    L0 -. selected-line state and request .-> V
    L1 -. selected-line state and request .-> V
```

*Figure 1. Data paths and observation points in the two-core configuration.*

Each simulated cycle steps all cores, all caches, the bus and then memory. Components update counters at the associated events. The bus invokes the coherence checker at transaction completion, a cache wrapper observes completed CPU requests, and the optional waveform writer samples after the memory tick. On a bus-serviced operation, the final cache fill or upgrade makes the response available at the cache completion boundary. The core accepts it and can issue the next eligible trace operation on the following tick. A local hit completes in its issue cycle. The loop stops when all cores finish, when the progress guard or cycle limit trips, or when a functional check fails. It evaluates any supplied final expectations on completion.

The cache controller owns all state transitions. The bus arbitrates, broadcasts and supplies line data. MESI is the default. Under MSI, every read fill installs Shared, so the first store to a privately read line requires BusUpgr.

## Section 4. MESI protocol design

### 4.1 Stable states and bus requests

The controller holds one stable state per direct-mapped line (Table 4.1). A miss or upgrade can temporarily leave a core waiting for arbitration, a writeback or a fill. The cache maintains that request state separately from the stable line state and continues to snoop while waiting.

**Table 4.1. Stable MESI line states.**

| State | Meaning | CPU permission |
|---|---|---|
| M — Modified | Sole valid copy and the authoritative value; memory may be stale | Read and write locally |
| E — Exclusive | Sole valid copy, equal to memory | Read locally; write changes E to M |
| S — Shared | Clean copy, potentially held by other caches | Read locally; acquire write permission before modifying |
| I — Invalid | No usable local copy of the requested line | Fetch before reading or writing |

`BusRd` requests a readable line. `BusRdX` requests a line and write permission, invalidating peer copies. `BusUpgr` requests write permission for a resident S line and moves no payload. `Writeback` sends a dirty victim to memory and is handled without snooping peer caches.

### 4.2 Processor-triggered transitions

Table 4.2 assumes the requested address matches the local tag, or treats it as I after any necessary eviction. `WAIT` polls through the LOAD path. Atomic `INC` uses the write path and updates the current word only once it owns the line in M. `INC_NA` submits a separate LOAD and STORE.

**Table 4.2. CPU transitions for the requested line.**

| State | CPU LOAD | CPU STORE or INC |
|---|---|---|
| I | BusRd → E if unshared in MESI, otherwise S | BusRdX → M |
| S | Local hit → S | BusUpgr → M, or BusRdX → M if invalidated while waiting |
| E | Local hit → E | Local hit → M |
| M | Local hit → M | Local hit → M |

For a conflicting tag, an E or S victim is dropped silently. An M victim remains snoop-visible until its Writeback completes or a peer request takes away its dirty ownership. The controller then issues the new line's BusRd or BusRdX. A queued Writeback is cancelled at grant if the victim is no longer M, and the bus can arbitrate for the fill in the same cycle.

### 4.3 Snoop-triggered transitions

A peer's request changes the snooper's state at bus grant. The requester receives data or write permission at transaction completion.

**Table 4.3. Stable states after snooping a peer's granted request.**

| Snooper state | BusRd | BusRdX | BusUpgr |
|---|---|---|---|
| I | I, no reply data | I, no reply data | I |
| S | S, asserts shared | I, no data | I |
| E | S, supplies clean data | I, supplies clean data | Protocol assertion |
| M | S, supplies data and flushes to memory | I, supplies data; memory may remain stale | Protocol assertion |

The bus selects at most one data supplier. Under this simulator's supplier policy an E or M owner forwards a line in four cycles. S caches signal sharing and, in the absence of an E or M supplier, memory supplies the fill in twelve cycles. The M-to-S flush on BusRd overlaps the cache transfer and counts as a memory write. On BusRdX a dirty owner can forward the current data to the new owner without updating memory.

### 4.4 Upgrade races and MSI mode

Two caches can queue BusUpgr while both hold S. At grant, the winner invalidates its peer. The losing request remains in the arbiter queue, but the cache rechecks its state in `onGrant()` before the bus broadcasts it. Since the line is now I, the request becomes BusRdX and fetches current data from the new owner. The counters record the granted BusRdX.

The CLI selects MSI with `--protocol msi`, which the simulator applies to every cache. BusRd then installs S even on a private read. A later write to that line uses BusUpgr, whereas in MESI the first write can change E to M silently. The difference in read-sharing latency follows this simulator's E/M-only supplier policy. An MSI implementation can select a clean Shared supplier using a different policy. The [transition and coverage reference](mesi_table.md) lists the implementation and regression cross-checks.

## Section 5. Bus arbitration and memory timing

The bus runs one transaction at a time. Its round-robin pointer starts at core 0, selects the first pending requester at or after the pointer, and advances to the core after the selected requester, wrapping at the configured core count.

On grant, the bus copies the pending request and invokes the requesting cache's `onGrant`. A pending BusUpgr becomes BusRdX if the requester lost its Shared copy while waiting. A dirty victim may already have been downgraded or invalidated in a snoop. In that case the cache cancels the stale Writeback and queues its fill. The bus arbitrates again in the same cycle and counts launched transactions by final type.

The grant cycle is the serialization point. The bus broadcasts BusRd, BusRdX and BusUpgr to all other caches. It merges shared indications, detects multiple data suppliers as a coherence error, and takes fill data from an M or E supplier when one responds. Otherwise, fills read memory. BusUpgr carries no data. Writeback goes directly to memory and skips broadcast.

**Table 5.1. Default bus transaction latencies.**

| Operation | Arbitration | Snoop | Data | Occupied cycles |
|---|---:|---:|---:|---:|
| BusRd or BusRdX from memory | 1 | 1 | 10 | 12 |
| BusRd or BusRdX from another cache | 1 | 1 | 2 | 4 |
| BusUpgr | 1 | 1 | 0 | 2 |
| Writeback | 1 | 0 | 10 | 11 |

The table uses the default memory latency. The backing store changes and the memory counters update when the bus calls memory. A bus countdown models the delay. For latency L and grant cycle g, the occupied cycle range is g through g + L − 1. Completion occurs in the last occupied cycle, and the next grant can occur at g + L. A cache hit carries no bus latency.

An M owner serving BusRd supplies the line, becomes S and flushes that data to memory. The flush counts as a memory write and overlaps the four-cycle transfer. BusRdX transfers ownership from an M supplier while memory can remain stale. An eviction Writeback commits a dirty victim to memory before the replacement fill.

In T6 the bus grants core 0 BusUpgr at cycle 100, grants core 1 the converted BusRdX at cycle 102 and delivers that transfer at cycle 105. The workload takes 107 simulated cycles. In T5, three fills and two Writebacks occupy 58 bus cycles.

## Section 6. Verification

The checker enforces three invariants.

1. After every bus transaction, at most one cache may own a line in Modified state. A Modified or Exclusive copy must be the only valid copy.
2. The cache wrapper compares completed LOAD and WAIT responses against shadow architectural memory. STORE updates the shadow. INC must return the previous shadow value plus one before updating the shadow. The two constituent operations of INC_NA pass through the same checks.
3. After every transaction, every word of every Exclusive or Shared line must agree with backing memory. A missing Modified-to-Shared flush can trip this check.

When an `expect.txt` file is present, the simulator checks the requested final values and states. A VALUE check obtains the word from its Modified owner, if any, or from memory. A STATE check names the core, address and expected state. Failed expectations and invariant violations produce nonzero exit statuses. The no-progress guard uses completed accesses over a 10,000-cycle window. Repeated WAIT hits advance that counter. Each WAIT has a separate deadline measured from its first issue, including arbitration and bus stalls. A poll can satisfy WAIT at exactly 100,000 elapsed cycles. At 100,001 the core fails the WAIT before checking a response.

The MSVC Debug CTest run passed three unit executables and one CLI integration test. The unit suites cover FakeBus cache transitions, core replay and parsing, and real-bus arbitration, memory timing and snoops. The real-bus tests check zero-cycle Writeback cancellation and one BusRdX invalidating three sharers. Core regressions check instruction issue cycles at the cache completion boundary, WAIT deadline acceptance and rejection, and independent deadlines for consecutive WAITs. All eleven workloads passed in both protocols after the WAIT correction. Every CSV field matched the pre-change runs, and the MESI rows matched the committed CSVs.

The workload checks include 200 and 400 for the atomic counter, 42 for the producer data, 1 for its flag, and I/M ownership with value 9 for the ordinary upgrade race. The benchmark measurements and protocol comparisons appear in Section 9.

The CLI test runs T6 with and without `--inject-bug`. With injection, the bus skips snooping on BusRdX, including a BusUpgr converted at grant. The previous Modified owner remains valid when the requester installs its Modified copy. The checker reported `Inv1: two caches hold the line in M` at cycle 113, core 1, address 0x0100, with states `c0=M c1=M`. The process exited 1. Normal T6 exited 0 with core 0 Invalid, core 1 Modified, and final value 9.

The VCD checks verified signal widths, monotonic timestamps, clock edges, request visibility and occupied-cycle totals. T3, T4 and T6 show ownership handoff, flag synchronization and the upgrade race. The four-core T3 waveform showed grants to cores 0 through 3 in order. See the [demo guide](demo_and_viva.md) for signal selections and cycle windows.

**Figure 2. GTKWave capture pending.** T3 shared-counter ownership handoff at 0x100, cycles 10–20.

**Figure 3. GTKWave capture pending.** T4 producer-consumer flag at 0x410, cycles 22–35.

**Figure 4. GTKWave capture pending.** T6 upgrade race at 0x100, cycles 97–106.

## Section 7. Statistics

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

## Section 8. Workloads and experimental method

Each workload directory contains the participating cores' trace files. Tests with an `expect.txt` check final values or states on completion. Valid runs must finish successfully and pass the checks in Section 6. T8 intentionally has no committed expectation for an exact result. Its reported MESI value was verified on a temporary trace copy with an added `VALUE 0x100 102` check.

**Table 8.1. Supplied workloads and the behavior exercised.**

| ID | Workload directory | Work and checks |
|---|---|---|
| T1 | `private_data` | Each core reads, writes and rereads 16 private words across four lines. Measures the first write's silent upgrade in MESI. |
| T2 | `read_sharing` | Two cores read 0x100 at cycles 0 and 50. Checks that both finish in S and exposes the supplier policy. |
| T3 | `shared_counter` | Two cores each issue 100 atomic INCs to 0x100. Checks a final value of 200. |
| T4 | `producer_consumer` | The producer writes 42 to 0x300, then sets 0x410 to 1. The consumer waits for the flag and reads 42. |
| T5 | `eviction_writeback` | One active core stores to colliding lines 0x100 and 0x200, then rereads 0x100. Exercises two dirty writebacks. |
| T6 | `upgrade_race` | Both cores store to 0x100 at cycle 100 after sharing it. Checks the losing upgrade conversion and final state I/M with value 9. |
| T7 | `false_sharing`, `false_sharing_padded` | Two cores write 100 times each at 0x500 and 0x504 or at 0x500 and 0x510. |
| T8 | `counter_nonatomic` | Two cores each perform 100 separate load-add-store sequences on 0x100. |
| T3, four cores | `shared_counter_4c` | Four streams of 100 INCs and a final value of 400. |
| T7, four cores | `false_sharing_4c` | Four streams of 100 stores to distinct words in one line. |

The Windows MSVC Debug executable replayed all eleven workload directories in each protocol with default latencies. Each run wrote to the Bash runner's fresh output directory. This yielded separate two-core and four-core CSVs for both modes. The runner logs, committed MESI measurements and separately captured MSI measurements support the comparisons in Section 9.

## Section 9. Results and discussion

### 9.1 Two-core MESI baseline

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

### 9.2 MESI versus MSI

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

### 9.3 False sharing and atomicity

T7's words at 0x500 and 0x504 occupy one 16-byte line. Moving the second word to 0x510 places it in the next line. In MESI, padding reduced cycles from 409 to 123, BusRdX from 100 to two, invalidations from 99 to zero, and cache transfers from 99 to zero. Per-core hit rate rose from 50% to 99%.

T3's two-core atomic counter reached 200. T8 executed the same number of logical increments using separate LOAD and STORE operations, and its two-core MESI counter ended at 102. Both cores can legitimately read the same current value before either stores; the two stores can then write the same incremented value. The lost updates are consistent with the cache checks. T8 took 505 MESI cycles and 521 MSI cycles.

### 9.4 Workload growth from two to four cores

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

## Section 10. Conclusion, limitations and references

### 10.1 Conclusion

The simulator demonstrates MESI and MSI on private L1 caches with a serialized snooping bus. The workload suite reproduced clean sharing, silent exclusive writes, dirty eviction, grant-time upgrade conversion and atomic increments. The injected BusRdX fault produced two Modified owners, which invariant 1 detected. The measured workloads also show how line placement and access order influence traffic, latency and lost updates.

### 10.2 Limitations and future work

Deterministic traces model a selected set of memory operations. The system is limited to four blocking cores, small direct-mapped caches, one atomic bus and fixed latency costs. The tests and runtime checkers exercise specific behaviors at defined events. Extending the workload suite could improve coverage and support fixed-workload scaling experiments. Set-associative caches, split transactions and directory-based coherence are possible extensions to the model.

### 10.3 References

1. Nagarajan, V., Sorin, D. J., Hill, M. D., and Wood, D. A. (2020). [*A Primer on Memory Consistency and Cache Coherence*, 2nd ed.](https://pages.cs.wisc.edu/~markhill/papers/primer2020_2nd_edition.pdf). Morgan & Claypool. Chapters 2, 6 and 7.
2. Papamarcos, M. S., and Patel, J. H. (1984). [A low-overhead coherence solution for multiprocessors with private cache memories](https://dl.acm.org/doi/10.1145/800015.808204). *ISCA*, 348–354.
3. Jouppi, N. P. (1991). [*Cache Write Policies and Performance*](https://archive.computerhistory.org/resources/access/text/2024/09/102749917-05-0002-acc.pdf#page=4). Digital Equipment Corporation, Western Research Laboratory, Research Report 91/12.
4. CS-339 MESI project team (2026). *MESI Cache Coherence (C++): Master Plan*, version 2. Internal project specification.

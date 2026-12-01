# Section 4. MESI protocol design

## 4.1 Stable states and bus requests

The controller holds one stable state per direct-mapped line (Table 4.1). A miss or upgrade can temporarily leave a core waiting for arbitration, a writeback or a fill. The cache maintains that request state separately from the stable line state and continues to snoop while waiting.

**Table 4.1. Stable MESI line states.**

| State | Meaning | CPU permission |
|---|---|---|
| M — Modified | Sole valid copy and the authoritative value; memory may be stale | Read and write locally |
| E — Exclusive | Sole valid copy, equal to memory | Read locally; write changes E to M |
| S — Shared | Clean copy, potentially held by other caches | Read locally; acquire write permission before modifying |
| I — Invalid | No usable local copy of the requested line | Fetch before reading or writing |

`BusRd` requests a readable line. `BusRdX` requests a line and write permission, invalidating peer copies. `BusUpgr` requests write permission for a resident S line and moves no payload. `Writeback` sends a dirty victim to memory and is handled without snooping peer caches.

## 4.2 Processor-triggered transitions

Table 4.2 assumes the requested address matches the local tag, or treats it as I after any necessary eviction. `WAIT` polls through the LOAD path. Atomic `INC` uses the write path and updates the current word only once it owns the line in M. `INC_NA` submits a separate LOAD and STORE.

**Table 4.2. CPU transitions for the requested line.**

| State | CPU LOAD | CPU STORE or INC |
|---|---|---|
| I | BusRd → E if unshared in MESI, otherwise S | BusRdX → M |
| S | Local hit → S | BusUpgr → M, or BusRdX → M if invalidated while waiting |
| E | Local hit → E | Local hit → M |
| M | Local hit → M | Local hit → M |

For a conflicting tag, an E or S victim is dropped silently. An M victim remains snoop-visible until its Writeback completes or a peer request takes away its dirty ownership. The controller then issues the new line's BusRd or BusRdX. A queued Writeback is cancelled at grant if the victim is no longer M, and the bus can arbitrate for the fill in the same cycle.

## 4.3 Snoop-triggered transitions

A peer's request changes the snooper's state at bus grant. The requester receives data or write permission at transaction completion.

**Table 4.3. Stable states after snooping a peer's granted request.**

| Snooper state | BusRd | BusRdX | BusUpgr |
|---|---|---|---|
| I | I, no reply data | I, no reply data | I |
| S | S, asserts shared | I, no data | I |
| E | S, supplies clean data | I, supplies clean data | Protocol assertion |
| M | S, supplies data and flushes to memory | I, supplies data; memory may remain stale | Protocol assertion |

The bus selects at most one data supplier. Under this simulator's supplier policy an E or M owner forwards a line in four cycles. S caches signal sharing and, in the absence of an E or M supplier, memory supplies the fill in twelve cycles. The M-to-S flush on BusRd overlaps the cache transfer and counts as a memory write. On BusRdX a dirty owner can forward the current data to the new owner without updating memory.

## 4.4 Upgrade races and MSI mode

Two caches can queue BusUpgr while both hold S. At grant, the winner invalidates its peer. The losing request remains in the arbiter queue, but the cache rechecks its state in `onGrant()` before the bus broadcasts it. Since the line is now I, the request becomes BusRdX and fetches current data from the new owner. The counters record the granted BusRdX.

The CLI selects MSI with `--protocol msi`, which the simulator applies to every cache. BusRd then installs S even on a private read. A later write to that line uses BusUpgr, whereas in MESI the first write can change E to M silently. The difference in read-sharing latency follows this simulator's E/M-only supplier policy. An MSI implementation can select a clean Shared supplier using a different policy. The [transition and coverage reference](mesi_table.md) lists the implementation and regression cross-checks.

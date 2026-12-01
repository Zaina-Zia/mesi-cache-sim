# Section 5. Bus arbitration and memory timing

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

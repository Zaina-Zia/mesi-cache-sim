# Section 3. System architecture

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

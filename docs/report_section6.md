# Section 6. Verification

The checker enforces three invariants.

1. After every bus transaction, at most one cache may own a line in Modified state. A Modified or Exclusive copy must be the only valid copy.
2. The cache wrapper compares completed LOAD and WAIT responses against shadow architectural memory. STORE updates the shadow. INC must return the previous shadow value plus one before updating the shadow. The two constituent operations of INC_NA pass through the same checks.
3. After every transaction, every word of every Exclusive or Shared line must agree with backing memory. A missing Modified-to-Shared flush can trip this check.

When an `expect.txt` file is present, the simulator checks the requested final values and states. A VALUE check obtains the word from its Modified owner, if any, or from memory. A STATE check names the core, address and expected state. Failed expectations and invariant violations produce nonzero exit statuses. The no-progress guard uses completed accesses over a 10,000-cycle window. Repeated WAIT hits advance that counter. Each WAIT has a separate deadline measured from its first issue, including arbitration and bus stalls. A poll can satisfy WAIT at exactly 100,000 elapsed cycles. At 100,001 the core fails the WAIT before checking a response.

The MSVC Debug CTest run passed three unit executables and one CLI integration test. The unit suites cover FakeBus cache transitions, core replay and parsing, and real-bus arbitration, memory timing and snoops. The real-bus tests check zero-cycle Writeback cancellation and one BusRdX invalidating three sharers. Core regressions check instruction issue cycles at the cache completion boundary, WAIT deadline acceptance and rejection, and independent deadlines for consecutive WAITs. All eleven workloads passed in both protocols after the WAIT correction. Every CSV field matched the pre-change runs, and the MESI rows matched the committed CSVs.

| Workload | Cores | Cycles | Busy cycles | BusRd / BusRdX / BusUpgr / Writeback | Invalidations | Cache transfers |
|---|---:|---:|---:|---:|---:|---:|
| T1 private data | 2 | 131 | 96 | 8 / 0 / 0 / 0 | 0 | 0 |
| T2 read sharing | 2 | 55 | 16 | 2 / 0 / 0 / 0 | 0 | 1 |
| T3 shared counter | 2 | 409 | 408 | 0 / 100 / 0 / 0 | 99 | 99 |
| T4 producer-consumer | 2 | 37 | 36 | 3 / 2 / 0 / 0 | 1 | 3 |
| T5 eviction and writeback | 2 | 59 | 58 | 1 / 2 / 0 / 2 | 0 | 0 |
| T6 upgrade race | 2 | 107 | 22 | 2 / 1 / 1 / 0 | 2 | 2 |
| T7 false sharing | 2 | 409 | 408 | 0 / 100 / 0 / 0 | 99 | 99 |
| T7 padded | 2 | 123 | 24 | 0 / 2 / 0 / 0 | 0 | 0 |
| T8 non-atomic counter | 2 | 505 | 502 | 50 / 49 / 49 / 0 | 98 | 98 |
| T3 four-core counter | 4 | 809 | 808 | 0 / 200 / 0 / 0 | 199 | 199 |
| T7 four-core false sharing | 4 | 809 | 808 | 0 / 200 / 0 / 0 | 199 | 199 |

T3 ended at 200 on two cores and 400 on four. A temporary final expectation on a copy of T8 verified 102. In T8, separate LOAD and STORE operations can interleave across cores, so two individually coherent accesses can still lose an update. Padding reduced T7 by 286 cycles and eliminated 99 invalidations. Only 100 BusRdX transactions occurred in the unpadded run because some writes hit while the issuing core held the line.

All eleven workloads also passed under MSI. MESI T1 took 131 cycles, zero BusUpgr transactions and 44 hits / 4 misses per core. MSI T1 took 135 cycles, eight BusUpgr transactions and 40 hits / 8 misses per core. T2 took 55 cycles under MESI and 63 under MSI. This simulator takes fill data from an E or M owner, and its S caches only signal sharing. MESI's second reader therefore fetched from the first reader's E copy in 4 cycles. Under MSI the first reader held S, so both fills came from memory at 12 cycles each. The result depends on the simulator's supplier policy. An MSI implementation can allow a clean Shared cache to supply the data. T4 took 37 versus 45 cycles, and T3 took 409 cycles in both modes. The observed MSI lines never entered E in the four protocol-comparison waveforms.

The CLI test runs T6 with and without `--inject-bug`. With injection, the bus skips snooping on BusRdX, including a BusUpgr converted at grant. The previous Modified owner remains valid when the requester installs its Modified copy. The checker reported `Inv1: two caches hold the line in M` at cycle 113, core 1, address 0x0100, with states `c0=M c1=M`. The process exited 1. Normal T6 exited 0 with core 0 Invalid, core 1 Modified, and final value 9.

The VCD checks verified signal widths, monotonic timestamps, clock edges, request visibility and occupied-cycle totals. T3, T4 and T6 show ownership handoff, flag synchronization and the upgrade race. The four-core T3 waveform showed grants to cores 0 through 3 in order. See the [demo guide](demo_and_viva.md) for signal selections and cycle windows.

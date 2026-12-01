# Section 6. Verification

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

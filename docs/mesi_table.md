# MESI Transition Tables

**Owner:** Aiman (cache and MESI controller)
**Source:** Master Plan v2, Section 5. Agreed in J0.2.
**Code:** `src/cache.cpp` · **Tests:** `tests/test_cache.cpp` (fake bus)

> Reviewed against the merged controller and bus in December 2026. The last column gives representative coverage. Full workload measurements are in [Section 9](report_section9.md).

"Shared" means another cache holds a valid copy at the grant. The cache owns every state change; the bus only moves transactions.

## Processor side (this core's own access)

| Current | Access | Bus action | Next state | Notes | Unit test | Representative coverage |
|---|---|---|---|---|---|---|
| I | Read | BusRd | E if not shared, else S (MSI: always S) | Data from supplier or memory | `test_read_miss_no_sharer_installs_E`, `test_read_miss_shared_installs_S`, `test_read_miss_supplied_by_cache` | T1, T2, T4 |
| I | Write | BusRdX | M | Write applied at completion | `test_write_miss_BusRdX_installs_M` | T4, T5, T7 |
| I | INC | BusRdX | M | +1 on the data held at completion | `test_inc_paths`, `test_inc_uses_data_at_completion` | T3 |
| S | Read | none | S | Hit | `test_read_miss_shared_installs_S` | Cache unit test |
| S | Write / INC | BusUpgr | M | Converted to BusRdX if the line became I while waiting | `test_write_hit_S_BusUpgr_to_M`, `test_inc_paths`, `test_T6_upgrade_race` | T6 (STORE); cache unit test (INC) |
| E | Read | none | E | Hit | `test_read_miss_no_sharer_installs_E` | T1 |
| E | Write / INC | none | M | Silent upgrade, no bus | `test_write_hit_E_silent_to_M`, `test_inc_paths` | T1 (first STORE on each private line); cache unit test (INC) |
| M | Read / Write / INC | none | M | Hit | `test_read_hit_in_M`, `test_write_hit_M_silent`, `test_inc_paths` | T1, T3, T7 |
| M (victim) | Miss on same index | Writeback, then fill | Fill state per the I rows | Cancel the Writeback if no longer M at grant | `test_T5_eviction_writeback`, `test_writeback_cancelled_after_snoop`, `test_snoop_finds_victim_during_writeback_wait` | T5 (completed); real-bus unit test (cancelled) |
| E or S (victim) | Miss on same index | fill only | Fill state per the I rows | Victim dropped silently | `test_clean_victim_dropped_silently` | Cache unit test |

## Snoop side (another core's transaction seen on the bus)

| Current | Snooped | Next state | Supplies data? | Notes | Unit test | Representative coverage |
|---|---|---|---|---|---|---|
| M | BusRd | S | Yes (cache-to-cache) | Memory updated at the same time (flush) | `test_snoop_M_BusRd_flush` | T4 |
| M | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation. Memory is not updated | `test_snoop_BusRdX_invalidates` | T3, T6, T7 |
| M | BusUpgr | impossible | - | Assert: a requester in S means nobody else is in M | `test_snoop_impossible_BusUpgr_asserts` | Cache unit test |
| E | BusRd | S | Yes (cache-to-cache) | Memory already correct | `test_T2_read_sharing` | T2, T6 |
| E | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation | `test_snoop_BusRdX_invalidates` | T4 |
| E | BusUpgr | impossible | - | Assert | `test_snoop_impossible_BusUpgr_asserts` | Cache unit test |
| S | BusRd | S | No | Asserts the shared line. S copies never supply data | `test_snoop_S_BusRd_asserts_shared_no_supply` | Real-bus unit test |
| S | BusRdX | I | No | Counts as an invalidation | `test_snoop_BusRdX_invalidates` | Real-bus unit test |
| S | BusUpgr | I | No | Counts as an invalidation | `test_snoop_S_BusUpgr_invalidates`, `test_T6_upgrade_race` | T6 |
| I | any | I | No | Nothing to do | covered by every miss test | Normal miss paths |
| any | Writeback | unchanged | - | Writebacks are not snooped | `test_writeback_not_snooped` | T5 exercises the real bus path without broadcast |

## Grant-time rule (plan 4.7), `Cache::onGrant()`

| Pending request | Line state at grant | Result |
|---|---|---|
| BusUpgr | still S | Keep |
| BusUpgr | I (invalidated while waiting) | Convert to BusRdX |
| Writeback | victim still M | Keep, send latest victim data |
| Writeback | victim S or I (a snoop flushed or took it) | Cancel (return false), drop the victim, raise the fill |
| BusRd / BusRdX | any | Keep |

## MSI mode (A2B.1, plan §4.10)

The CLI accepts `--protocol msi` and `Simulator` sets the selected protocol on every cache before replay. MSI read fills install S, including private reads. The first write after a private MSI read uses BusUpgr, while a private MESI read installs E and allows a silent upgrade. In this implementation E and M are eligible data suppliers. An S responder signals sharing without supplying data, so the MSI second read in T2 fetches from memory. Other MSI designs may forward from Shared under a different supplier policy.

The `test_msi_private_read_installs_S`, `test_msi_vs_mesi_T1_traffic` and `test_msi_never_uses_E_two_cores` cases exercise the differences. The merged CLI passed all 11 workloads in both modes. Measured results, including T8 at 505 MESI and 521 MSI cycles, are in [Section 9](report_section9.md).

## Four caches (A2B.2)

The fake bus covers BusRdX and BusUpgr invalidating three sharers and a four-cache atomic increment test. The real bus also checks four simultaneous requesters and one BusRdX invalidating three sharers. The supplied four-core counter and false-sharing traces pass in both modes. Each takes 809 cycles, with 808 busy cycles and 199 invalidations. The counter checks a final value of 400. See [cache tests](../tests/test_cache.cpp), [real-bus tests](../tests/test_bus.cpp) and [four-core results](report_section9.md).

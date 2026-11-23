# MESI Transition Tables

**Owner:** Aiman (cache and MESI controller)
**Source:** Master Plan v2, Section 5. Agreed in J0.2.
**Code:** `src/cache.cpp` · **Tests:** `tests/test_cache.cpp` (fake bus)

"Shared" means another cache holds a valid copy at the grant. The cache owns every state change; the bus only moves transactions.

## Processor side (this core's own access)

| Current | Access | Bus action | Next state | Notes | Unit test |
|---|---|---|---|---|---|
| I | Read | BusRd | E if not shared, else S | Data from supplier or memory | `test_read_miss_no_sharer_installs_E`, `test_read_miss_shared_installs_S`, `test_read_miss_supplied_by_cache` |
| I | Write | BusRdX | M | Write applied at completion | `test_write_miss_BusRdX_installs_M` |
| I | INC | BusRdX | M | +1 on the data held at completion | `test_inc_paths`, `test_inc_uses_data_at_completion` |
| S | Read | none | S | Hit | `test_read_miss_shared_installs_S` |
| S | Write / INC | BusUpgr | M | Converted to BusRdX if the line became I while waiting | `test_write_hit_S_BusUpgr_to_M`, `test_inc_paths`, `test_T6_upgrade_race` |
| E | Read | none | E | Hit | `test_read_miss_no_sharer_installs_E` |
| E | Write / INC | none | M | Silent upgrade, no bus | `test_write_hit_E_silent_to_M`, `test_inc_paths` |
| M | Read / Write / INC | none | M | Hit | `test_read_hit_in_M`, `test_write_hit_M_silent`, `test_inc_paths` |
| M (victim) | Miss on same index | Writeback, then fill | Fill state per the I rows | Cancel the Writeback if no longer M at grant | `test_T5_eviction_writeback`, `test_writeback_cancelled_after_snoop`, `test_snoop_finds_victim_during_writeback_wait` |
| E or S (victim) | Miss on same index | fill only | Fill state per the I rows | Victim dropped silently | `test_clean_victim_dropped_silently` |

## Snoop side (another core's transaction seen on the bus)

| Current | Snooped | Next state | Supplies data? | Notes | Unit test |
|---|---|---|---|---|---|
| M | BusRd | S | Yes (cache-to-cache) | Memory updated at the same time (flush) | `test_snoop_M_BusRd_flush` |
| M | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation. Memory is not updated | `test_snoop_BusRdX_invalidates` |
| M | BusUpgr | impossible | - | Assert: a requester in S means nobody else is in M | `test_snoop_impossible_BusUpgr_asserts` |
| E | BusRd | S | Yes (cache-to-cache) | Memory already correct | `test_T2_read_sharing` |
| E | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation | `test_snoop_BusRdX_invalidates` |
| E | BusUpgr | impossible | - | Assert | `test_snoop_impossible_BusUpgr_asserts` |
| S | BusRd | S | No | Asserts the shared line. S copies never supply data | `test_snoop_S_BusRd_asserts_shared_no_supply` |
| S | BusRdX | I | No | Counts as an invalidation | `test_snoop_BusRdX_invalidates` |
| S | BusUpgr | I | No | Counts as an invalidation | `test_snoop_S_BusUpgr_invalidates`, `test_T6_upgrade_race` |
| I | any | I | No | Nothing to do | covered by every miss test |
| any | Writeback | unchanged | - | Writebacks are not snooped | `test_writeback_not_snooped` |

## Grant-time rule (plan 4.7), `Cache::onGrant()`

| Pending request | Line state at grant | Result |
|---|---|---|
| BusUpgr | still S | Keep |
| BusUpgr | I (invalidated while waiting) | Convert to BusRdX |
| Writeback | victim still M | Keep, send latest victim data |
| Writeback | victim S or I (a snoop flushed or took it) | Cancel (return false), drop the victim, raise the fill |
| BusRd / BusRdX | any | Keep |

Row-by-row review against the code (A2A.5) is still to do on D5.

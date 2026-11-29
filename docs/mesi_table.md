# MESI Transition Tables

**Owner:** Aiman (cache and MESI controller)
**Source:** Master Plan v2, Section 5. Agreed in J0.2.
**Code:** `src/cache.cpp` · **Tests:** `tests/test_cache.cpp` (fake bus)

> **Reviewed 28 Nov 2026 (A2A.5).** Every row of the processor, snoop and grant-time tables was checked against `src/cache.cpp`. All rows match the code.
> The *End to end* column names the traces that actually take each transition, with how many times. It comes from temporary logging in a scratch copy (never committed), over MESI runs of all 9 tests in `traces/` plus the temporary 4-core test `share4` (see [Four caches](#four-caches-a2b2)). "unit only" means no trace reaches the row.
> `counter_nonatomic` shows reads only: in these runs the core sent only the LOAD half of each `INC_NA` to the cache, so its counts will change once the STORE half is issued.

"Shared" means another cache holds a valid copy at the grant. The cache owns every state change; the bus only moves transactions.

## Processor side (this core's own access)

| Current | Access | Bus action | Next state | Notes | Unit test | End to end |
|---|---|---|---|---|---|---|
| I | Read | BusRd | E if not shared, else S (MSI: always S) | Data from supplier or memory | `test_read_miss_no_sharer_installs_E`, `test_read_miss_shared_installs_S`, `test_read_miss_supplied_by_cache` | `private_data` 8, `producer_consumer` 3, `share4` 3, `read_sharing` 2, `upgrade_race` 2, `counter_nonatomic` 2, `eviction_writeback` 1 (14 installed E, 7 installed S) |
| I | Write | BusRdX | M | Write applied at completion | `test_write_miss_BusRdX_installs_M` | `false_sharing` 100, `producer_consumer` 2, `eviction_writeback` 2, `false_sharing_padded` 2, `share4` 1 |
| I | INC | BusRdX | M | +1 on the data held at completion | `test_inc_paths`, `test_inc_uses_data_at_completion` | `shared_counter` 100 |
| S | Read | none | S | Hit | `test_read_miss_shared_installs_S` | `counter_nonatomic` 197 |
| S | Write / INC | BusUpgr | M | Converted to BusRdX if the line became I while waiting | `test_write_hit_S_BusUpgr_to_M`, `test_inc_paths`, `test_T6_upgrade_race` | Write: `upgrade_race` 2 (1 BusUpgr kept, 1 converted to BusRdX at grant). INC: unit only |
| E | Read | none | E | Hit | `test_read_miss_no_sharer_installs_E` | `private_data` 24, `counter_nonatomic` 1 |
| E | Write / INC | none | M | Silent upgrade, no bus | `test_write_hit_E_silent_to_M`, `test_inc_paths` | Write: `private_data` 8. INC: unit only |
| M | Read / Write / INC | none | M | Hit | `test_read_hit_in_M`, `test_write_hit_M_silent`, `test_inc_paths` | Read: `private_data` 32. Write: `false_sharing_padded` 198, `false_sharing` 100, `private_data` 24. INC: `shared_counter` 100 |
| M (victim) | Miss on same index | Writeback, then fill | Fill state per the I rows | Cancel the Writeback if no longer M at grant | `test_T5_eviction_writeback`, `test_writeback_cancelled_after_snoop`, `test_snoop_finds_victim_during_writeback_wait` | `eviction_writeback` 2 (both Writebacks kept). Cancel: unit only |
| E or S (victim) | Miss on same index | fill only | Fill state per the I rows | Victim dropped silently | `test_clean_victim_dropped_silently` | unit only |

## Snoop side (another core's transaction seen on the bus)

| Current | Snooped | Next state | Supplies data? | Notes | Unit test | End to end |
|---|---|---|---|---|---|---|
| M | BusRd | S | Yes (cache-to-cache) | Memory updated at the same time (flush) | `test_snoop_M_BusRd_flush` | `producer_consumer` 2 |
| M | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation. Memory is not updated | `test_snoop_BusRdX_invalidates` | `shared_counter` 99, `false_sharing` 99, `upgrade_race` 1 |
| M | BusUpgr | impossible | - | Assert: a requester in S means nobody else is in M | `test_snoop_impossible_BusUpgr_asserts` | unit only (never seen, as expected) |
| E | BusRd | S | Yes (cache-to-cache) | Memory already correct | `test_T2_read_sharing` | `read_sharing` 1, `upgrade_race` 1, `counter_nonatomic` 1, `share4` 1 |
| E | BusRdX | I | Yes (cache-to-cache) | Counts as an invalidation | `test_snoop_BusRdX_invalidates` | `producer_consumer` 1 |
| E | BusUpgr | impossible | - | Assert | `test_snoop_impossible_BusUpgr_asserts` | unit only (never seen, as expected) |
| S | BusRd | S | No | Asserts the shared line. S copies never supply data | `test_snoop_S_BusRd_asserts_shared_no_supply` | `share4` 2 |
| S | BusRdX | I | No | Counts as an invalidation | `test_snoop_BusRdX_invalidates` | `share4` 3 |
| S | BusUpgr | I | No | Counts as an invalidation | `test_snoop_S_BusUpgr_invalidates`, `test_T6_upgrade_race` | `upgrade_race` 1 |
| I | any | I | No | Nothing to do | covered by every miss test | all 10 runs: BusRd 19, BusRdX 7 (no BusUpgr met an I copy) |
| any | Writeback | unchanged | - | Writebacks are not snooped | `test_writeback_not_snooped` | unit only for `snoop()`: the real bus never snoops a Writeback (`Bus::launch`), e.g. the 2 in `eviction_writeback` |

## Grant-time rule (plan 4.7), `Cache::onGrant()`

| Pending request | Line state at grant | Result |
|---|---|---|
| BusUpgr | still S | Keep |
| BusUpgr | I (invalidated while waiting) | Convert to BusRdX |
| Writeback | victim still M | Keep, send latest victim data |
| Writeback | victim S or I (a snoop flushed or took it) | Cancel (return false), drop the victim, raise the fill |
| BusRd / BusRdX | any | Keep |

## MSI mode (A2B.1, plan 4.10)

MSI is MESI with E removed. The only code change is in `Cache::onBusComplete()`: a BusRd fill installs E only in MESI with no other copy, otherwise S. So E never appears, and the first write to privately read data takes the S row (BusUpgr) instead of the silent E upgrade. A line read by one cache is also later supplied by memory, because S copies never supply. The snoop table, the grant-time rule and Writebacks are unchanged. Select it with `Cache::setProtocol(Protocol::MSI)`; the default is MESI.

`--protocol msi` only reaches the cache once `src/simulator.cpp` calls `caches_.back()->setProtocol(opt_.protocol);` (not in main yet). The numbers below come from a scratch copy with that one line added.

Unit tests:
- `test_msi_private_read_installs_S`: one MSI cache, LOAD gives S, then STORE gives M with 1 BusRd + 1 BusUpgr; 0 hits, 2 misses.
- `test_msi_vs_mesi_T1_traffic`: T1 pattern on one cache. MESI: 4 BusRd, 0 BusUpgr, 44 hits, 4 misses. MSI: 4 BusRd, 4 BusUpgr, 40 hits, 8 misses.
- `test_msi_never_uses_E_two_cores`: two MSI caches LOAD one line: both S, no cache-to-cache transfer; one INC leaves M and I with the right value.

End to end, all 9 traces PASS in both modes with the checker on, and the logging run saw no E state in any MSI run. MESI / MSI:

| Test | Cycles | BusRd | BusRdX | BusUpgr | c2c |
|---|---|---|---|---|---|
| `private_data` | 131 / 135 | 8 / 8 | 0 / 0 | 0 / 8 | 0 / 0 |
| `read_sharing` | 55 / 63 | 2 / 2 | 0 / 0 | 0 / 0 | 1 / 0 |
| `shared_counter` | 409 / 409 | 0 / 0 | 100 / 100 | 0 / 0 | 99 / 99 |
| `producer_consumer` | 37 / 45 | 3 / 3 | 2 / 2 | 0 / 0 | 3 / 2 |
| `eviction_writeback` | 59 / 59 | 1 / 1 | 2 / 2 | 0 / 0 | 0 / 0 |
| `upgrade_race` | 107 / 107 | 2 / 2 | 1 / 1 | 1 / 1 | 2 / 1 |
| `false_sharing` | 409 / 409 | 0 / 0 | 100 / 100 | 0 / 0 | 99 / 99 |
| `false_sharing_padded` | 123 / 123 | 0 / 0 | 2 / 2 | 0 / 0 | 0 / 0 |
| `counter_nonatomic` | 115 / 123 | 2 / 2 | 0 / 0 | 0 / 0 | 1 / 0 |

MSI costs more only where E helped. `private_data` pays one BusUpgr per line. In `read_sharing`, `producer_consumer`, `upgrade_race` and `counter_nonatomic`, a line held by one reader now comes from memory (12 cycles) instead of that reader's E copy (4 cycles); in `upgrade_race` that happens before cycle 100, so its total is unchanged. Tests that write lines straight from I are identical.

## Four caches (A2B.2)

Unit tests (fake bus, four real caches):
- `test_4cache_BusRdX_invalidates_three_sharers`: caches 0-2 LOAD 0x100 (all S), cache 3 STOREs: exactly 1 BusRdX, 3 invalidations, three I and one M.
- `test_4cache_BusUpgr_invalidates_three_sharers`: all four LOAD 0x200 (all S), cache 1 INCs: 1 BusUpgr, 3 invalidations, the other three I.
- `test_4cache_counter`: 4 caches x 50 INC on 0x100 with rotating bus priority: exactly one cache ends in M with value 200.

End to end with `--cores 4` (scratch copy, temporary tests not in `traces/`), checker on: all PASS in both protocols.

| Test | Traces | Expect | MESI | MSI |
|---|---|---|---|---|
| `counter4` | cores 0-3 each 50 x `0 INC 0x100 -` | `VALUE 0x100 200` | 409 cycles, 100 BusRdX, 99 c2c, 99 invalidations | same |
| `share4` | cores 0/1/2 `LOAD 0x200` at cycles 0/20/40, core 3 `100 STORE 0x200 9` | `VALUE 0x200 9`, cores 0-2 I, core 3 M | 113 cycles, 3 BusRd, 1 BusRdX, 1 c2c, 3 invalidations | 113 cycles, 3 BusRd, 1 BusRdX, 0 c2c, 3 invalidations |

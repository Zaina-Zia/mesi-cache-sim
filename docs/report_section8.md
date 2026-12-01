# Section 8. Workloads and experimental method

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

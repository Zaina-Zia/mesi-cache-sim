# Integration and submission status

Updated 2 December 2026. PR #10 merged at `8cf019b` and PR #11 merged at `7cb5114`. The latter includes the approved WAIT correction. The documentation, runner and results changes below are verified locally and await review. The proposed Master Plan v3 schedule remains **awaiting team approval**.

| Tasks | Owner | Status and evidence | Remaining work |
|---|---|---|---|
| Z0.1–Z0.4 | Zaina | Skeleton, configuration and interfaces verified in Debug | — |
| Z0.5, J0.2 | Team | Historical freeze still unverified. The first main merge with all header families was `0724a18` on 24 November. `ef0b60a` added the integration build and LineData compatibility change. | Check historical build evidence, team records and remote tag state before selecting a tag. |
| Z1A.1–Z1A.6, Z1B.1–Z1B.4 | Zaina | Bus, memory, round robin, simulator, checker wiring and CLI verified. The system no-progress guard still reports a separate failure. | — |
| Z2A.1–Z2A.6, Z2B.1–Z2B.2 | Zaina | Checker, final expectations, injected failure, timing, real-bus four-core behavior and VCD support verified. PRs #10 and #11 are merged. | — |
| Z2B.3 | Zaina | T3, T4 and T6 VCD contents and cycle windows were validated. The three GTKWave screenshots remain pending. | Capture all three views using the [demo guide](demo_and_viva.md) and insert Figures 2–4. |
| Z2A.7, Z3.1–Z3.2 | Zaina | Sections 3, 5 and 6 reconciled with the approved timing rules. Diagram and protocol reviewed. | Team sign-off on the compiled report. |
| A0.1–A2A.5, A2B.1–A2B.2 | Aiman | Cache, snoop behavior, grant-time validation, MSI and four-cache cases verified. Both protocol modes pass all workloads. | — |
| A2A.6, A3.1 | Aiman | Background and protocol sections complete. [Transition tables](mesi_table.md) reflect the merged implementation and current coverage. | Team review. |
| H1A.1–H1A.6 | Hiba | Trace replay, tests and CSV verified. The team retained cache-completion issue timing and approved elapsed WAIT timing. The correction and targeted regressions merged in PR #11. | — |
| H2A.1–H2A.4 | Hiba | Windows Git Bash runner verified with MSVC for both protocols and core counts. Missing and failed workloads report failure and exit 1. Logs and CSVs are generated under `build/`. | — |
| H2B.1–H2B.5, H3.1–H3.3, H4.1–H4.4 | Hiba | Two- and four-core MESI baselines reproduced, MSI CSVs and comparison published in the working tree, results plots reviewed, and all 10 report sections assembled. README CMD and Git Bash commands tested from a fresh local source copy. | Review the deliverables, insert screenshots, and export a paginated copy if required. |
| Z3.3 | Team | **Code freeze pending.** The verified implementation and local documentation are ready for review. | Agree on the final revision and have the project lead handle freeze operations. |
| Z4.1 | Zaina | A fresh source copy passed the documented Windows build, CTest, sample commands and full Git Bash run. | Repeat verification on the final agreed checkout. |
| Z4.2, J10.1 | Team | Demo and viva guide available. The README VCD and injected T6 commands reproduced the expected behavior. | Hold the walkthrough and rehearse the live demonstration. |
| Z4.3 | Zaina | Final packaging and submission verification pending. | Verify the final archive, report and required attachments against submission instructions. |

## Verified timing and results

- Operation completion for trace scheduling is the cache completion boundary. A cold LOAD granted at cycle 0 completes in the cache at cycle 11. The core accepts the response and can issue the next eligible instruction at cycle 12.
- WAIT measures elapsed cycles from first issue, including arbitration and bus stalls. A matching response can satisfy WAIT at 100,000 elapsed cycles. At 100,001 the core rejects the response and reports a timeout. The 10,000-cycle no-progress guard remains separate.
- MSVC Debug CTest passed all four entries. The Git Bash runner passed all 22 combinations. All 390 CSV fields matched the previously verified results, and the MESI outputs matched the committed baselines. T8's MESI value of 102 was rechecked on a temporary trace copy.
- The measured unpadded T7 result is 100 BusRdX requests and 99 invalidations, versus the plan's approximate 200 requests and 199 invalidations. The supplied traces allow some stores to hit while a core retains ownership.
- The two-to-four-core experiment keeps 100 operations per core, so total work doubles. The final report treats it as workload growth and leaves fixed-workload speedup for future experiments.

## Master Plan v3 proposal

The schedule and plan revision are still **awaiting team approval**. Incorporate the approved cache completion boundary and elapsed WAIT rule, and record the measured T7 result. The team can revise the proposed dates after agreeing on the remaining work.

| Proposed date | Milestone |
|---|---|
| 5 December | Capture Figures 2–4 and review historical interface-freeze evidence |
| 7 December | Review the complete report and demo, approve any v3 schedule updates |
| 8 December | Agree on the final revision and code freeze |
| 9 December | Verify a fresh checkout and rehearse the demo |
| 10 December | Inspect the final package and submit when required |

## Submission checklist

- [ ] Capture the three GTKWave views and insert them into the report.
- [ ] Approve the final report and Master Plan v3 schedule. Verify historical interface-freeze evidence.
- [ ] Agree on the final code-freeze revision and repeat Debug CTest and both protocol suites from that checkout.
- [ ] Complete the walkthrough and demo rehearsal.
- [ ] Export the paginated report if required. Verify the final archive, including source, traces, tests, plots and waveform evidence, then submit.

# Integration and submission status

Review date 1 December 2026. The proposed master plan v3 schedule is awaiting team approval. Version 2 requires verification, merge to main and checklist sign-off before marking a task done.

| Task ID | Requirement | Owner | Status and evidence | Remaining work / dependency | Proposed date |
|---|---|---|---|---|---|
| Z0.1–Z0.4 | Skeleton, parameters and interfaces | Zaina | Implemented and verified by Debug build and bus tests | Sign off against team records | Dec 2 |
| Z0.5, J0.2 | Agree and freeze interfaces | Team | Historical approval unverified. The first main merge with all header families was `0724a18` on Nov 24. `ef0b60a` added the integration build and LineData compatibility change. | Check historical build and team approval before choosing a tag. Local tag list is empty. | Dec 2 |
| Z1A.1–Z1A.6 | Bus, arbitration, memory, timing and checker skeleton | Zaina | Verified in Debug with custom memory timing and four competing cores | Review and merge | Dec 3 |
| Z1B.1–Z1B.4 | Simulator, deadlock guard, CLI and checker hook | Zaina | Verified with all 11 workloads, a deadlock probe and a LOAD-mismatch probe | Resolve core timing questions with Hiba | Dec 4 |
| Z2A.1–Z2A.4 | Invariants, final checks and cache-to-cache path | Zaina | T2–T6 passed. Bus unit tests cover flushes; T8 probe confirms final check failure and success. | Review and merge | Dec 4 |
| Z2A.5–Z2A.6 | Injection and timing audit | Zaina | Injected T6 exited 1 with two M owners. Default regressions match committed CSVs. | Review core timing and rerun if it changes | Dec 4 |
| Z2B.1 | Four-core simulator | Zaina | Both workloads passed; T3 reached 400. Real-bus tests cover grant order and three sharers invalidated by one BusRdX. | Review and merge | Dec 4 |
| Z2B.2 | VCD writer | Zaina | Programmatically checked on two and four cores | Review and merge | Dec 4 |
| Z2B.3 | Three GTKWave captures | Zaina | VCDs and cycle windows verified. GTKWave was unavailable locally. | Capture screenshots with GTKWave | Dec 5 |
| Z2A.7, Z3.1–Z3.2 | Sections 3, 5 and 6 and Section 4 review | Zaina | Sections and editable diagram drafted from measurements; Aiman's transition table reviewed | Aiman and Hiba review; Hiba compiles the report | Dec 6 |
| A1.1–A2A.5, A2B.1–A2B.2 | Cache, grant handling, MSI and four-cache tests | Aiman | Cache suite passed; all supplied workloads passed in both modes | Refresh integration evidence in transition table | Dec 5 |
| A2A.6, A3.1 | Background and protocol sections | Aiman | Transition-table source exists. Sections 2 and 4 in the compiled report are placeholders. | Supply final prose to Hiba | Dec 5 |
| H1A.1–H1A.6 | Replay, parsing, statistics and tests | Hiba | Core suite passed. Timing observations below. | Confirm intended semantics and approve any source or plan revisions | Dec 4 |
| H2A.1–H2A.4 | Runner, baseline results and methodology | Hiba | T1–T6 reproduced. Runner has Windows, tracked-output and missing-directory issues. | Update runner and retest | Dec 5 |
| H2B.1–H2B.5, H3.1–H3.3 | Stretch results, plots and report assembly | Hiba | T7/T8, MSI and four-core results reproduced. Compiled report lacks several sections and the MSI comparison. | Reconcile results and compile final report | Dec 6 |
| H4.1–H4.4 | README, formatting and final runs | Hiba | README is a placeholder. Final formatting and frozen runs are pending. | Document Windows commands and verify the report | Dec 7 |
| Z3.3 | Code freeze | Team | Requires team approval | Resolve findings and agree on a green revision | Dec 8 |
| Z4.1 | Fresh clone using README | Zaina | Blocked by the placeholder. A clean source copy can be built with the demo guide. | Repeat in a final clone using the updated README | Dec 9 |
| Z4.2, J10.1 | Demo and 20-minute walkthrough | Team | Operator script, waveform windows and viva questions prepared | Rehearse and hold the walkthrough | Dec 9 |
| Z4.3 | Package, verify and submit | Zaina | Local candidate source package prepared separately | Add compiled report and captures, verify the final ZIP and submit | Dec 10 |

## Owner review

**Aiman.** The transition table agrees with tested grant conversion, cache-to-cache transfer and MSI behavior. The note that the MSI CLI is disconnected can be updated after the integration lands. Its historical T8 comparison of 115/123 cycles covers the LOAD-only version. Current T8 takes 505/521 cycles. The compiled report still needs Sections 2 and 4.

**Hiba.** The README needs build and run instructions. The Bash runner misses `build/Debug/mesi_sim.exe`, deletes tracked `results/stats.csv` and skips missing traces. Add the Windows executable path, place runs under an ignored directory, and report a failure when a listed trace is absent. Section 9's MESI tables match the reruns. Add the MSI comparison and the measured T8 value 102. Describe T8 as two individually coherent loads that can occur before either STORE. Limit the scaling conclusion to the supplied 2- and 4-core runs. T1 has eight silent E-to-M transitions across both cores, one per line. Later stores hit M. T7 moves core 1's address by 12 bytes from 0x504 to 0x510, which places it on the next 16-byte line.

**Hiba, core timing.** Master plan §4.4 schedules the next trace operation at least one cycle after the previous operation completes. A one-core probe with a cycle-0 LOAD and cycle-0 STORE to the same line installed E at the end of cycle 11. In cycle 12 the core accepted the LOAD response and issued the STORE in the same tick, which changed E to M. The trace finished after 13 cycles. Confirm whether completion refers to the cache completing its fill or the core accepting the response. If the latter, gate next-operation issue until cycle 13 and rerun the baselines. Plan §4.6 specifies elapsed WAIT cycles, whereas an unsatisfied WAIT after an initial memory miss reported `100001 polls`. The core's counter excludes cycles stalled on bus transactions. Measure elapsed time from WAIT start if the team adopts the literal deadline.

**Zaina.** The plan's unpadded T7 estimate was roughly 200 transactions and 199 invalidations. The supplied traces, CSV and reruns show 100 and 99 with 50 hits per core. Retain the measured data. Sections 3, 5 and 6 are ready for teammate review as separate files.

## Proposed v3 change log entry (awaiting team approval)

Version 3 draft, 1 December 2026. Shift the remaining milestones to the proposed dates above and retain all scoped deliverables. Record the observed core replay and WAIT timing differences for team resolution. Freeze only after the agreed revision passes verification. Incorporate this entry and the approved dates into a new plan version after team approval.

## Submission checklist

- [ ] Agree on core timing and WAIT semantics and record approved changes.
- [ ] Complete the README and build a final clean checkout by following its instructions.
- [ ] Capture the three GTKWave views and assemble the compiled report with figures.
- [ ] Verify Debug CTest, two- and four-core traces, both protocols, and the injected failure on the agreed revision.
- [ ] Check package contents for source, tests, traces, scripts, tracked results, report and waveform evidence. Exclude local build files, the private stats backup and the external master plan.
- [ ] Open and build the extracted final ZIP, check the report, and submit with the demo video if required.

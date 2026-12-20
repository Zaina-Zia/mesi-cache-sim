# MESI Cache Coherence Simulator

A C++17, cycle-stepped simulator for a shared-memory multicore system. It replays per-core memory traces, models MSI or MESI coherence on a snooping bus, and checks ownership and data correctness. The supplied workloads demonstrate private data, read sharing, atomic updates, producer-consumer synchronization, and competing writes.

## Team

| Member | Contributions |
|---|---|
| Zaina Zia (501113) | Bus and round-robin arbitration, memory, coherence checker, simulator integration, CLI, build, real-bus verification, VCD and architecture report |
| Aiman Ahmad (522128) | L1 cache controller, MESI transitions and grant handling, MSI mode, cache tests and protocol documentation |
| Hiba Rafique (501846) | Trace replay, parser, statistics, workload generation, regression runner, plots and report compilation |

CS-339 Computer Architecture, NUST SEECS.

## Architecture

Each of the 1–4 blocking cores has a private, direct-mapped, write-back and write-allocate L1 with 16 lines of 16 bytes. The cores share 64 KiB of zero-initialized memory. The broadcast bus grants one transaction at a time in round-robin order. A local hit takes one cycle. Default bus latencies are 12 cycles for a memory fill, four for a cache-supplied fill, two for an upgrade, and 11 for a dirty writeback.

| Path | Contents |
|---|---|
| `src/`, `main.cpp` | Simulator components and CLI |
| `tests/` | Core, cache and real-bus tests plus the checker negative test |
| `traces/` | Per-core instructions and optional final-state checks |
| `scripts/` | Workload generator, Bash runner and plot generator |
| `results/` | Verified CSV baselines and report plots |
| `docs/` | Report, protocol tables, trace specification and demo guide |

## Build and test on Windows

Install CMake 3.21 or newer and Visual Studio 2022 Build Tools with the C++ desktop workload. Run from the repository root in **Windows CMD**. The instructions use the Visual Studio 2022 generator. [CMake generator documentation](https://cmake.org/cmake/help/latest/generator/Visual%20Studio%2017%202022.html)

```cmd
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The build produces `build\Debug\mesi_sim.exe`. CTest runs `test_bus`, `test_cache`, `test_core`, and `test_injected_bug`. Git Bash is required only for the workload runner. Python with Matplotlib is required only to regenerate the plots.

## Run the simulator

Use a new output directory for each data collection session. The simulator appends results to its CSV.

```cmd
mkdir build\examples
build\Debug\mesi_sim.exe --trace-dir traces\private_data --protocol mesi --out build\examples\mesi.csv
build\Debug\mesi_sim.exe --trace-dir traces\private_data --protocol msi --out build\examples\msi.csv
build\Debug\mesi_sim.exe --trace-dir traces\shared_counter_4c --cores 4 --out build\examples\four-core.csv
```

| Option | Meaning |
|---|---|
| `--trace-dir DIR` | Required directory containing `core0.trace` through the selected core count and any `expect.txt` |
| `--cores N` | Number of cores, 1–4. Default 2. |
| `--protocol mesi\|msi` | Coherence mode. Default MESI. |
| `--out FILE.csv` | Append statistics to this file. The CLI default is `results/stats.csv`. Pass an ignored output path when verifying. Use a separate file for each core count. |
| `--max-cycles N` | Positive simulation cap. Default 10,000,000 cycles. |
| `--vcd FILE` | Emit a waveform at this path. Create its parent directory first. |
| `--vcd-addr ADDR` | Decimal or hexadecimal address of the observed line. Defaults to zero and requires `--vcd` when specified. |
| `--inject-bug` | Suppress BusRdX snooping for the checker demonstration. |

From **Git Bash**, run the Windows build across all supplied workloads as follows:

```bash
bash scripts/run_all.sh both all
```

The first argument is `mesi`, `msi`, or `both`; the second is `2`, `4`, or `all`. Defaults are `mesi 2`. The runner prints a fresh `build/regression-*` directory with per-workload logs and separate CSVs per protocol and core count. A missing workload or failed run makes the script return a nonzero status.

## Traces and workloads

A trace line is `<earliest-cycle> <OP> <hex-word-address> <value-or->`. The supported operations are `LOAD`, `STORE`, atomic `INC`, polling `WAIT`, and non-atomic `INC_NA`. Addresses are four-byte aligned. Lines can contain `#` comments. An optional `expect.txt` supplies final `VALUE` and `STATE` checks. See the [trace specification](docs/trace_format.md).

| Workload | Purpose |
|---|---|
| T1 `private_data` | Private reads and silent E-to-M writes |
| T2 `read_sharing` | Shared reads and supplier selection |
| T3 `shared_counter`, `shared_counter_4c` | Atomic increments, 200 and 400 final counts |
| T4 `producer_consumer` | Flag polling, data visibility after synchronization |
| T5 `eviction_writeback` | Dirty conflict eviction and refill |
| T6 `upgrade_race` | Grant-time BusUpgr-to-BusRdX conversion |
| T7 `false_sharing`, `false_sharing_padded`, `false_sharing_4c` | Line contention and padding |
| T8 `counter_nonatomic` | Lost updates with separate LOAD and STORE |

## Waveforms and checker demonstration

Run these in CMD after creating `build\examples` above.

```cmd
build\Debug\mesi_sim.exe --trace-dir traces\upgrade_race --out build\examples\wave.csv --vcd build\examples\upgrade-race.vcd --vcd-addr 0x100
build\Debug\mesi_sim.exe --trace-dir traces\upgrade_race --out build\examples\injected.csv --inject-bug
```

Open the VCD in GTKWave using **File → Open New Tab**. In the `mesi` scope, add the clock, cycle, bus owner/type/address, and both cores' state and request-valid signals. Inspect cycles 97–106 for the upgrade race. See the [demo guide](docs/demo_and_viva.md) for encodings and T3/T4 windows.

Normal T6 prints `RESULT: PASS upgrade_race`. Injected T6 intentionally exits 1 with `Inv1: two caches hold the line in M` at `0x0100`. The [demo guide](docs/demo_and_viva.md) includes CMD and PowerShell scripts that check the diagnostic.

## Measured results

- T1 took 131 MESI cycles and 135 MSI cycles. MESI's first store to each of the eight private lines upgraded silently. MSI issued eight BusUpgr requests.
- T2 took 55 MESI cycles and 63 MSI cycles. This simulator forwards from E or M and uses memory for clean Shared-only requests.
- Two-core MESI T7 took 409 cycles with 99 invalidations. Padding reduced it to 123 cycles with zero invalidations.
- Atomic T3 reached 200 on two cores and 400 on four. The two-core MESI non-atomic T8 ended at 102.

See the [editable final report](docs/final_report.md), [transition tables](docs/mesi_table.md), and [integration status](docs/integration_status.md).

## Limitations

The simulator replays fixed traces rather than executing full programs. It models blocking direct-mapped caches, a single atomic shared bus, fixed transaction latencies and up to four cores. The experiments use deterministic traces. The 2-to-4-core comparison doubles the amount of work at a constant 100 operations per core. Runtime invariant checks apply at defined events and the tested traces cover selected scenarios.

## Optional GUI

The MESI Cache Coherence Laboratory runs the existing simulator in Streamlit. It provides cycle playback, an architectural diagram, waveforms, performance comparisons, and a verification dashboard. See the [GUI setup guide](gui/README.md) for Windows CMD installation and launch commands.

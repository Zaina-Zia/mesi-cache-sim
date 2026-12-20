# MESI Cache Coherence Laboratory

The optional Streamlit dashboard runs the existing C++17 MESI/MSI simulator and displays the artifacts it produces. It also reads the committed performance baselines and lets you run the project’s verification suites. You can continue to build and use the CLI independently.

## Install and launch on Windows

Use Windows CMD from the repository root. The commands assume Python 3.14, CMake on PATH, and Visual Studio 2022 Build Tools with the Desktop development with C++ workload.

```cmd
cd /d C:\Users\DELL\Documents\mesi-cache-sim
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Debug
py -3.14 -m venv build\gui-venv
build\gui-venv\Scripts\python.exe -m pip install --only-binary=:all: -r gui\requirements.txt
build\gui-venv\Scripts\python.exe -m streamlit run gui\app.py
```

Open http://127.0.0.1:8501 if the browser does not open automatically. The install was tested with CPython 3.14.0 on Windows x64 using Streamlit 1.58.0 and Plotly 6.5.2. Pip resolved Windows wheels for the transitive dependencies, including NumPy, pandas and PyArrow. The commands call the virtual environment directly, so activation is optional. To activate it in CMD, use `call build\gui-venv\Scripts\activate.bat`.

Use the pinned Starlette 1.0.0 with Streamlit 1.58.0. With Starlette 1.10.0 the media-aware gzip middleware can send a static response body before its headers. If the server logs an ASGI response-start error, reinstall the requirements above and restart Streamlit.

## Use the laboratory

### Simulation

Choose MESI or MSI, the workload’s core count and one of its suggested tracked addresses. Each run displays its measured cycle count, bus utilization, L1 hit rate and transaction count. Expand the performance counters for per-core hits and misses, bus transactions by type, invalidations, cache transfers and memory traffic.

Play or step through the recorded cycles, enter a cycle number, scrub the timeline, or use the event buttons. The amber connection highlights the active bus owner. The timing view uses the same cycle cursor and preserves the rising and falling clock edges. Drag to zoom, scroll to adjust the scale or double-click to reset the range. The architecture and event inspector refresh without rerunning the simulator.

### Classroom walkthrough

- Start with T1 under MESI and use **Next event** to inspect the tracked line. Repeat with MSI to see how write permission changes. The four-state legend stays visible in either mode. MSI never enters Exclusive.
- For T6 under MESI, track `0x100` and jump to cycle 100. Step through 101 and 102, then jump to 105. At 102 Core 1 has the BusRdX grant while both tracked copies are Invalid. At 105 Core 1 holds Modified. Switch to **Waveform** at 102 to find the same sample at tick 1025.
- Compare T7 with its padded variant in **Performance**. For a four-core demonstration choose T3 and use **Next event** to follow grants. Collapse the sidebar for more space on a narrow projector.
- The completion banner identifies the displayed recording. Changing the sidebar prepares the next run. Leaving Simulation pauses playback and retains draft inputs in this browser session. Reset playback returns to the first sample. Reset visualization clears the recording.

| Preset | Cores | Suggested address | What to observe |
| --- | ---: | --- | --- |
| T1 Private data | 2 | `0x1000` or `0x2000` | Exclusive fills and the first local write |
| T2 Read sharing | 2 | `0x100` | First and second readers |
| T3 Atomic shared counter | 2 or 4 | `0x100` | Grants passing among cores |
| T4 Producer–consumer | 2 | `0x410` flag or `0x300` data | Polling and synchronization |
| T5 Dirty eviction | 2 | `0x100` or `0x200` | Dirty writebacks for colliding lines |
| T6 Upgrade race | 2 | `0x100` | BusUpgr at cycle 100, BusRdX at 102 in MESI |
| T7 False sharing | 2 or 4 | `0x500` | Distinct words on one line |
| T7 False sharing, padded | 2 | `0x500` or `0x510` | Independent lines |
| T8 Non-atomic counter | 2 | `0x100` | Separate load and store operations |

Select **Custom** to edit one trace per core for one to four cores. An idle core can have an empty trace. The editor validates the documented [trace format](../docs/trace_format.md) and writes the traces under the run directory. It enforces a 100,000-cycle cap on custom runs. Download statistics, waveforms and console logs under **Run artifacts and console**.

### Performance and verification

**Performance** compares MESI and MSI, padded and unpadded false sharing, two- and four-core workload growth, and atomic and non-atomic increments. The four-core runs double total work at constant work per core. Charts support PNG export through Plotly and standalone interactive HTML downloads.

**Verification** runs the four CTest entries, replays all 22 workload/protocol combinations or runs the normal and injected upgrade race. The injected case must return the same two-Modified-owner diagnostic checked by the project’s CTest. The console shows the checker’s actual output and exit code.

## Implementation and recording limits

- `app.py` owns the controls and session state. Timed Streamlit fragments advance the selected cycle.
- `simulator_runner.py` locates the executable, validates inputs and starts the CLI with a subprocess argument list. Run outputs live under `build\gui-runs\run-*`. The runner checks Debug, the build root and common release configurations. The CTest button uses the Debug configuration.
- `vcd_parser.py` reads signal declarations, timescale, unknowns and value changes. It samples each rising edge after applying all changes at that timestamp. This matches the simulator’s end-of-cycle convention. Event interpretations compare adjacent samples.
- `visualizer.py` renders the topology and the Plotly timing view. `analytics.py` reads the native CSV schema and computes rates from measured counters.

The waveform records one selected 16-byte cache line per core. It includes the granted bus owner, type and address plus per-core request-valid bits. Cache contents, memory values, fill sources and the original pending request type are outside the capture. Two adjacent identical bus tuples can hide a transaction boundary. Checker aborts can occur before the failing cycle is written. For captures over 5,000 cycles, the timing view offers a window around the cursor. Playback and the original VCD remain available for the entire capture.

## Test and troubleshoot

Build the simulator first and run the GUI tests from the repository root.

```cmd
set "PYTHONPATH=gui"
build\gui-venv\Scripts\python.exe -m unittest discover -s gui\tests -v
ctest --test-dir build -C Debug --output-on-failure
```

The tests exercise the parser, validation, failure handling, real CLI invocation and event derivation. They rerun all 22 baseline combinations and compare every CSV counter and waveform cycle count. The 2- and 4-core recordings also exercise the recorded ownership handoffs.

- **Missing simulator** — Run the CMake build command above and check for `build\Debug\mesi_sim.exe`.
- **Missing CTest** — Add the CMake bin folder to PATH and launch Streamlit from a new terminal.
- **Port occupied** — Append `--server.port 8502` to the launch command.
- **Missing Python module** — Install the requirements with `build\gui-venv\Scripts\python.exe` and use that interpreter to launch.
- **Failed trace** — Open the console to see the simulator diagnostic. For custom traces, review the reported core and line number.
- **Generated runs accumulating** — Keep any artifacts you need and clean up old directories under `build\gui-runs` after closing the application.

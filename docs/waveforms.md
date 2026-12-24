# Waveforms and coherence checks

## Windows Debug build

Run from the project root in PowerShell or CMD with CMake and Visual Studio Build Tools 2022 available.

```powershell
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

## Generate waveforms and verify fault detection

Both versions create a new output directory under `build` for the CSV, waveforms and injection log.

### PowerShell

```powershell
$demo = Join-Path "build" ("demo-" + (Get-Date -Format "yyyyMMdd-HHmmss-fff"))
New-Item -ItemType Directory -Path $demo | Out-Null
$sim = ".\build\Debug\mesi_sim.exe"
$csv = Join-Path $demo "stats.csv"

& $sim --trace-dir traces/shared_counter --out $csv --vcd (Join-Path $demo "shared_counter.vcd") --vcd-addr 0x100
if ($LASTEXITCODE -ne 0) { throw "T3 failed" }
& $sim --trace-dir traces/upgrade_race --out $csv --vcd (Join-Path $demo "upgrade_race.vcd") --vcd-addr 0x100
if ($LASTEXITCODE -ne 0) { throw "T6 failed" }
& $sim --trace-dir traces/producer_consumer --out $csv --vcd (Join-Path $demo "producer_consumer.vcd") --vcd-addr 0x410
if ($LASTEXITCODE -ne 0) { throw "T4 failed" }
& $sim --trace-dir traces/shared_counter_4c --cores 4 --out $csv --vcd (Join-Path $demo "shared_counter_4c.vcd") --vcd-addr 0x100
if ($LASTEXITCODE -ne 0) { throw "Four-core T3 failed" }
& $sim --trace-dir traces/private_data --protocol mesi --out $csv
if ($LASTEXITCODE -ne 0) { throw "MESI T1 failed" }
& $sim --trace-dir traces/private_data --protocol msi --out $csv
if ($LASTEXITCODE -ne 0) { throw "MSI T1 failed" }
Import-Csv $csv | Format-Table test, protocol, cores, total_cycles, BusRd, BusRdX, BusUpgr, invalidations

$injectLog = Join-Path $demo "injected.log"
& $sim --trace-dir traces/upgrade_race --out $csv --inject-bug 2> $injectLog
$injectExit = $LASTEXITCODE
Get-Content -LiteralPath $injectLog
if ($injectExit -ne 1 -or
    -not (Select-String -LiteralPath $injectLog -SimpleMatch -Quiet "CHECKER FAILURE: Inv1: two caches hold the line in M") -or
    -not (Select-String -LiteralPath $injectLog -SimpleMatch -Quiet "addr=0x0100") -or
    -not (Select-String -LiteralPath $injectLog -SimpleMatch -Quiet "states: c0=M c1=M")) {
    throw "Expected Invariant 1 to report both caches in M at 0x0100 and exit 1"
}
```

### Windows CMD

Save the following block as a `.cmd` file and run it from the project root in CMD.

```cmd
@echo off
setlocal
set "demo=build\demo-cmd-%RANDOM%-%RANDOM%"
mkdir "%demo%" || exit /b 1
set "sim=.\build\Debug\mesi_sim.exe"
set "csv=%demo%\stats.csv"

"%sim%" --trace-dir traces/shared_counter --out "%csv%" --vcd "%demo%\shared_counter.vcd" --vcd-addr 0x100 || exit /b 1
"%sim%" --trace-dir traces/upgrade_race --out "%csv%" --vcd "%demo%\upgrade_race.vcd" --vcd-addr 0x100 || exit /b 1
"%sim%" --trace-dir traces/producer_consumer --out "%csv%" --vcd "%demo%\producer_consumer.vcd" --vcd-addr 0x410 || exit /b 1
"%sim%" --trace-dir traces/shared_counter_4c --cores 4 --out "%csv%" --vcd "%demo%\shared_counter_4c.vcd" --vcd-addr 0x100 || exit /b 1
"%sim%" --trace-dir traces/private_data --protocol mesi --out "%csv%" || exit /b 1
"%sim%" --trace-dir traces/private_data --protocol msi --out "%csv%" || exit /b 1
type "%csv%"

set "injectLog=%demo%\injected.log"
"%sim%" --trace-dir traces/upgrade_race --out "%csv%" --inject-bug 2>"%injectLog%"
set "injectExit=%ERRORLEVEL%"
type "%injectLog%"
if not "%injectExit%"=="1" exit /b 1
findstr /l /c:"CHECKER FAILURE: Inv1: two caches hold the line in M" "%injectLog%" >nul || exit /b 1
findstr /l /c:"addr=0x0100" "%injectLog%" >nul || exit /b 1
findstr /l /c:"states: c0=M c1=M" "%injectLog%" >nul || exit /b 1
exit /b 0
```

T3 should satisfy the final-value checks for 200 on two cores and 400 on four. Normal T6 should pass in 107 cycles. Injected T6 should show the warning and the invariant 1 diagnostic with both caches holding M at 0x0100. T1 should show eight additional BusUpgr transactions under MSI.

## Waveform display

Open each file with `gtkwave <path-to-vcd>`. Expand the `mesi` scope and add `clk`, `cycle`, `bus_busy`, `bus_owner`, `bus_type`, `bus_addr`, the core states and the request-valid signals. Display `cycle` and `bus_owner` as unsigned decimal and `bus_addr` as hexadecimal. The address selector defaults to 0x0000 and rounds down to the containing line.

Bus type codes are idle 0, BusRd 1, BusRdX 2, BusUpgr 3 and Writeback 4. Owner codes 0–3 are core IDs, and 7 is idle. State codes are I 0, S 1, E 2 and M 3. The clock starts low at 0 ns. The first complete signal sample is at 5 ns, and each rising edge at `10 × cycle + 5 ns` records end-of-cycle state. Bus occupancy includes the completion cycle. A request-valid bit shows whether that core still has a request after arbitration.

| File | Sample window | Expected behavior |
|---|---|---|
| `shared_counter.vcd` | Cycles 10–20, 105–205 ns | Core 0 installs M at 11. Core 1's BusRdX starts at 12, invalidates core 0 immediately and installs M at 15. |
| `upgrade_race.vcd` | Cycles 97–106, 975–1065 ns | Core 0 wins BusUpgr at 100 with core 1 pending. Core 1 wins the converted BusRdX at 102 and reaches M at 105. |
| `producer_consumer.vcd` | Cycles 22–35, 225–355 ns | The flag reader installs E at 23, loses it at 24, refills by 31 and issues the data BusRd at 0x300 in cycle 32. |

The T4 trace and final expectation verify the data value of 42.

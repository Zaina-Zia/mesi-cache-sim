import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from analytics import load_baselines, read_stats
from simulator_runner import WORKLOADS, find_executable, parse_address, run_simulation, validate_trace
from vcd_parser import derive_events, parse_vcd
from visualizer import architecture, legend


class ParserTests(unittest.TestCase):
    def test_unknowns_and_rising_edge_sampling(self):
        data = """$timescale
  1 ns
$end
$comment Observed cache line 256 (decimal). $end
$scope module mesi $end
$var wire 1 ! clk $end
$var wire 64 0 cycle $end
$var wire 1 & bus_busy $end
$var wire 3 | bus_owner $end
$var wire 3 + bus_type $end
$var wire 16 - bus_addr $end
$var wire 2 xx c0_state $end
$var wire 1 y c0_request_valid $end
$upscope $end
$enddefinitions $end
#0
$dumpvars
0!
bx 0
x&
bzzz |
bX +
bX -
bx xx
zy
$end
#05
1!
b0 0
#10
0!
#15
1!
b1 0
1&
b0 |
b10 +
b100000000 -
b11 xx
1y
#20
0!
"""
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "sample.vcd"
            path.write_text(data, encoding="ascii")
            wave = parse_vcd(path)
        first, second = wave.samples
        self.assertEqual(wave.timescale, "1ns")
        self.assertEqual(wave.widths["bus_addr"], 16)
        self.assertEqual(wave.line, 256)
        self.assertEqual((first.time, first.cycle, first.states, first.requests), (5, 0, (None,), (None,)))
        self.assertIsNone(first.busy)
        self.assertEqual(second.transaction, (0, 2, 256))
        self.assertEqual(second.states, (3,))
        self.assertEqual(wave.changes["clk"], [(0, 0), (5, 1), (10, 0), (15, 1), (20, 0)])
        self.assertTrue(any("request-valid" in event.recorded for event in derive_events(wave)[1]))

    def test_bad_csv(self):
        with tempfile.TemporaryDirectory() as folder:
            path = Path(folder) / "broken.csv"
            path.write_text("test,protocol,cores\nexample,mesi,2\n", encoding="ascii")
            with self.assertRaisesRegex(ValueError, "CSV row 2"):
                read_stats(path)


class ValidationTests(unittest.TestCase):
    def test_address_range(self):
        self.assertEqual(parse_address("0XFFFF"), 65535)
        self.assertEqual(parse_address("00410"), 410)
        for address in ("-1", "0x10000", "65_535", "10000h", "", "65536"):
            with self.subTest(address=address), self.assertRaises(ValueError):
                parse_address(address)

    def test_custom_grammar(self):
        validate_trace("# comment\n0 LOAD 0100 -\n1 STORE 0x100 4294967295\n2 WAIT 0100 4\n2 INC 0100 -\n3 INC_NA 0100 -", 0)
        for line in ("0 STORE 0x100 -", "0 INC 0x100 1", "0 LOAD 0x101 -", "0 FOO 0x100 -",
                     "0x1 LOAD 0x100 -", "0 WAIT 0x100 4294967296", "0 LOAD 10000 -", "0 LOAD 0x100"):
            with self.subTest(line=line), self.assertRaisesRegex(ValueError, "Core 3, line 2"):
                validate_trace(f"# header\n{line}", 3)

    def test_incompatible_workload(self):
        with self.assertRaisesRegex(ValueError, "exactly"):
            run_simulation(WORKLOADS[0], "mesi", 4, "0x1000")

    def test_missing_executable(self):
        with tempfile.TemporaryDirectory() as folder:
            with self.assertRaisesRegex(FileNotFoundError, "Simulator executable missing"):
                find_executable(Path(folder))

    def test_launch_failure(self):
        with patch("simulator_runner.subprocess.run", side_effect=OSError("Test launch failure")):
            run = run_simulation(WORKLOADS[0], "mesi", 2, "0x1000")
        self.assertIsNone(run.returncode)
        self.assertIn("Test launch failure", run.log.read_text(encoding="utf-8"))


class SimulatorTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.exe = find_executable()
        cls.baselines = load_baselines()

    def test_all_22_runs_match_baselines_and_waveform(self):
        self.assertEqual(len(self.baselines), 22)
        for protocol in ("mesi", "msi"):
            for workload in WORKLOADS:
                with self.subTest(protocol=protocol, workload=workload.name):
                    run = run_simulation(workload, protocol, workload.cores, workload.addresses[0])
                    self.assertTrue(run.passed, run.stderr)
                    self.assertIn(f"RESULT: PASS {workload.name}", run.stdout)
                    self.assertEqual(Path(run.command[0]), self.exe)
                    self.assertEqual(Path(run.command[run.command.index("--out") + 1]), run.csv)
                    stats, = read_stats(run.csv)
                    self.assertEqual(stats, self.baselines[protocol, workload.name])
                    wave = parse_vcd(run.vcd)
                    self.assertEqual(len(wave.samples), stats.counts["total_cycles"])
                    self.assertEqual(sum(sample.busy for sample in wave.samples), stats.counts["bus_busy_cycles"])
                    self.assertEqual(len(wave.samples[0].states), workload.cores)
                    self.assertEqual(wave.samples[-1].time, 10 * (len(wave.samples) - 1) + 5)
                    if protocol == "msi":
                        self.assertTrue(all(2 not in sample.states for sample in wave.samples))
                    if workload.name == "shared_counter_4c":
                        self.assertEqual([wave.samples[c].owner for c in (0, 12, 16, 20)], [0, 1, 2, 3])

    def test_upgrade_race_transitions(self):
        workload = next(item for item in WORKLOADS if item.name == "upgrade_race")
        run = run_simulation(workload, "mesi", 2, "0x100")
        wave = parse_vcd(run.vcd)
        self.assertEqual(wave.samples[100].transaction, (0, 3, 256))
        self.assertEqual(wave.samples[102].transaction, (1, 2, 256))
        diagram = architecture(wave.samples[102], wave.line, wave.samples[101])
        self.assertEqual(diagram.count("<b>I</b>Invalid"), 2)
        self.assertIn("Core 1 &middot; BusRdX", diagram)
        self.assertNotIn("Modified", diagram)
        for name in ("Modified", "Exclusive", "Shared", "Invalid"):
            self.assertIn(f"<b>{name[0]}</b>{name}", legend())
        self.assertEqual(wave.samples[105].states, (0, 3))
        events = derive_events(wave)
        self.assertTrue(any("owner · Core 0 → Core 1" in event.recorded for event in events[102]))
        self.assertTrue(any("became Invalid" in event.interpretation for event in events[102]))
        self.assertFalse(any("converted" in event.interpretation for event in events[102]))

    def test_failed_run_and_expected_injection(self):
        workload = next(item for item in WORKLOADS if item.name == "upgrade_race")
        failed = run_simulation(workload, "mesi", 2, "0x100", max_cycles=1)
        self.assertEqual(failed.returncode, 4)
        self.assertIn("TIMEOUT", failed.stderr)
        self.assertFalse(failed.expected_violation)
        injected = run_simulation(workload, "mesi", 2, "0x100", inject=True)
        self.assertTrue(injected.expected_violation, injected.stderr)
        self.assertFalse(injected.csv.exists())
        self.assertIn("cycle=113", injected.stderr)

    def test_custom_run_is_isolated(self):
        run = run_simulation(None, "mesi", 3, "256",
                             custom_traces=("0 STORE 0x100 7", "", "30 LOAD 0x100 7"))
        self.assertTrue(run.passed, run.stderr)
        self.assertIn("RESULT: PASS custom", run.stdout)
        self.assertTrue((run.directory / "custom" / "core2.trace").is_file())
        self.assertEqual(len(parse_vcd(run.vcd).samples[0].states), 3)


if __name__ == "__main__":
    unittest.main()

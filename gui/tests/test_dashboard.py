import unittest
from pathlib import Path

from streamlit.testing.v1 import AppTest

from analytics import rate


class DashboardTests(unittest.TestCase):
    def test_metrics_and_seek_controls(self):
        app = AppTest.from_file(str(Path(__file__).resolve().parents[1] / "app.py"))
        app.run()
        next(button for button in app.button if button.label == "Run simulation").click().run()
        self.assertFalse(app.exception)
        run = app.session_state["run"]
        stats = app.session_state["recording"].stats
        expected = {
            "Execution cycles": f"{stats.counts['total_cycles']:,}",
            "Bus utilization": f"{rate(stats.counts['bus_busy_cycles'], stats.counts['total_cycles']):.1f}%",
            "L1 hit rate": f"{stats.hit_rate:.1f}%",
            "Bus transactions": f"{stats.traffic:,}",
        }
        self.assertEqual({item.label: item.value for item in app.metric}, expected)
        app.number_input[0].set_value(64).run()
        self.assertEqual(app.slider[0].value, 64)
        app.slider[0].set_value(26).run()
        self.assertEqual(app.number_input[0].value, 26)
        next(button for button in app.button if button.label == "Next event").click().run()
        self.assertGreater(app.slider[0].value, 26)
        self.assertEqual(run.directory, app.session_state["run"].directory)
        self.assertFalse(app.exception)

    def test_custom_draft_survives_navigation(self):
        app = AppTest.from_file(str(Path(__file__).resolve().parents[1] / "app.py")).run()
        app.radio(key="source").set_value("Custom").run()
        trace = "0 STORE 0x100 3"
        app.text_area(key="instructions_0").set_value(trace).run()
        next(item for item in app.radio if item.label == "Laboratory").set_value("Performance").run()
        next(item for item in app.radio if item.label == "Laboratory").set_value("Simulation").run()
        self.assertFalse(app.exception)
        self.assertEqual(app.text_area(key="instructions_0").value, trace)

    def test_upgrade_demo_renders_both_runs(self):
        app = AppTest.from_file(str(Path(__file__).resolve().parents[1] / "app.py")).run()
        app.radio[0].set_value("Verification").run()
        next(button for button in app.button if button.label == "Run upgrade race and injection").click().run()
        self.assertFalse(app.exception)
        self.assertIn("Expected invariant violation detected.", [item.value for item in app.success])
        self.assertTrue(any("two caches hold the line in M" in item.value for item in app.code))

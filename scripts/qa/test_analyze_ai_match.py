"""Regression tests for the trace-analysis metrics."""
import unittest
from analyze_ai_match import analyze


class AnalyzerTest(unittest.TestCase):
    def test_reports_costs_units_and_construction_separately(self):
        report = analyze([
            "GX_DEPOSIT 0 2 10000",
            "GX_ECON 30 2 5000 2 3 Expanding",
            "GX_DEATH 40 2 12 31 3 TestTank",
            "GX_DEATH 50 3 13 30 2 Factory",
            "GX_DEATH 60 2 14 32 -1 Unknown",
            "GX_BUILT 70 2 22 10 10 Factory",
            "GX_ORDER 80 2 13 Factory 3 0 10 10",
            "GX_ECON 90 2 4000 2 3 Expanding",
        ], {"TestTank": {"cost": 800}, "Factory": {"cost": 2000, "structure": True}})
        p = report["players"]["2"]
        self.assertEqual(p["nominal_value_lost"], 800)
        self.assertEqual(p["nominal_value_destroyed"], 2000)
        self.assertEqual(p["structures_destroyed"], 1)
        self.assertEqual(p["mean_cash"], 4500)
        self.assertEqual(p["construction_by_type"], {"Factory": 1})
        self.assertEqual(p["sortie_jets_ordered"], 3)
        self.assertEqual(report["unknown_costs"], {"Unknown": 1})


if __name__ == "__main__":
    unittest.main()

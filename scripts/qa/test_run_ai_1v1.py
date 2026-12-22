"""Regression tests for the paired-seed replay matrix."""
import unittest
from run_ai_1v1 import FIXTURES, completion, expected_frame, make_case
from run_ai_suite import synthetic, verify_recorded


class MatrixTest(unittest.TestCase):
    def test_fixtures_contain_two_ai_seats_and_expected_duration(self):
        fixtures = list(FIXTURES.glob("*.rep"))
        self.assertEqual(len(fixtures), 2)
        for path in fixtures:
            data = path.read_bytes()
            self.assertEqual(expected_frame(data), 54000)
            updated = make_case(data, 11111, 195)
            self.assertIn(b"GX=195;", updated)
            self.assertIn(b"SD=11111;", updated)
            self.assertIn(b"S=CX,", updated)
            self.assertNotIn(b"S=H", updated)
            self.assertEqual(expected_frame(updated), 54000)

    def test_tournament_island_matrix_is_official_map_and_fixed_seed(self):
        fixtures = sorted((FIXTURES.parent / "tournament-island").glob("*.rep"))
        self.assertEqual(len(fixtures), 4)
        for path in fixtures:
            data = path.read_bytes()
            self.assertIn(b"M=07maps/tournament island;", data)
            self.assertIn(b"MC=12BE477C;MS=130668;", data)
            self.assertNotIn(b"S=H", data)
            self.assertEqual(expected_frame(data), 54000)
            self.assertIn(b"GX=197;", make_case(data, 11111, 197))

    def test_suite_preserves_fixture_and_pairs_seed_and_rule(self):
        data = next(FIXTURES.glob("*.rep")).read_bytes()
        for seed in (0, 76543220, 0xffffffff):
            for rules in (208, 212):
                paired = synthetic(data, rules, frames=18000, seed=seed)
                self.assertIn(b"SD=%d;" % seed, paired)
                self.assertIn(b"GX=%d;" % rules, paired)
                self.assertEqual(expected_frame(paired), 18000)
        self.assertEqual(expected_frame(data), 54000)
        for bad in (-1, 0x100000000):
            with self.assertRaises(ValueError):
                synthetic(data, 212, seed=bad)

    def test_recorded_crc_requires_positive_comparisons(self):
        self.assertTrue(verify_recorded(["REPLAY_CRC_VERIFIED comparisons=239"], 0))
        self.assertFalse(verify_recorded(["REPLAY_CRC_VERIFIED comparisons=0"], 0))
        self.assertFalse(verify_recorded(["REPLAY_CRC_MISMATCH", "REPLAY_CRC_VERIFIED comparisons=239"], 0))

    def test_rejects_early_exit_even_if_the_game_reports_completion(self):
        end = "Elapsed Time: 00:02 Game Time: 00:08/30:00"
        self.assertEqual(completion(["GX_ECON 240 2 5", end], 54000, 0), (False, 240))
        self.assertEqual(completion(["GX_ECON 54000 2 5", end], 54000, 0), (False, 54000))


    def test_rejects_crc_mismatch(self):
        lines = ["GX_ECON 54000 2 5", "Elapsed Time: 00:50 Game Time: 30:00/30:00",
                 "Replay finished without comparing any CRC"]
        self.assertEqual(completion(lines, 54000, 1), (True, 54000))
        self.assertEqual(completion(lines + ["REPLAY_CRC_MISMATCH"], 54000, 1), (False, 54000))


if __name__ == "__main__":
    unittest.main()

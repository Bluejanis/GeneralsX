import unittest

from run_ai_suite import PLAYER_RULES


class PlayerRulesTest(unittest.TestCase):
    def test_accepts_player_rule_pairs(self):
        for spec in ("2=236", "2=236,4=236,6=236"):
            self.assertTrue(PLAYER_RULES.fullmatch(spec), spec)

    def test_rejects_other_forms(self):
        for spec in ("", "2", "2=", "2=236,", "2:236", "2=236;4=236", "P2=236"):
            self.assertFalse(PLAYER_RULES.fullmatch(spec), spec)


if __name__ == "__main__":
    unittest.main()

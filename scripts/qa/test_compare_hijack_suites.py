import unittest
from compare_hijack_suites import compare, summary


def suite(captures, start=1, seed=10, complete=True, frame=9001):
    return {"mode":"synthetic", "cases":[{"source_sha256":"fixture", "seed":seed,
            "fixture":"map", "complete":complete, "report":{"last_frame":frame,"players":{"2":{
                "foot_hijack_start":start, "foot_hijack_dozers":captures, "foot_hijack_attempt":3}}}}]}


class CompareHijackSuiteTest(unittest.TestCase):
    def test_actual_capture_and_require_walking(self):
        rows=compare([suite(0)],[suite(1)],expected=1,require_walking=True)
        self.assertIn("Paired gains: 1; paired losses: 0",summary(rows))
        self.assertIn("| Games with actual Dozer capture | 0 | 1 |",summary(rows))
        with self.assertRaises(ValueError):
            compare([suite(0, start=0)],[suite(0)],require_walking=True)

    def test_requested_frame_not_last_trace_timestamp(self):
        before, after = suite(0, frame=9000), suite(1, frame=9001)
        before["cases"][0]["requested_frame"] = after["cases"][0]["requested_frame"] = 9000
        self.assertEqual(len(compare([before],[after])),1)

    def test_incomplete_missing_and_mismatched_pairs(self):
        for bad in (suite(1,seed=11),suite(1,complete=False),suite(1,frame=9000)):
            with self.assertRaises(ValueError):
                compare([suite(0)],[bad])
        with self.assertRaises(ValueError):
            compare([suite(0),suite(0)],[suite(1)])


if __name__ == "__main__":
    unittest.main()

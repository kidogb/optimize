import unittest
from verify import replay


class ReplayTests(unittest.TestCase):
    task = dict(start=[2, 3], targets=[5, 15], limit=20)
    valid = [["+", 0, 1, 0], ["*", 0, 1, 0]]

    def test_overwrite(self):
        self.assertEqual(replay(self.task, dict(self.task, program=self.valid)), 2)

    def test_exact_division(self):
        task = dict(start=[12, 3], targets=[4], limit=20)
        self.assertEqual(replay(task, dict(task, program=[["/", 0, 1, 2]])), 1)

    def test_changed_input(self):
        with self.assertRaisesRegex(ValueError, "mismatch"):
            replay(self.task, dict(self.task, targets=[], program=[]))

    def test_invalid_steps(self):
        for bad in [["/", 1, 0, 2], ["-", 0, 1, 0], ["+", 0, 2, 0],
                    ["+", 0, 1, 48], ["+", True, 1, 2], ["?", 0, 1, 2]]:
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, "step 1"):
                replay(self.task, dict(self.task, program=[bad] + self.valid))

    def test_overflow_after_last_target(self):
        with self.assertRaisesRegex(ValueError, "bounds"):
            replay(self.task, dict(self.task, program=self.valid + [["*", 0, 1, 0]]))

    def test_missing_target(self):
        with self.assertRaisesRegex(ValueError, "missing"):
            replay(self.task, dict(self.task, program=self.valid[:1]))

    def test_length(self):
        with self.assertRaisesRegex(ValueError, "too many"):
            replay(self.task, dict(self.task, program=self.valid * 2049))

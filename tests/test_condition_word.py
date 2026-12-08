import unittest

from tools.condition_word import evaluate_condition


class ConditionTests(unittest.TestCase):
    def test_signed_truthiness_and_negation(self):
        for value in (-128, -1, 0, 1, 127):
            with self.subTest(value=value):
                self.assertEqual(evaluate_condition(4, {4: value}.__getitem__), value != 0)
                self.assertEqual(evaluate_condition(-4, {4: value}.__getitem__), value == 0)

    def test_encoded_comparison_and_highest_flag(self):
        word = (15 << 11) | 2047
        self.assertTrue(evaluate_condition(word, {2047: 14}.__getitem__))
        self.assertFalse(evaluate_condition(word, {2047: 13}.__getitem__))
        self.assertTrue(evaluate_condition(-word, {2047: 13}.__getitem__))

    def test_minimum_signed_word(self):
        self.assertTrue(evaluate_condition(-32768, {0: 0}.__getitem__))
        self.assertFalse(evaluate_condition(-32768, {0: 1}.__getitem__))

    def test_rejects_terminator_and_out_of_range_data(self):
        for word in (0, 32768, -32769):
            with self.subTest(word=word), self.assertRaises(ValueError):
                evaluate_condition(word, {}.__getitem__)
        with self.assertRaises(ValueError):
            evaluate_condition(1, {1: 128}.__getitem__)


if __name__ == "__main__":
    unittest.main()

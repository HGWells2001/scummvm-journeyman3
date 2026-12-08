import unittest

from tools.condition_word import evaluate_condition, read_condition_flag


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

    def test_live_condition_inputs(self):
        keys = ("ctrl", "alt", "shift", "left_mouse", "e")
        for index, key in enumerate(keys, start=17):
            with self.subTest(key=key):
                self.assertEqual(read_condition_flag(index, None, {key: True}.__getitem__, None), 1)
                self.assertEqual(read_condition_flag(index, None, {key: False}.__getitem__, None), 0)
        self.assertEqual(read_condition_flag(27, None, None, lambda: (0x80, 0x103)), -125)
        self.assertEqual(read_condition_flag(27, None, None, lambda: (4, 1)), 5)
        self.assertEqual(read_condition_flag(22, {22: 13}.__getitem__, None, None), 13)

    def test_rejects_terminator_and_out_of_range_data(self):
        for word in (0, 32768, -32769):
            with self.subTest(word=word), self.assertRaises(ValueError):
                evaluate_condition(word, {}.__getitem__)
        with self.assertRaises(ValueError):
            evaluate_condition(1, {1: 128}.__getitem__)


if __name__ == "__main__":
    unittest.main()

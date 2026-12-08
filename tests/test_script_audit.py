from collections import Counter
from pathlib import Path
import struct
import tempfile
import unittest

from tools.script_audit import DataSection, ScriptError, WordStream, inspect_scripts, scan_node_stream


class ScriptTests(unittest.TestCase):
    def stream(self, words):
        return WordStream(DataSection(0x1000, struct.pack(f"<{len(words)}h", *words)), 0x1000)

    def test_nodes_conditions_and_variable_length_actions(self):
        words = [
            -2, 11, 12, 8, 0x0244, 0, 3, 0, 0, -1, 0x45, 0, 0,
            13, 0, 2, 11, 1100, 12, 13, 21, 1000, 22, 23, 24, 0x0144, 0, 0, 0,
            0,
        ]
        counts, actions = Counter(), Counter()
        stream = self.stream(words)
        scan_node_stream(stream, counts, actions)
        self.assertEqual(stream.address, 0x1000 + len(words) * 2)
        self.assertEqual(counts, {
            "node_records": 2, "grouped_node_records": 1, "node_keys": 3,
            "condition_entries": 1, "interaction_entries": 2, "spatial_records": 2,
        })
        self.assertEqual(actions, {0x44: 2, 0x45: 1})

    def test_truncated_node_and_action(self):
        for words in ((-2, 1), (12, 8, 0x0333, 0), (12, 0, 7, 0, 1001, 0, 0)):
            with self.subTest(words=words), self.assertRaises(ScriptError):
                scan_node_stream(self.stream(words), Counter(), Counter())

    def test_rejects_unverified_executable(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "Legacy.exe"
            path.write_bytes(b"MZ")
            with self.assertRaises(ScriptError):
                inspect_scripts(path)


if __name__ == "__main__":
    unittest.main()

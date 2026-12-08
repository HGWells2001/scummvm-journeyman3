import struct
from pathlib import Path
import tempfile
import unittest

from tools.archive_audit import ArchiveError, inspect_archive, inspect_installation


JPEG = bytes.fromhex("ff d8 ff e0 00 04 01 02 ff d9")
BMP = b"BM" + struct.pack("<I", 14) + bytes(8)


def graph_archive():
    return struct.pack("<3I", 2, 12, 12 + len(BMP)) + BMP * 2


def node_archive():
    first = struct.pack("<II12x", 44, len(JPEG))
    second = struct.pack("<II12x", 44 + len(JPEG), len(JPEG))
    return struct.pack("<I", 2) + first + second + JPEG * 2


class ArchiveTests(unittest.TestCase):
    def setUp(self):
        temporary = tempfile.TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name)

    def write(self, data):
        path = self.root / "sample.arc"
        path.write_bytes(data)
        return path

    def test_graph(self):
        self.assertEqual(inspect_archive(self.write(graph_archive()), graph=True), 2)

    def test_nodes(self):
        self.assertEqual(inspect_archive(self.write(node_archive()), graph=False), 2)

    def test_invalid_graph_offsets_and_length(self):
        for offset, value in ((0, 0xFFFFFFFF), (4, 8), (8, 12), (14, 123)):
            with self.subTest(offset=offset):
                data = bytearray(graph_archive())
                struct.pack_into("<I", data, offset, value)
                with self.assertRaises(ArchiveError):
                    inspect_archive(self.write(data), graph=True)

    def test_invalid_node_ranges(self):
        for offset, value in ((0, 0xFFFFFFFF), (4, 1), (8, 200), (24, 45)):
            with self.subTest(offset=offset):
                data = bytearray(node_archive())
                struct.pack_into("<I", data, offset, value)
                with self.assertRaises(ArchiveError):
                    inspect_archive(self.write(data), graph=False)

    def test_invalid_jpeg_markers_and_trailing_bytes(self):
        valid = node_archive()
        for data in (valid[:44] + bytes(3) + valid[47:], valid[:-1] + b"\x00", valid + b"\x00", valid[:8]):
            with self.subTest(length=len(data)):
                with self.assertRaises(ArchiveError):
                    inspect_archive(self.write(data), graph=False)

    def test_incomplete_installation_diagnostic(self):
        (self.root / "graph.arc").write_bytes(graph_archive())
        report = inspect_installation(self.root)
        self.assertEqual(report["bmp_members"], 2)
        self.assertEqual(report["jpeg_members"], 0)
        self.assertFalse(report["fingerprints"]["graph.arc"]["matches_reference"])
        self.assertTrue(any("Legacy.exe" in issue for issue in report["issues"]))
        self.assertTrue(any("J3data/TDnodes.arc" in issue for issue in report["issues"]))


if __name__ == "__main__":
    unittest.main()

"""Check the shape of the embedded node streams of the reference GOG build."""

import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import sys

from tools.archive_audit import REFERENCE


S16 = struct.Struct("<h")
U32 = struct.Struct("<I")
TABLE_VA = 0x44C4A0
TABLE_ROWS = 9
TABLE_STRIDE = 36


class ScriptError(ValueError):
    """The executable or embedded stream does not match the observed layout."""


class DataSection:
    def __init__(self, base, content):
        self.base = base
        self.content = content

    def offset(self, address, length):
        offset = address - self.base
        if length < 0 or not 0 <= offset <= len(self.content) - length:
            raise ScriptError(f"Intervallo fuori da .data a VA 0x{address:x}")
        return offset

    def read(self, address, field):
        return field.unpack_from(self.content, self.offset(address, field.size))[0]


def pe_data_section(path):
    size, digest = REFERENCE["Legacy.exe"]
    with path.open("rb") as stream:
        exe = stream.read(size + 1)
    if len(exe) != size or hashlib.sha256(exe).hexdigest() != digest:
        raise ScriptError("Legacy.exe non corrisponde al campione GOG inglese verificato")

    pe = U32.unpack_from(exe, 0x3C)[0]
    sections = struct.unpack_from("<H", exe, pe + 6)[0]
    optional_size = struct.unpack_from("<H", exe, pe + 20)[0]
    image_base = U32.unpack_from(exe, pe + 52)[0]
    for index in range(sections):
        entry = pe + 24 + optional_size + index * 40
        if exe[entry:entry + 8].rstrip(b"\0") == b".data":
            virtual_size, rva, raw_size, file_offset = struct.unpack_from("<4I", exe, entry + 8)
            size = min(virtual_size, raw_size)
            return DataSection(image_base + rva, memoryview(exe)[file_offset:file_offset + size])
    raise ScriptError("Sezione PE .data assente")


class WordStream:
    def __init__(self, section, address):
        self.section = section
        self.address = address

    def take(self):
        word = self.section.read(self.address, S16)
        self.address += 2
        return word

    def skip(self, words):
        length = words * 2
        self.section.offset(self.address, length)
        self.address += length


def scan_actions(stream, actions):
    while header := stream.take():
        stream.skip((header >> 8) & 0x0F)
        actions[header & 0xFF] += 1


def scan_node_stream(stream, counts, actions):
    while node := stream.take():
        counts["node_records"] += 1
        if -30 <= node <= -1:
            stream.skip(-node)
            counts["grouped_node_records"] += 1
            counts["node_keys"] -= node
        else:
            counts["node_keys"] += 1

        while stream.take():
            counts["condition_entries"] += 1
            scan_actions(stream, actions)

        while entry := stream.take():
            counts["interaction_entries"] += 1
            if entry != -1:
                while True:
                    stream.skip(1)
                    continuation = stream.take()
                    stream.skip(2)
                    counts["spatial_records"] += 1
                    if continuation <= 1000:
                        break
                stream.skip(1)
            scan_actions(stream, actions)


def inspect_scripts(path):
    data = pe_data_section(path)
    counts = Counter(grouped_node_records=0)
    actions = Counter()
    spans = []
    for index in range(TABLE_ROWS):
        outer = TABLE_VA + TABLE_STRIDE * index
        count = data.read(outer + 4, S16)
        pointers = data.read(outer + 8, U32)
        data.offset(pointers, count * 4)
        counts["room_pointers"] += count
        for room_index in range(count):
            room = data.read(pointers + room_index * 4, U32)
            start = data.read(room + 4, U32)
            stream = WordStream(data, start)
            scan_node_stream(stream, counts, actions)
            spans.append((start, stream.address))

    unique = sorted(set(spans))
    if any(left[1] > right[0] for left, right in zip(unique, unique[1:])):
        raise ScriptError("Intervalli di script sovrapposti")
    return {
        **counts,
        "outer_records": TABLE_ROWS,
        "streams": len(unique),
        "action_headers": actions.total(),
        "distinct_action_low_bytes": len(actions),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    try:
        report = inspect_scripts(args.executable)
    except (OSError, ScriptError) as error:
        print(error, file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())

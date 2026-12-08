"""Inspect the archive layouts observed in the English GOG installation."""

import argparse
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import struct
import sys


U32 = struct.Struct("<I")
NODE_RANGE = struct.Struct("<II")
NODE_RECORD_BYTES = 20
NODE_GROUPS = "AD AI AL AP AS AT AU AW EA ED EF EP ET SA SB SG SH SK SP SR SS ST TX".split()
REFERENCE = {
    "Legacy.exe": (
        443904,
        "d9f709ec2a40102bda637b6ca0c7a95e15553078e75493c43db82a85ddb59c15",
    ),
    "graph.arc": (
        14238310,
        "f9fa5160c4ba63bf48d6910d1c7f4115e85c18f032f051e0be8674abe784864c",
    ),
}


class ArchiveError(ValueError):
    """The input does not match the observed archive layout."""


def read_at(stream, offset, size):
    stream.seek(offset)
    data = stream.read(size)
    if len(data) != size:
        raise ArchiveError(f"Lettura incompleta all'offset {offset}")
    return data


def iter_members(stream, graph):
    """Yield validated (offset, size) pairs from an opened archive."""
    record_size = U32.size if graph else NODE_RECORD_BYTES
    file_size = os.fstat(stream.fileno()).st_size
    count, = U32.unpack(read_at(stream, 0, U32.size))
    table_end = U32.size + count * record_size
    if not count or table_end >= file_size:
        raise ArchiveError("Tabella degli indici vuota o troncata")

    expected_start = table_end
    for index in range(count):
        entry = U32.size + index * record_size
        if graph:
            start, = U32.unpack(read_at(stream, entry, U32.size))
            end = file_size
            if index + 1 < count:
                end, = U32.unpack(read_at(stream, entry + record_size, U32.size))
        else:
            start, length = NODE_RANGE.unpack(read_at(stream, entry, NODE_RANGE.size))
            end = start + length

        minimum_size = 14 if graph else 5
        if start != expected_start or not start + minimum_size <= end <= file_size:
            raise ArchiveError(f"Intervallo non valido alla voce {index + 1}")

        if graph:
            header = read_at(stream, start, 14)
            declared_size, = U32.unpack_from(header, 2)
            if header[:2] != b"BM" or declared_size != end - start:
                raise ArchiveError(f"Intestazione BMP non valida alla voce {index + 1}")
        elif (read_at(stream, start, 3) != b"\xff\xd8\xff"
              or read_at(stream, end - 2, 2) != b"\xff\xd9"):
            raise ArchiveError(f"Marcatori JPEG non validi alla voce {index + 1}")

        expected_start = end
        yield start, end - start
    if expected_start != file_size:
        raise ArchiveError("Dati residui dopo l'ultima voce")


def inspect_archive(path, graph):
    """Return the number of bounded BMP or JPEG members, without exporting them."""
    with path.open("rb") as stream:
        return sum(1 for _ in iter_members(stream, graph))


def inspect_installation(root):
    """Inventory a directory and verify the archive set of the reference sample."""
    if not root.is_dir():
        raise ValueError(f"Directory di installazione assente: {root}")

    files = sorted(path for path in root.rglob("*") if path.is_file())
    extensions = Counter(path.suffix.lower() for path in files)
    fingerprints = {}
    issues = []
    for name, reference in REFERENCE.items():
        path = root / name
        try:
            with path.open("rb") as stream:
                size = os.fstat(stream.fileno()).st_size
                digest = hashlib.file_digest(stream, "sha256").hexdigest()
        except OSError as error:
            issues.append(f"{name}: {error.strerror}")
            continue
        fingerprints[name] = {"size": size, "sha256": digest, "matches_reference": (size, digest) == reference}

    paths = ["graph.arc", "J3data/TDnodes.arc"]
    paths.extend(f"data/{group}/{group}nodes.arc" for group in NODE_GROUPS)
    archives = {}
    for name in paths:
        try:
            archives[name] = inspect_archive(root / name, graph=name == "graph.arc")
        except OSError as error:
            issues.append(f"{name}: {error.strerror}")
        except ArchiveError as error:
            issues.append(f"{name}: {error}")

    return {
        "files": len(files),
        "extensions": dict(sorted(extensions.items())),
        "fingerprints": fingerprints,
        "archives": archives,
        "bmp_members": archives.get("graph.arc", 0),
        "jpeg_members": sum(count for name, count in archives.items() if name != "graph.arc"),
        "issues": issues,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("installation", type=Path)
    args = parser.parse_args()
    try:
        report = inspect_installation(args.installation)
    except (OSError, ValueError) as error:
        print(error, file=sys.stderr)
        return 2
    print(json.dumps(report, indent=2, ensure_ascii=True))
    return int(bool(report["issues"]))


if __name__ == "__main__":
    sys.exit(main())

"""Verify the stop condition applied between original walk segments."""

import argparse
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

from tools.script_audit import S16, U32, TABLE_ROWS, TABLE_STRIDE, TABLE_VA, WordStream, pe_data_section


def verify(path):
    data = pe_data_section(path)
    pe = pefile.PE(str(path), fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    emu = Uc(UC_ARCH_X86, UC_MODE_32)
    emu.mem_map(base, pe.OPTIONAL_HEADER.SizeOfImage)
    emu.mem_write(base, pe.get_memory_mapped_image())
    emu.mem_map(0x200000, 0x3000)
    stop, stack, segment, current_room = 0x200000, 0x201000, 0x202000, 0x202100
    # Replace the current room lookup while retaining its original walk-stop tables.
    emu.mem_write(0x40C300, bytes.fromhex("a1") + struct.pack("<I", current_room) + bytes.fromhex("c3"))
    checks = count = 0
    rooms = set()
    for row in range(TABLE_ROWS):
        entry = TABLE_VA + row * TABLE_STRIDE
        group = data.read(entry, S16)
        pointers = data.read(entry + 8, U32)
        for r in range(data.read(entry + 4, S16)):
            room = data.read(pointers + 4 * r, U32)
            room_key = data.read(room, S16)
            descriptors = data.read(room + 16, U32)
            if not descriptors:
                continue
            rules = []
            while data.read(descriptors, S16):
                address = data.read(descriptors + 24, U32)
                descriptors += 28
                if not address:
                    continue
                stream = WordStream(data, address)
                condition = stream.take()
                nodes, items = [], []
                while (node := stream.take()):
                    nodes.append(node)
                while (item := stream.take()):
                    items.append(item)
                rules.append((condition, nodes, items))
            if not rules:
                continue
            rooms.add((group, room_key))
            count += len(rules)
            emu.mem_write(current_room, struct.pack("<I", room))
            for fold in (False, True):
                for condition, _, _ in rules:
                    flag = abs(condition)
                    value = fold if condition > 0 else not fold
                    emu.mem_write(0x4E33A8 + flag, bytes([value]))
                for _, nodes, items in rules:
                    for node in (*nodes, -1):
                        emu.mem_write(segment + 8, struct.pack("<hh", room_key, node))
                        for item in (0, *items, -1):
                            emu.mem_write(0x4E33D5, struct.pack("<b", item))
                            emu.mem_write(stack, struct.pack("<II", stop, segment))
                            emu.reg_write(UC_X86_REG_ESP, stack)
                            emu.emu_start(0x4095B0, stop, count=1000)
                            if emu.reg_read(UC_X86_REG_EIP) != stop:
                                raise AssertionError(f"Native stop did not return in {group}/{room_key}")
                            actual = bool(emu.reg_read(UC_X86_REG_EAX) & 0xFFFF)
                            expected = fold and any(node in ns and (not item or item in its) for _, ns, its in rules)
                            if actual != expected:
                                raise AssertionError((group, room_key, node, item, fold, actual, expected))
                            checks += 1
    return len(rooms), count, checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    rooms, rules, comparisons = verify(args.executable)
    print(f"Native walk stops: {rooms} rooms, {rules} rules, {comparisons} comparisons passed")


if __name__ == "__main__":
    main()

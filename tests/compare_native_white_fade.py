"""Verify the RGB565 white fade in the local reference executable."""

import argparse
import hashlib
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESI, UC_X86_REG_ESP

from tools.archive_audit import REFERENCE


def pack(*values):
    return struct.pack(f"<{len(values)}I", *values)


def blend(pixel, level):
    scale = 100 - level
    result = 0
    for shift, maximum in ((11, 31), (5, 63), (0, 31)):
        channel = (pixel >> shift) & maximum
        mapped = maximum - maximum * scale // 100 + channel * scale // 100
        result |= mapped << shift
    return result


def verify(path):
    size, digest = REFERENCE["Legacy.exe"]
    with path.open("rb") as stream:
        binary = stream.read(size + 1)
    if len(binary) != size or hashlib.sha256(binary).hexdigest() != digest:
        raise ValueError("The executable does not match the reference GOG build")
    image = pefile.PE(data=binary, fast_load=True)
    emu = Uc(UC_ARCH_X86, UC_MODE_32)
    base = image.OPTIONAL_HEADER.ImageBase
    emu.mem_map(base, image.OPTIONAL_HEADER.SizeOfImage)
    emu.mem_write(base, image.get_memory_mapped_image())
    emu.mem_map(0x200000, 0x80000)
    stop, stack, obj, vtable, fmt, lock, unlock, pixels, lookup, rect = (
        0x200000, 0x201000, 0x202000, 0x203000, 0x204000, 0x204100, 0x204200,
        0x210000, 0x240000, 0x270000,
    )
    width = 256
    emu.mem_write(obj, pack(vtable))
    # Provide the DirectDraw format, lock and unlock calls against synthetic pixels.
    for address in (0x4E4070, 0x4E4000):
        emu.mem_write(address, pack(obj))
    emu.mem_write(0x4636EC, pack(lookup))
    emu.mem_write(vtable + 0x54, pack(fmt))
    emu.mem_write(vtable + 0x64, pack(lock))
    emu.mem_write(vtable + 0x80, pack(unlock))
    format_stub = bytes.fromhex("8b442408 c74010 00f80000 c74014 e0070000 c74018 1f000000 31c0 c20800")
    lock_stub = bytes.fromhex("8b44240c c74010") + pack(width * 2)
    lock_stub += bytes.fromhex("c74024") + pack(pixels) + bytes.fromhex("31c0 c21400")
    emu.mem_write(fmt, format_stub)
    emu.mem_write(lock, lock_stub)
    emu.mem_write(unlock, bytes.fromhex("31c0 c20800"))
    emu.mem_write(rect, pack(0, 0, width, width))
    original = list(range(65536))
    source = struct.pack("<65536H", *original)
    count = 0
    for percentage in (0, 5, 10, 25, 50, 75, 90, 95, 100):
        emu.mem_write(pixels, source)
        emu.mem_write(stack, pack(stop, obj, percentage, rect))
        emu.reg_write(UC_X86_REG_ESP, stack)
        emu.emu_start(0x403230, stop, count=10_000_000)
        if emu.reg_read(UC_X86_REG_EIP) != stop:
            raise RuntimeError(f"Native blend did not return for {percentage}%")
        rendered = struct.unpack("<65536H", emu.mem_read(pixels, len(source)))
        for pixel, actual in zip(original, rendered):
            expected = blend(pixel, percentage)
            if actual != expected:
                raise AssertionError(f"{percentage}% at {pixel:04x}: native {actual:04x}, expected {expected:04x}")
        count += len(original)
    # Record the rendered percentages while advancing the synthetic display clock.
    for address in (0x403230, 0x4039D0, 0x4040D0):
        emu.mem_write(address, b"\xc3")
    emu.ctl_remove_cache(0x403230, 0x403455)
    levels = []

    def record_level(cpu, address, _length, _context):
        if address == 0x403230:
            argument = cpu.reg_read(UC_X86_REG_ESP) + 8
            levels.append(struct.unpack("<h", cpu.mem_read(argument, 2))[0])
        elif address == 0x415C6B:
            cpu.mem_write(0x4E3224, pack(cpu.reg_read(UC_X86_REG_ESI)))

    emu.hook_add(UC_HOOK_CODE, record_level, begin=0x403230, end=0x415C6B)
    sequences = []
    for first, target, step, expected in ((0, 100, 10, list(range(0, 100, 10))), (90, 0, -5, [90, 0])):
        levels.clear()
        emu.mem_write(0x4E3224, pack(0))
        emu.mem_write(stack, struct.pack("<Iiii", stop, first, target, step))
        emu.reg_write(UC_X86_REG_ESP, stack)
        emu.emu_start(0x415BD0, stop, count=10000)
        if emu.reg_read(UC_X86_REG_EIP) != stop:
            raise RuntimeError(f"Native fade did not return for {first}% to {target}%")
        if levels != expected:
            raise AssertionError(f"Native fade from {first}% to {target}% produced {levels}")
        sequences.append(levels.copy())
    return count, sequences


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    checks, sequences = verify(args.executable)
    print(f"Native RGB565 blend checks passed: {checks}")
    print(f"Native white-fade levels: departure {sequences[0]}, arrival {sequences[1]}")


if __name__ == "__main__":
    main()

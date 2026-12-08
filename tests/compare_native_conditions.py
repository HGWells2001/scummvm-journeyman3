"""Run the isolated comparison routine against synthetic flags with Unicorn."""

import argparse
import hashlib
from pathlib import Path
import struct

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

from tools.archive_audit import REFERENCE
from tools.condition_word import evaluate_condition


def compare(path):
    size, digest = REFERENCE["Legacy.exe"]
    with path.open("rb") as stream:
        binary = stream.read(size + 1)
    if len(binary) != size or hashlib.sha256(binary).hexdigest() != digest:
        raise ValueError("The executable does not match the reference GOG build")

    image = pefile.PE(data=binary, fast_load=True)
    entry, exit_address = 0x409190, 0x200000
    flags_address, stack_pointer = 0x4E33A8, 0x201800
    memory = Uc(UC_ARCH_X86, UC_MODE_32)
    memory.mem_map(image.OPTIONAL_HEADER.ImageBase, image.OPTIONAL_HEADER.SizeOfImage)
    code = image.get_data(entry - image.OPTIONAL_HEADER.ImageBase, 0xF4)
    memory.mem_write(entry, code)
    memory.mem_map(exit_address, 0x2000)
    # The executable fetches these flags via native callbacks that use live
    # state. This isolated comparison only covers the memory-backed flags.
    computed_flags = {17, 18, 19, 20, 21, 27}
    checks = 0
    for value in (-128, -1, *range(16), 127):
        other = bytes([int(value == 0)])
        memory.mem_write(flags_address, other * 2048)
        for word in range(-32768, 32768):
            flag = abs(word) & 0x07FF
            if word == 0 or flag in computed_flags:
                continue
            memory.mem_write(flags_address + flag, bytes([value & 0xFF]))
            memory.mem_write(stack_pointer, struct.pack("<Ii", exit_address, word))
            memory.reg_write(UC_X86_REG_ESP, stack_pointer)
            memory.emu_start(entry, exit_address, count=128)
            if memory.reg_read(UC_X86_REG_EIP) != exit_address:
                raise AssertionError(f'Native comparison did not return for condition {word}')
            native = bool(memory.reg_read(UC_X86_REG_EAX) & 0xFF)
            memory.mem_write(flags_address + flag, other)
            interpreted = evaluate_condition(word, lambda index: value if index == flag else other[0])
            if native != interpreted:
                raise AssertionError(f"Native mismatch for condition {word}, flag value {value}")
            checks += 1
    return checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    print(f"Native comparisons passed: {compare(args.executable)}")


if __name__ == "__main__":
    main()

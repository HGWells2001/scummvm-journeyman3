"""Run the isolated comparison routine against synthetic flags with Unicorn."""

import argparse
import hashlib
from pathlib import Path
import struct

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EIP, UC_X86_REG_ESP

from tools.archive_audit import REFERENCE
from tools.condition_word import evaluate_condition, read_condition_flag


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
    def native_condition(word):
        memory.mem_write(stack_pointer, struct.pack("<Ii", exit_address, word))
        memory.reg_write(UC_X86_REG_ESP, stack_pointer)
        memory.emu_start(entry, exit_address, count=128)
        if memory.reg_read(UC_X86_REG_EIP) != exit_address:
            raise AssertionError(f"Native comparison did not return for condition {word}")
        return bool(memory.reg_read(UC_X86_REG_EAX) & 0xFF)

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
            native = native_condition(word)
            memory.mem_write(flags_address + flag, other)
            interpreted = evaluate_condition(word, lambda index: value if index == flag else other[0])
            if native != interpreted:
                raise AssertionError(f"Native mismatch for condition {word}, flag value {value}")
            checks += 1
    # Load only the six helpers. Stub GetAsyncKeyState with a synthetic
    # 256-entry SHORT table and preserve its stdcall stack convention.
    for address in (0x411C00, 0x411C20, 0x411C40, 0x411C60, 0x413F70, 0x416990):
        memory.mem_write(address, image.get_data(address - image.OPTIONAL_HEADER.ImageBase, 0x18))
    stub, key_table = 0x200020, 0x200100
    code = bytes.fromhex("8b442404 0fbf0445") + struct.pack("<I", key_table) + bytes.fromhex("c20400")
    memory.mem_write(stub, code)
    memory.mem_write(0x4E657C, struct.pack("<I", stub))
    virtual_keys = {"ctrl": 0x11, "alt": 0x12, "shift": 0x10, "left_mouse": 1, "e": 0x45}
    live_checks = 0
    for pressed in (None, *virtual_keys):
        for first, second in ((0, 0), (1, 4), (0x80, 0x103), (0x20, 0x10F)):
            key_state = [1] * 256  # A low bit alone must not count as pressed.
            if pressed is not None:
                key_state[virtual_keys[pressed]] = -32768
            memory.mem_write(key_table, struct.pack("<256h", *key_state))
            memory.mem_write(0x4E307D, bytes([first]))
            memory.mem_write(0x4E31EC, struct.pack("<H", second))
            for flag in computed_flags:
                def read_flag(index):
                    return read_condition_flag(index, None, lambda key: key == pressed, lambda: (first, second))

                for comparison in range(16):
                    for sign in (-1, 1):
                        word = sign * ((comparison << 11) | flag)
                        if native_condition(word) != evaluate_condition(word, read_flag):
                            raise AssertionError(f"Native live-flag mismatch for condition {word}")
                        live_checks += 1
    return checks, live_checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    stored, computed = compare(args.executable)
    print(f"Native comparisons passed: {stored} stored, {computed} computed")


if __name__ == "__main__":
    main()

"""Verify the original GOG save and restore block with synthetic state."""

import argparse
import hashlib
import struct
from pathlib import Path

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_HOOK_CODE, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EIP, UC_X86_REG_ESP

from tools.archive_audit import REFERENCE


def verify(path):
    size, digest = REFERENCE["Legacy.exe"]
    with path.open("rb") as stream:
        binary = stream.read(size + 1)
    if len(binary) != size or hashlib.sha256(binary).hexdigest() != digest:
        raise ValueError("The executable does not match the reference GOG build")

    image = pefile.PE(data=binary, fast_load=True)
    mem = Uc(UC_ARCH_X86, UC_MODE_32)
    base = image.OPTIONAL_HEADER.ImageBase
    mem.mem_map(base, image.OPTIONAL_HEADER.SizeOfImage)
    mem.mem_write(base, image.get_memory_mapped_image())
    mem.mem_map(0x200000, 0x3000)
    stop, write_file, stack = 0x200000, 0x200100, 0x202000
    file_handle = 0x5A5A
    block_size = 0x988
    state_address = 0x4E3220
    state = bytearray(block_size)
    struct.pack_into("<H", state, 0, 0x1234)
    location = (21, 0, 1, 120, -5.25, 216.5)
    struct.pack_into("<4H2f", state, 0x10, *location)
    flags = bytes((index * 17 + index // 5) & 255 for index in range(2048))
    state[0x188:] = flags
    mem.mem_write(state_address, bytes(state))

    # Keep the header and trailer writers offline. The Win32 WriteFile shim returns to its caller.
    for helper in (0x4011E0, 0x4013C0):
        mem.mem_write(helper, b"\xc3")
    mem.mem_write(0x4E6458, struct.pack("<I", write_file))
    mem.mem_write(write_file, b"\xb8\x01\x00\x00\x00\xc2\x14\x00")
    mem.mem_write(stack, struct.pack("<2I", stop, file_handle))
    mem.reg_write(UC_X86_REG_ESP, stack)
    writes = []

    def observe_write(emu, _address, _size, _context):
        args = bytes(emu.mem_read(emu.reg_read(UC_X86_REG_ESP) + 4, 20))
        handle, address, count, written, overlapped = struct.unpack("<5I", args)
        if (handle, address, count, overlapped) != (file_handle, state_address, block_size, 0):
            raise AssertionError((handle, address, count, overlapped))
        emu.mem_write(written, struct.pack("<I", count))
        writes.append(bytes(emu.mem_read(address, count)))

    mem.hook_add(UC_HOOK_CODE, observe_write, begin=write_file, end=write_file)
    mem.emu_start(0x41A730, stop, count=1000)
    if mem.reg_read(UC_X86_REG_EIP) != stop or writes != [state]:
        raise AssertionError("Native save did not write the expected game-state block")
    if struct.unpack_from("<4H2f", writes[0], 0x10) != location or writes[0][0x188:] != flags:
        raise AssertionError("Saved scene, camera, or script flag region changed")
    verify_restore(mem, writes[0], file_handle, state_address, stop, stack)
    return block_size, len(flags)


def verify_restore(mem, payload, file_handle, state_address, stop, stack):
    read_file, buffer = 0x200200, 0x201000
    mem.mem_write(0x41CF20, b"\xb8" + struct.pack("<I", buffer) + b"\xc3")
    for helper in (0x416970, 0x401540, 0x41CF40):
        mem.mem_write(helper, b"\xc3")
    for helper in (0x4093A0, 0x4160D0):
        mem.mem_write(helper, b"\x31\xc0\xc3")
    mem.mem_write(0x4E6454, struct.pack("<I", read_file))
    mem.mem_write(read_file, b"\xb8\x01\x00\x00\x00\xc2\x14\x00")
    payload_to_read = payload

    def provide_read(emu, _address, _size, _context):
        args = bytes(emu.mem_read(emu.reg_read(UC_X86_REG_ESP) + 4, 20))
        handle, address, count, received, overlapped = struct.unpack("<5I", args)
        if (handle, address, count, overlapped) != (file_handle, buffer, len(payload), 0):
            raise AssertionError((handle, address, count, overlapped))
        emu.mem_write(address, payload_to_read)
        emu.mem_write(received, struct.pack("<I", count))

    mem.hook_add(UC_HOOK_CODE, provide_read, begin=read_file, end=read_file)
    initial = payload[:2] + bytes(len(payload) - 2)
    mem.mem_write(state_address, initial)
    mem.mem_write(stack, struct.pack("<2I", stop, file_handle))
    mem.reg_write(UC_X86_REG_ESP, stack)
    # Stop after the state copy, before external scene and interface reinitialization.
    mem.emu_start(0x41A830, 0x41A935, count=1000)
    if mem.reg_read(UC_X86_REG_EIP) != 0x41A935 or bytes(mem.mem_read(state_address, len(payload))) != payload:
        raise AssertionError("Native restore did not recover the complete state")

    payload_to_read = b"\x78\x56" + payload[2:]
    mem.mem_write(buffer, bytes(len(payload)))
    mem.mem_write(state_address, initial)
    mem.mem_write(stack, struct.pack("<2I", stop, file_handle))
    mem.reg_write(UC_X86_REG_ESP, stack)
    mem.emu_start(0x41A830, stop, count=1000)
    if mem.reg_read(UC_X86_REG_EIP) != stop or bytes(mem.mem_read(state_address, len(payload))) != initial:
        raise AssertionError("Native restore accepted a mismatched save identifier")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    block_size, flag_count = verify(parser.parse_args().executable)
    print(f"Native save and restore state verified: {block_size} bytes, including {flag_count} script flags")

"""Compare the camera projection with the isolated original x86 routine."""

import argparse
import hashlib
from itertools import product
import math
from pathlib import Path
import struct

import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_EIP, UC_X86_REG_ESP

from tools.archive_audit import REFERENCE


def camera_point(x, y, pitch, yaw, fov, roll):
    dx = x - 320
    dy = y - 140
    roll_angle = math.radians(roll)
    cos_roll, sin_roll = math.cos(roll_angle), math.sin(roll_angle)
    dx, dy = cos_roll * dx - sin_roll * dy, sin_roll * dx + cos_roll * dy
    focal = 320 / math.tan(math.radians(fov / 2))
    angle = math.radians(pitch)
    vertical = math.cos(angle) * dy + math.sin(angle) * focal
    forward = math.cos(angle) * focal - math.sin(angle) * dy
    longitude = math.radians(yaw - 90) + math.atan2(dx, forward)
    latitude = math.atan2(vertical, math.hypot(dx, forward))
    return (1536 * (0.5 + longitude / math.tau) % 1536, 768 * (0.5 + latitude / math.pi))


def compare(path):
    size, digest = REFERENCE["Legacy.exe"]
    with path.open("rb") as stream:
        binary = stream.read(size + 1)
    if len(binary) != size or hashlib.sha256(binary).hexdigest() != digest:
        raise ValueError("The executable does not match the reference GOG build")

    image = pefile.PE(data=binary, fast_load=True)
    mapped = image.get_memory_mapped_image()
    base = image.OPTIONAL_HEADER.ImageBase
    mem = Uc(UC_ARCH_X86, UC_MODE_32)
    mem.mem_map(base, (len(mapped) + 4095) & ~4095)
    mem.mem_write(base, mapped)
    mem.mem_map(0x200000, 0x20000)
    stop, xy = 0x200010, 0x200080
    source, viewport, camera = 0x201000, 0x202000, 0x203000
    matrix, holder, stack = 0x204000, 0x204200, 0x21F000
    mem.mem_write(source, struct.pack("<4i", 0, 1536, 768, 0))
    mem.mem_write(viewport, struct.pack("<4i", 0, 640, 280, 0))
    mem.mem_write(matrix + 8, struct.pack("<12d", 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0))
    mem.mem_write(holder, struct.pack("<I", matrix))
    arguments = struct.pack("<6I", stop, viewport, source, camera, xy, xy + 8)

    checks = 0
    for pitch, yaw, fov, roll in product(
        (-80, -40, 0, 20, 45, 80),
        (-90, 0, 30, 90, 92, 180, 270, 360, 450),
        (45, 75, 90, 130),
        (0, 3, -3),
    ):
        mem.mem_write(camera, struct.pack("<5d", 90 - yaw, -pitch, roll, fov, 0))
        for x, y in product((0, 80, 319, 320, 321, 560, 639), (0, 40, 140, 240, 279)):
            mem.mem_write(xy, struct.pack("<2d", x, y))
            mem.mem_write(stack, arguments)
            mem.reg_write(UC_X86_REG_ESP, stack)
            mem.reg_write(UC_X86_REG_ECX, holder)
            mem.emu_start(0x41DDB0, stop, count=100000)
            if mem.reg_read(UC_X86_REG_EIP) != stop or mem.reg_read(UC_X86_REG_EAX) & 0xFFFF:
                raise AssertionError("Native projection failed to return successfully")
            native_u, native_v = struct.unpack("<2d", mem.mem_read(xy, 16))
            u, v = camera_point(x, y, pitch, yaw, fov, roll)
            u_error = (native_u - u + 768) % 1536 - 768
            if abs(u_error) > 2e-3 or abs(native_v - v) > 2e-3:
                raise AssertionError((pitch, yaw, fov, x, y, native_u, native_v, u, v))
            checks += 1
    return checks


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    args = parser.parse_args()
    print(f"Native panorama projection comparisons passed: {compare(args.executable)}")


if __name__ == "__main__":
    main()

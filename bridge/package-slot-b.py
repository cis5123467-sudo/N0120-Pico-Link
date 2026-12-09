"""Assemble a Slot B-only DFU from Epsilon 26.4.0 and the linked Pico Link app."""

import argparse
from pathlib import Path
import struct
import zlib

# DfuSe packing routine from Chrisrael OS, GPL-3.0-only.
def pack_elements(elements, name, count):
    target = struct.pack(
        "<6sBI255sII", b"Target", 0, 1, name, len(elements), count,
    )
    image = struct.pack("<5sBIB", b"DfuSe", 1, 11 + len(target) + len(elements), 1)
    image += target + elements + struct.pack("<HHHH3sB", 0, 0xA291, 0x0483, 0x011A, b"UFD", 16)
    return image + struct.pack("<I", zlib.crc32(image) ^ 0xFFFFFFFF)

def read_dfu(path):
    data = path.read_bytes()
    if data[:6] != b"DfuSe\x01" or data[10] != 1:
        raise ValueError(f"{path}: expected one DfuSe target")
    if zlib.crc32(data[:-4]) ^ 0xffffffff != int.from_bytes(data[-4:], "little"):
        raise ValueError(f"{path}: invalid DfuSe checksum")
    offset = 285
    elements = {}
    for _ in range(struct.unpack_from("<I", data, 281)[0]):
        address, size = struct.unpack_from("<II", data, offset)
        offset += 8
        if address in elements or offset + size > len(data) - 16:
            raise ValueError(f"{path}: invalid DfuSe element")
        elements[address] = data[offset:offset + size]
        offset += size
    if offset != len(data) - 16:
        raise ValueError(f"{path}: unexpected trailing data")
    return elements


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("stock", "userland", "app", "output"):
        parser.add_argument(key, type=Path)
    args = parser.parse_args()

    stock = read_dfu(args.stock)[0x90400000]
    kernel = stock[:0x20000]
    if kernel[12:19] != b"26.4.0\0":
        raise ValueError("Expected the N0120 Epsilon 26.4.0 Slot B kernel")
    userland = read_dfu(args.userland)[0x90420000]
    if userland[:4] != stock[0x20000:0x20004] or struct.unpack_from("<II", userland, 0x3c) != (0x314c4350, 0xceb3bcaf):
        raise ValueError("Unexpected Pico Link userland or trampoline")
    app = args.app.read_bytes()
    if not 32 <= len(app) <= 0x10000 or struct.unpack_from("<II", app) != (0xdec0beba, 2):
        raise ValueError("Expected a linked EADK API 2 app fitting one sector")
    app_address = struct.unpack_from("<I", userland, 20)[0]
    if not 0x90420000 + len(userland) <= app_address <= 0x907e0000 or app_address % 65536:
        raise ValueError("Invalid external app region")
    payload = b"".join(struct.pack("<II", address, len(data)) + data for address, data in (
        (0x90400000, kernel + userland), (app_address, app),
    ))
    args.output.write_bytes(pack_elements(payload, b"Pico Link Epsilon 26.4.0 Slot B", 2))


if __name__ == "__main__":
    main()

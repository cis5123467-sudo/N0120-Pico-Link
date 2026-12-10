"""Package custom Epsilon and the combined apps for the N0120 Slot B layout."""

import argparse
import runpy
import struct
import subprocess
from pathlib import Path

root = Path(__file__).resolve().parent
dfu = runpy.run_path(str(root / "bridge/package-slot-b.py"))
read_dfu = dfu["read_dfu"]

USERLAND = 0x90420000
APPS = 0x90590000
NUMAI = 0x90750000
APPS_END = 0x907F0000
SECTOR_SIZE = 0x10000


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("base", "userland_elf", "pico_app", "numai_app", "nwlink", "output"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--version", default="0.1.8")
    args = parser.parse_args()

    kernel = read_dfu(args.base)[0x90400000][:0x20000]
    userland = read_dfu(args.userland_elf.with_suffix(".dfu"))[USERLAND]
    if kernel[12:19] != b"26.4.0\0" or USERLAND + len(userland) > APPS:
        raise ValueError("Expected a compatible N0120 Slot B kernel and userland")
    if struct.unpack_from("<II", userland, 0x3C) != (0x314C4350, 0xCEB3BCAF):
        raise ValueError("Userland is missing the Pico Link trampoline")
    flash, end, ram, ram_end = struct.unpack_from("<IIII", userland, 20)
    if (flash, end) != (APPS, APPS_END):
        raise ValueError("External app region does not match the N0120 Slot B layout")

    symbols = subprocess.check_output(["arm-none-eabi-nm", args.userland_elf], text=True)
    vector = next(int(row.split()[0], 16) for row in symbols.splitlines()
                  if row.endswith(" InitialisationVector"))
    ram = (ram + 7) & ~7

    def link(app, address, capacity, api, name, output_name):
        binary = args.output.with_name(output_name)
        subprocess.run([args.nwlink, "nwa-bin", app, binary, "-fs", hex(address),
                        "-fl", hex(capacity), "-rs", hex(ram),
                        "-rl", hex(ram_end - ram), "-ts", hex(vector + 8)], check=True)
        data = binary.read_bytes()
        if (data[:8] != struct.pack("<II", 0xDEC0BEBA, api)
                or not data[32:].startswith(name + b"\0") or len(data) > capacity):
            raise ValueError(f"Unexpected name, API level or size for {app}")
        return data.ljust(capacity, b"\xff")

    regions = {
        0x90400000: kernel + userland,
        APPS: link(args.pico_app, APPS, SECTOR_SIZE, 2, b"Pico Link", f"pico-link-v{args.version}.bin")
        + b"\xff" * (2 * SECTOR_SIZE),
        NUMAI: link(args.numai_app, NUMAI, APPS_END - NUMAI, 2, b"NumAI", "numai-calcgpt-slot-b.bin"),
    }
    elements = b"".join(struct.pack("<II", addr, len(data)) + data
                        for addr, data in regions.items())
    args.output.write_bytes(dfu["pack_elements"](elements, f"N0120 Pico Link v{args.version} Slot B".encode("ascii"), len(regions)))
    if read_dfu(args.output) != regions:
        raise ValueError("DFU contents do not match linked apps and firmware")
    print(f"Verified {args.output}")


if __name__ == "__main__":
    main()

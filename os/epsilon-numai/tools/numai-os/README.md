# N0120 installer packaging

Build the matching Slot B userland as described in the repository README. Use a Salty-OS Launcher v4.7 checkout with `launcher.patch` applied.

For **26.4.0**, build the base with the default settings.

```sh
gmake PLATFORM=device build
```

For **24.8.0**, use separate object and output directories.

```sh
gmake PLATFORM=device BUILD_DIR=output/epsilon24 BUILD_DIR_DEVICE=output/epsilon24/device \
  NUMAI_LAUNCHER_FLAGS='-DEXPECTED_VERSION=\"24.8.0\" -DUSERLAND_LIMIT=0x90570000u' build
```

Pass the matching base app from `output/device/app.nwa` or `output/epsilon24/device/app.nwa` to `scripts/patch_dfu.py` with its userland, model **120** and a version-specific output filename.

The firmware change on 24.8.0 is based on NumWorks' upstream version-24 branch. The separate installer patch is based on SaltyMold's GPL-3.0 launcher. Keep the upstream notices with their respective source.

## Bundle NumAI for the Calculation tile on 26.4.0

Read the external-app flash and RAM ranges from the built Slot B DFU header. The addresses below apply to NumAI OS 0.1.4. Use the standalone `numai-0.1.4-r5.nwa` as input.

```sh
npx --yes -- nwlink@1.0.0 nwa-bin --flash-start 0x90750000 --flash-length 0xa0000 \
  --ram-start 0x24012948 --ram-length 0x246b8 --trampoline-start 0x90420038 \
  path/to/numai.nwa numai-slot-b.bin
gmake PLATFORM=device BUILD_DIR=output/bundled BUILD_DIR_DEVICE=output/bundled/device \
  DFU_CAPACITY=0x200000 build
python3 scripts/patch_dfu.py output/bundled/device/app.nwa path/to/slot-b-userland.dfu 120 \
  numai-os-launcher.nwa numai-slot-b.bin
```

# Pico Link Epsilon prototype

This local prototype targets Epsilon 26.4.0 for the NumWorks N0120 in Slot B. When Pico Link opens, Epsilon starts a dedicated USB control interface for the app. The Mac relay reads a fresh ping token, sends it to the Pico 2 W over its existing MicroPython USB connection, and returns it to the calculator. Back closes the app and releases its USB interface.

## Build

1. Copy the local Tel Aviv OS Epsilon 26.4.0 firmware tree into a separate build folder and apply `firmware/epsilon-26.4.0.patch` with `patch -p1`. Copy `pico_link.h`, `pico_mailbox.h` and `pico_link.cpp` into `shared/ion/src/device/shared/usb/` in that tree.
2. Run `gmake PLATFORM=n0120 userland.allow3rdparty.B.dfu` from that tree's `epsilon` directory.
3. Run `sh build-app.sh` from this project. To override tool paths, use `NWLINK` and `EADK_INCLUDE`.
4. Link `artifacts/pico-link.nwa` using nwlink's `nwa-elf`. Read `_external_apps_flash_start`, `_external_apps_RAM_start`, `_external_apps_RAM_end` and `InitialisationVector` from the new userland ELF. Align the RAM start up to eight bytes, and use `InitialisationVector + 8` for the app trampoline. Convert the ELF to a flat bin with `arm-none-eabi-objcopy -O binary`.
5. Run `python3 package-slot-b.py STOCK_26_4_0.dfu USERLAND.B.dfu APP.bin OUTPUT.dfu`. The package includes only Slot B firmware and the Pico Link app sector, and leaves the settings sector outside the write range.

## Verification

The firmware and application build. The native mailbox tests verify nonce matching, timeout and reconnect behaviour. The app tests run the actual UI loop against desktop EADK stubs and cover status messages, a held OK key, Back and fallback on stock firmware. The Mac relay returned the expected token using the physical Pico 2 W. The emulator stopped before the custom app could launch. Stock 26.4.0 and 26.4.1 also failed to boot in the emulator with the backed-up LibreCalc bootloader.

Neither calculator nor Pico firmware was changed during this prototype. The installable DFU is an experimental build. Calculator boot and end-to-end USB remain unverified, and Wi-Fi forwarding from the app is a later milestone.

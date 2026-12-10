#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
workspace=$(dirname "$root")
out="$root/artifacts/unified"
eadk=${EADK_INCLUDE:-"$workspace/numai/build/0.1.4-r10"}
nwlink=${NWLINK:-"$workspace/numai/local/npm/_npx/30eb61eb3ea94bf6/node_modules/nwlink/bin/nwlink"}
scriptstore="$workspace/numai/src/platform"
flags="-mthumb -mcpu=cortex-m7 -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
mkdir -p "$out"
compile() {
    arm-none-eabi-gcc $flags -DPLATFORM_DEVICE=1 -I"$eadk" -I"$root/bridge/firmware" -I"$scriptstore" \
        -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections "$@"
}
compile -c "$scriptstore/scriptstore.c" -o "$out/scriptstore.o"
compile -c "$root/launcher/main.c" -o "$out/launcher.o"
compile -DPICO_LINK_UNIFIED -Dmain=calcgpt_main -c "$root/calculator/main.c" -o "$out/calcgpt.o"
compile -DPICO_LINK_UNIFIED -Dmain=manage_wifi_main -c "$root/bridge/wifi-app/main.c" -o "$out/wifi.o"
compile -DPICO_LINK_UNIFIED -Dmain=pico_diagnostics_main -c "$root/bridge/app/main.c" -o "$out/pico.o"
"$nwlink" png-icon-o "$root/launcher/icon.png" "$out/icon.o"
arm-none-eabi-gcc $flags -Wl,--relocatable -nostartfiles --specs=nano.specs --specs=nosys.specs \
    -Wl,-e,main,--gc-sections -Wl,-u,eadk_app_name,-u,eadk_app_icon,-u,eadk_api_level \
    "$out/launcher.o" "$out/calcgpt.o" "$out/wifi.o" "$out/pico.o" "$out/scriptstore.o" "$out/icon.o" \
    -o "$root/artifacts/n0120-pico-link-unified.nwa"

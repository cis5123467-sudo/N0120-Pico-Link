#!/bin/sh
set -eu
dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
workspace=$(CDPATH= cd -- "$dir/../.." && pwd)
out="$dir/../artifacts"
mkdir -p "$out"
nwlink=${NWLINK:-"$workspace/numai/local/npm/_npx/30eb61eb3ea94bf6/node_modules/nwlink/bin/nwlink"}
eadk=${EADK_INCLUDE:-"$workspace/numai/build/0.1.4-r10"}
device_flags="-mthumb -mcpu=cortex-m7 -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
magick -size 55x56 xc:'#0b4260' -fill '#ffffff' -draw     'roundrectangle 17,11 38,32 3,3 rectangle 24,27 31,43'     -fill '#0b4260' -draw 'rectangle 22,15 25,22 rectangle 30,15 33,22'     "$out/pico-link.png"
"$nwlink" png-icon-o "$out/pico-link.png" "$out/icon.o"
arm-none-eabi-gcc $device_flags -DPLATFORM_DEVICE=1 -I"$eadk" -I"$dir/firmware"     -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections -c "$dir/app/main.c" -o "$out/app.o"
arm-none-eabi-gcc $device_flags -Wl,--relocatable -nostartfiles --specs=nano.specs --specs=nosys.specs     -Wl,-e,main,--gc-sections -Wl,-u,eadk_app_name,-u,eadk_app_icon,-u,eadk_api_level     "$out/app.o" "$out/icon.o" -o "$out/pico-link.nwa"

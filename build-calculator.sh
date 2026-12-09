#!/bin/sh
set -eu
project=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
workspace=$(dirname "$project")
out="$project/artifacts"
nwlink=${NWLINK:-"$workspace/numai/local/npm/_npx/30eb61eb3ea94bf6/node_modules/nwlink/bin/nwlink"}
eadk=${EADK_INCLUDE:-"$workspace/numai/build/0.1.4-r10"}
flags="-mthumb -mcpu=cortex-m7 -mfpu=fpv5-sp-d16 -mfloat-abi=hard"
mkdir -p "$out"
"$nwlink" png-icon-o "$project/calculator/icon.png" "$out/calcgpt-icon.o"
arm-none-eabi-gcc $flags -DPLATFORM_DEVICE=1 -I"$eadk" -I"$project/bridge/firmware" \
  -Os -Wall -Wextra -Werror -ffunction-sections -fdata-sections \
  -c "$project/calculator/main.c" -o "$out/calcgpt.o"
arm-none-eabi-gcc $flags -Wl,--relocatable -nostartfiles --specs=nano.specs --specs=nosys.specs \
  -Wl,-e,main,--gc-sections -Wl,-u,eadk_app_name,-u,eadk_app_icon,-u,eadk_api_level \
  "$out/calcgpt.o" "$out/calcgpt-icon.o" -o "$out/calcgpt.nwa"

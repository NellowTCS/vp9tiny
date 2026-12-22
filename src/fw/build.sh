#!/bin/sh
# usage: build.sh clip.ivf  -> fw.elf (Cortex-M0, 10K RAM link region)
set -eu

if [ "$#" -lt 1 ]; then
    echo "usage: $0 clip.ivf" >&2
    exit 2
fi
if [ ! -f "$1" ]; then
    echo "clip not found: $1" >&2
    exit 2
fi

CLIP=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
OUTPUT=${OUTPUT:-fw.elf}
ARM_CC=${ARM_CC:-arm-none-eabi-gcc}
ARM_SIZE=${ARM_SIZE:-arm-none-eabi-size}
cd "$(dirname "$0")"

"$ARM_CC" -mcpu=cortex-m0 -mthumb -Os -std=gnu99 -ffreestanding -fno-builtin -nostdlib -nostartfiles \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--undefined=hf_handler -Wl,--undefined=hf_c -Wl,-T,link.ld -DCLIP="\"$CLIP\"" \
  main.c \
  ../bits/bits.c ../frame/header.c ../frame/superframe.c ../frame/index.c \
  ../decode/probs.c ../decode/mv.c ../decode/ctx.c ../decode/tokens.c \
  ../decode/block.c ../decode/partition.c ../decode/tile.c ../decode/core.c ../decode/resume.c ../decode/prebuffer.c \
  -lgcc -o "$OUTPUT"
"$ARM_SIZE" "$OUTPUT"

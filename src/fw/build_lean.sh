#!/bin/sh
# usage: build_lean.sh clip.ivf [extra cflags]   (Cortex-M0, 10K RAM link region, libvpx dsp kernels compiled from source)
set -eu

if [ "$#" -lt 1 ]; then
    echo "usage: $0 clip.ivf [extra cflags]" >&2
    exit 2
fi
if [ ! -f "$1" ]; then
    echo "clip not found: $1" >&2
    exit 2
fi

CLIP=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
shift
OUTPUT=${OUTPUT:-fw_lean.elf}
ARM_CC=${ARM_CC:-arm-none-eabi-gcc}
ARM_SIZE=${ARM_SIZE:-arm-none-eabi-size}
: "${VPX_SRC:?set VPX_SRC to a libvpx source checkout}"
: "${VPX_BUILD:?set VPX_BUILD to a configured libvpx build directory}"
V=$VPX_SRC
B=$VPX_BUILD
cd "$(dirname "$0")"

"$ARM_CC" -mcpu=cortex-m0 -mthumb -Os -std=gnu99 -ffreestanding -fno-builtin -nostdlib -nostartfiles \
  -ffunction-sections -fdata-sections -Wl,--gc-sections -Wl,--undefined=hf_handler -Wl,--undefined=hf_c -Wl,-T,link_lean.ld -DNDEBUG -DVP9_RECON -DCLIP="\"$CLIP\"" "$@" \
  -I.. -I"$V" -I"$B" \
  main_lean.c \
  ../bits/bits.c ../frame/header.c ../frame/superframe.c ../frame/index.c \
  ../decode/probs.c ../decode/mv.c ../decode/ctx.c ../decode/tokens.c \
  ../decode/block.c ../decode/partition.c ../decode/tile.c ../decode/core.c ../decode/resume.c ../decode/prebuffer.c \
  ../recon/recon.c ../recon/lean.c ../lf.c \
  "$V/vpx_dsp/inv_txfm.c" "$V/vpx_dsp/intrapred.c" "$V/vpx_dsp/loopfilter.c" "$V/vp9/common/vp9_idct.c" \
  -lgcc -o "$OUTPUT"
"$ARM_SIZE" "$OUTPUT"

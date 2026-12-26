#!/bin/sh
# Kernel source -> PTX text for the driver, committed as NAME_ptx.inc.
#     sh make_ptx.sh ../ml/gpu_kernels.c        (needs clang with the NVPTX target)
# Run it after every change of a kernel; the test gpu_ptx_current compares the checksum.
set -e
here=$(cd "$(dirname "$0")" && pwd)
: "${CLANG:=clang-19}"
for source in "$@"; do
  out=${source%.c}_ptx.inc
  raw=$("$CLANG" --target=nvptx64-nvidia-cuda -march=sm_50 -nogpulib -ffreestanding -std=c11 -O3 -ffp-contract=fast \
        -Wall -Werror -I"$here" -S "$source" -o -)
  ptx=$(printf '%s\n' "$raw" | sed -e 's,[[:space:]]*//.*$,,' -e '/^[[:space:]]*$/d')
  { echo "// Made by src/gpu/make_ptx.sh from $(basename "$source"), checksum $(python3 "$here/ptx_checksum.py" "$source")"
    printf 'R"PTX(%s\n)PTX"\n' "$ptx"; } > "$out"
done

#!/usr/bin/env bash
set -euo pipefail
out=$1
controls=${2:-0}
visualizers=${3:-0}
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cat > "$scratch/render.ld" <<'LD'
ENTRY(md_render)
SECTIONS {
    . = 0x0307c580;
    .text : { *(.text.entry) *(.text) *(.rodata*) }
    .control 0x0307c840 : { *(.text.control) }
}
LD
arm-none-eabi-gcc -mthumb -mcpu=cortex-m3 -Os -ffreestanding -fno-unwind-tables \
    -fno-asynchronous-unwind-tables -Isrc -nostdlib -T "$scratch/render.ld" \
    -DMD_CONTROLS="$controls" -DMD_VISUALIZERS="$visualizers" studio/md_render.c -o "$scratch/md.elf"
arm-none-eabi-objcopy -O binary -j .text -j .control "$scratch/md.elf" "$scratch/md.bin"
python3 - "$scratch/md.bin" "$out" "$visualizers" <<'PY'
from pathlib import Path
import sys
data = Path(sys.argv[1]).read_bytes()
assert 0 < len(data) <= (0x310 if sys.argv[3] == "1" else 0x38a), len(data)
Path(sys.argv[2]).write_text(f"27:0307c580:{data.hex()}\n")
print(f"MD native render: {len(data)} B")
PY

#!/usr/bin/env bash
# Settings preview staging. Settings and PEQ share the same reloadable RAM.
set -euo pipefail
out=$1
firmware=$2
mkdir -p "$(dirname "$out")"
scratch=$(mktemp -d)
trap 'rm -rf -- "$scratch"' EXIT
cat > "$scratch/settings.ld" <<'LD'
ENTRY(settings_export)
SECTIONS {
    . = 0x03095800;
    .text : { *(.text.entry) *(.text*) *(.rodata*) . = ALIGN(4); }
    .bss (NOLOAD) : { start_bss = .; *(.bss*) end_bss = .; }
}
LD
arm-none-eabi-gcc -mthumb -mcpu=cortex-m3 -Os -ffreestanding -fno-unwind-tables \
    -fno-asynchronous-unwind-tables -Isrc -nostdlib -T "$scratch/settings.ld" \
    settings/backup.c -o "$scratch/settings.elf"
arm-none-eabi-objcopy -O binary -j .text "$scratch/settings.elf" "$scratch/settings.bin"
arm-none-eabi-nm -g "$scratch/settings.elf" > "$scratch/settings.nm"
PYTHONDONTWRITEBYTECODE=1 python3 - "$scratch" "$firmware" "$out" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, "tools")
from rknano_fw import load

scratch, firmware, out = map(Path, sys.argv[1:])
image = load(firmware)
data = (scratch / "settings.bin").read_bytes()
syms = {name: int(addr, 16) for addr, _, name in
        (row.split() for row in (scratch / "settings.nm").read_text().splitlines())}
start, bss, end = (syms[name] for name in ("settings_export", "start_bss", "end_bss"))
assert start == 0x03095800 and start + len(data) == bss and end <= 0x03097400
address = 0x0308A148
offset, room = image.region(40, address)
assert len(data) <= room and address + len(data) <= 0x0308D148
assert not any(image.d[offset:offset + len(data)])
assert not any(image.modules[66][name] for name in ("code_exec", "code_len", "data_len", "bss_len"))
module = image.modules[40]
load_address = module["code_load"] + address - module["code_exec"]
# Replace the entire previous overlay lifetime, including its menu-cache tag.
clear = 0x03097400 - bss
entry = (load_address, start, len(data), load_address, bss, 0, bss, clear)
out.with_suffix(".nm").write_text((scratch / "settings.nm").read_text())
out.write_text("modtab:66:" + ",".join(f"{word:x}" for word in entry) +
               f"\n40:{address:x}:{data.hex()}\n")
print(f"Settings backup worker: {len(data)} B code, {end-bss} B scratch")
PY

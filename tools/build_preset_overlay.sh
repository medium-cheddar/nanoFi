#!/usr/bin/env bash
# Build and stage the native preset overlay (65) and its TXT parser (67) and
# compiler (68), which take turns in one RAM window. This flag is opt-in.
set -euo pipefail
out=$1
fw=$2
mkdir -p "$out"
link() {
    name=$1
    shift
    arm-none-eabi-gcc -mthumb -mcpu=cortex-m3 -Os -ffreestanding -ffunction-sections \
        -fdata-sections -Wall -Wextra -Werror -Isrc -nostdlib -T preset/overlay.ld \
        -Wl,--gc-sections,--no-warn-rwx-segments "$@" src/libc.c -lgcc -o "$out/$name.elf"
    arm-none-eabi-objcopy -O binary -j .text "$out/$name.elf" "$out/$name.bin"
    arm-none-eabi-nm -n "$out/$name.elf" > "$out/$name.nm"
}
link eq-overlay -Wl,-e,eq_overlay_stage,-u,eq_overlay_cache_labels,-u,eq_overlay_render_label,-u,eq_overlay_confirm,-u,eq_overlay_apply \
    preset/{overlay,fat32,exfat,binary}.c
link eq-text-parse -Wl,-e,eq_worker_entry preset/{text-parse,text,apo}.c
link eq-text-compile -Wl,-e,eq_worker_entry preset/{text-compile,encode,compile,binary}.c
python3 - "$out" "$fw" <<'PY'
from pathlib import Path
import sys
sys.path.insert(0, "tools")
from rknano_fw import load

out, image = Path(sys.argv[1]), load(sys.argv[2])
STAGE_MODULE, STAGE_END, WINDOW, VOLUME = 40, 0x0308D148, 0x03095800, 0x03096F00
stage_address = 0x03088148
stage = image.modules[STAGE_MODULE]
lines = []
CATALOG = 0x03096c60
for module, name, entry_symbol in ((65, "eq-overlay", "eq_overlay_stage"),
                                   (67, "eq-text-parse", "eq_worker_entry"),
                                   (68, "eq-text-compile", "eq_worker_entry")):
    data = (out / f"{name}.bin").read_bytes()
    symbols = {symbol: int(address, 16) for address, _, symbol in
               (row.split() for row in (out / f"{name}.nm").read_text().splitlines())}
    start, bss, end = (symbols[symbol] for symbol in ("__eq_start", "__eq_bss", "__eq_end"))
    assert start == symbols[entry_symbol] == WINDOW and end <= CATALOG
    assert symbols["eq_shared_volume"] == VOLUME and 0 <= bss - start - len(data) <= 7
    data = data.ljust(bss - start, b"\0")
    assert not any(image.modules[module][key] for key in ("code_exec", "code_len", "data_len", "bss_len"))
    offset, room = image.region(STAGE_MODULE, stage_address)
    assert len(data) <= room and stage_address + len(data) <= STAGE_END
    assert not any(image.d[offset:offset + len(data)]), "Overlay staging bytes occupied"
    load_address = stage["code_load"] + (stage_address - stage["code_exec"])
    # Only module 65 is loaded with its BSS cleared, the shared volume included.
    clear = 0x03097400 - bss if module == 65 else 0
    entry = (load_address, start, len(data), load_address, bss, 0, bss, clear)
    lines += [f"modtab:{module}:" + ",".join(f"{word:x}" for word in entry),
              f"{STAGE_MODULE}:{stage_address:x}:{data.hex()}"]
    print(f"Preset module {module}: {len(data)} B code, {end - bss} B private BSS, {CATALOG - end} B spare before shared catalog")
    stage_address += (len(data) + 3) & ~3
    if module == 65:
        syms = symbols
print(f"Preset staging: {STAGE_END - stage_address} B spare in module {STAGE_MODULE}")
(out / "eq-overlay.patch").write_text("\n".join(lines) + "\n")
(out / "eq-overlay.h").write_text(
    f'#define EQ_OVERLAY_MODULE 65\n'
    f'#define EQ_CACHE_LABELS 0x{syms["eq_overlay_cache_labels"]:08x}\n'
    f'#define EQ_CACHE_MAGIC 0x4e464551\n'
    f'#define EQ_CACHE_TAG 0x{syms["eq_cache_tag"]:08x}\n'
    f'#define EQ_RENDER_LABEL 0x{syms["eq_overlay_render_label"]:08x}\n'
    f'#define EQ_MENU_CONFIRM 0x{syms["eq_overlay_confirm"]:08x}\n'
    f'#define EQ_OVERLAY_STAGE 0x{syms["eq_overlay_stage"]:08x}\n'
    f'#define EQ_OVERLAY_APPLY 0x{syms["eq_overlay_apply"]:08x}\n')
PY

#!/bin/sh
# Prepare sidecars beside the immediate TXT exports in a supplied EQ folder.
set -eu
if [ "$#" -ne 1 ] || [ ! -d "$1" ]; then
    echo "Usage: $0 EQ-directory" >&2
    exit 2
fi
root=$(CDPATH='' cd -- "$(dirname -- "$0")/.." && pwd -P)
directory=$(CDPATH='' cd -- "$1" && pwd -P)
scratch=$(mktemp -d "${TMPDIR:-/tmp}/nanofi-eqb.XXXXXX")
trap 'rm -rf -- "$scratch"' EXIT
"${CC:-cc}" -std=c11 -O2 "$root/preset/apo.c" "$root/preset/compile.c" \
    "$root/preset/binary.c" "$root/preset/encode.c" "$root/preset/convert.c" -o "$scratch/convert"

# Stage on the card so the final rename keeps a complete EQB visible.
publish() (
    stage=$(mktemp -d "$directory/.nanofi-eqb.XXXXXX") || exit 1
    trap 'rm -f -- "$stage/preset.eqb"; rmdir -- "$stage"' EXIT
    cp "$scratch/check.eqb" "$stage/preset.eqb" &&
        mv -f -- "$stage/preset.eqb" "$1"
)

failed=0
for source in "$directory"/*.[tT][xX][tT]; do
    [ -f "$source" ] || continue
    sidecar=${source%.*}.eqb
    if [ ! -e "$sidecar" ] && [ ! -L "$sidecar" ] && [ -e "${source%.*}.EQB" ]; then
        sidecar=${source%.*}.EQB
    fi
    if [ -L "$sidecar" ] || { [ -e "$sidecar" ] &&
        { [ ! -f "$sidecar" ] || [ "$(head -c 4 "$sidecar")" != EQB1 ]; }; }; then
        printf 'Refusing to replace a non-EQB sidecar: %s\n' "$sidecar" >&2
        failed=1
        continue
    fi
    rm -f -- "$scratch/check.eqb"
    if ! "$scratch/convert" "$source" "$scratch/check.eqb"; then
        printf 'Preset conversion failed: %s\n' "$source" >&2
        failed=1
        continue
    fi
    if ! cmp -s "$scratch/check.eqb" "$sidecar" && ! publish "$sidecar"; then
        printf 'Could not install sidecar: %s\n' "$sidecar" >&2
        failed=1
    fi
done
exit "$failed"

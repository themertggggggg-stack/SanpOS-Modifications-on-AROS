#!/bin/bash
# SanpOS: replace Devs/input.device inside an existing ISO with one that has
# a 256 KB stack. Everything else in the ISO stays the same.
#
# Usage: bash sanpos-update-input.sh /path/to/your-oct3.iso
set -e

ISO_IN="$1"
if [ -z "$ISO_IN" ] || [ ! -f "$ISO_IN" ]; then
    echo "Usage: bash $0 /path/to/your-oct3.iso" >&2
    exit 1
fi

SRC=~/arosbuilds/AROS
BUILD=~/arosbuilds/core-pc-x86_64
HDR="$SRC/rom/devs/input/input_intern.h"
DEV="$BUILD/bin/pc-x86_64/AROS/Devs/input.device"
ISO_OUT="${ISO_IN%.iso}-bigstack.iso"

# xorriso is needed to edit the ISO
command -v xorriso >/dev/null || sudo apt-get install -y xorriso

# 1. Stack patch
if ! grep -q 'IDTASK_STACKSIZE.*(256 \* 1024)' "$HDR"; then
    sed -i -E 's|^#define[[:space:]]+IDTASK_STACKSIZE[[:space:]].*$|/* SanpOS: was (AROS_STACKSIZE + 10240); decorations overflowed it */\n#define IDTASK_STACKSIZE (256 * 1024)|' "$HDR"
fi
grep -q 'IDTASK_STACKSIZE.*(256 \* 1024)' "$HDR" || { echo "Stack patch failed." >&2; exit 1; }
echo "[1/3] Stack patch in place."

# 2. Build only input.device
echo "[2/3] Building input.device..."
cd "$BUILD"
rm -f "$DEV"
make kernel-input-quick || make kernel-input
[ -f "$DEV" ] || { echo "input.device was not built." >&2; exit 1; }

# 3. Swap it into a copy of the ISO, keeping the boot setup
echo "[3/3] Writing new ISO..."
rm -f "$ISO_OUT"
xorriso -indev "$ISO_IN" -outdev "$ISO_OUT" \
    -boot_image any replay \
    -map "$DEV" /Devs/input.device

echo
echo "Done: $ISO_OUT"

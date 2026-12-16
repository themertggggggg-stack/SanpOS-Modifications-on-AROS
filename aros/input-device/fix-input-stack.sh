#!/bin/bash
# SanpOS: raise input.device stack to 256 KB and rebuild.
# Safe to run more than once.
set -e

SRC=~/arosbuilds/AROS
HDR="$SRC/rom/devs/input/input_intern.h"

# Find the build folder (the one with config.status, outside the source tree)
BUILD=$(dirname "$(find ~/arosbuilds -maxdepth 2 -name config.status -not -path "$SRC/*" | head -n1)")
if [ ! -f "$BUILD/config.status" ]; then
    echo "Could not find your AROS build folder in ~/arosbuilds." >&2
    exit 1
fi

if [ ! -f "$HDR" ]; then
    echo "Could not find $HDR" >&2
    exit 1
fi

# Patch the header (whitespace-proof)
if grep -q 'IDTASK_STACKSIZE.*(256 \* 1024)' "$HDR"; then
    echo "Patch already applied."
else
    sed -i -E 's|^#define[[:space:]]+IDTASK_STACKSIZE[[:space:]].*$|/* SanpOS: was (AROS_STACKSIZE + 10240); decorations overflowed it */\n#define IDTASK_STACKSIZE (256 * 1024)|' "$HDR"
    grep -q 'IDTASK_STACKSIZE (256 \* 1024)' "$HDR" || { echo "Patch failed." >&2; exit 1; }
    echo "Patch applied."
fi

# Build
echo "Building in $BUILD ..."
cd "$BUILD"
make -j"$(nproc)"

echo
echo "Done. New boot files:"
echo "  $BUILD/bin/pc-x86_64/AROS/boot/"

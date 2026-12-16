#!/bin/bash
# SanpOS: stops the e1000 network driver freezing the whole system under heavy traffic.
# Usage:  bash apply_e1000_fix.sh  [path-to-AROS-source]      (default: ~/arosbuilds/AROS)
SRC="${1:-$HOME/arosbuilds/AROS}"
P="$(dirname "$(readlink -f "$0")")/sanpos_e1000_txfix.patch"
[ -d "$SRC/workbench/devs/networks/e1000" ] || { echo "No e1000 driver under $SRC - give the AROS source drawer as the first argument"; exit 1; }
cd "$SRC" || exit 1
if grep -q "SanpOS fix" workbench/devs/networks/e1000/e1000.c; then echo "Already patched."; exit 0; fi
patch -p1 --dry-run < "$P" >/dev/null || { echo "The patch does not fit this source (the driver differs). Nothing was changed. Send me workbench/devs/networks/e1000/e1000.c and unit.c."; exit 1; }
patch -p1 < "$P" && echo "Patched. Now rebuild AROS the way you normally do (the driver is e1000.device); a rebuild of only that device: run  make workbench-devs-networks-e1000  in your AROS build drawer."

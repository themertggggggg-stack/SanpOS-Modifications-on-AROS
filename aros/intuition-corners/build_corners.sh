#!/bin/bash
# One command: adds rounded window corners to Intuition, rebuilds, and makes an update CD -> Desktop\SanpCorners_<n>.iso
#   bash "/mnt/c/Users/theme/Desktop/Ndev/SANPRANTA source code/SanpCorners/build_corners.sh"
HERE="$(cd "$(dirname "$0")" && pwd)"
AROS=~/arosbuilds/AROS; BUILD=~/arosbuilds/core-pc-x86_64
K="$BUILD/bin/pc-x86_64/AROS/boot/pc/kernel"
HDR="$AROS/rom/devs/input/input_intern.h"
[ -d "$AROS/rom/intuition" ] || { echo "AROS tree not found: $AROS"; exit 1; }
sed -i 's/\r$//' "$HERE"/*.py "$HERE"/*.inc 2>/dev/null
P=$HOME/corners_pkg; rm -rf "$P"; mkdir -p "$P"
echo "== patching Intuition (window corners)"
python3 "$HERE/apply_corners.py" "$AROS" || exit 1
NEEDINPUT=0
if grep -q 'IDTASK_STACKSIZE.*(256 \* 1024)' "$HDR" 2>/dev/null; then echo "== input.device stack: already 256 KB in the source"
else
  echo "== input.device stack is still small: raising it to 256 KB too (input.device will be in the update)"
  sed -i -E 's|^#define[[:space:]]+IDTASK_STACKSIZE[[:space:]].*$|/* SanpOS: was (AROS_STACKSIZE + 10240); decorations overflowed it */\n#define IDTASK_STACKSIZE (256 * 1024)|' "$HDR"
  grep -q 'IDTASK_STACKSIZE.*(256 \* 1024)' "$HDR" || { echo "stack patch failed"; exit 1; }
  NEEDINPUT=1
fi
echo "== building Intuition + the kernel (a few minutes)"
rm -f /mnt/c/Users/theme/Desktop/SanpCorners_*.iso
touch "$AROS/rom/intuition/intuition_misc.c"
find "$BUILD" -name "intuition.library" -type f -delete 2>/dev/null; find "$BUILD" -path "*rom/intuition*" -name "*.o" -delete 2>/dev/null; rm -f "$K"
( cd "$BUILD" && make kernel-intuition 2>&1 ) > "$P/build.log"
if [ $NEEDINPUT = 1 ]; then rm -f "$BUILD/bin/pc-x86_64/AROS/Devs/input.device"; ( cd "$BUILD" && { make kernel-input-quick || make kernel-input; } 2>&1 ) >> "$P/build.log"; fi
( cd "$BUILD" && make kernel-pc-x86_64-kernel 2>&1 ) >> "$P/build.log"
tail -6 "$P/build.log"
if grep -qE "error:|\*\*\* |Error [0-9]" "$P/build.log"; then grep -E "error:|\*\*\* |Error [0-9]" "$P/build.log" | head -10; echo "BUILD ERRORS - send the lines above "; exit 1; fi
L=$(find "$BUILD/bin/pc-x86_64/AROS" -name "intuition.library" -type f 2>/dev/null | head -1)
[ -n "$L" ] || { echo "intuition.library was not found in the build - check the lines above"; exit 1; }
if grep -aq "SanpCornersStamp:2" "$L"; then echo "CHECK OK: corner code is inside intuition.library"; else echo "CHECK FAILED: corner code NOT in intuition.library - check this whole output"; exit 1; fi
if grep -aq "SanpWinFxStamp:8294400" "$L"; then echo "CHECK OK: window effects (WinFx) are still inside too"; else echo "WARNING: WinFx stamp missing from intuition.library - tell the maintainer"; fi
[ -f "$K" ] || { echo "no kernel built"; exit 1; }
DEV="$BUILD/bin/pc-x86_64/AROS/Devs/input.device"
if [ $NEEDINPUT = 1 ] && [ ! -f "$DEV" ]; then echo "input.device was not built - check the lines above"; exit 1; fi
T=$(date +%H%M%S); VOL="SANPCR$T"; W=$HOME/sanpos_corners_build
rm -rf "$W" && mkdir -p "$W" || exit 1
cp "$L" "$W/intuition.library" && cp "$K" "$W/kernel" || exit 1
[ $NEEDINPUT = 1 ] && cp "$DEV" "$W/input.device"
{
echo '.key dummy'
echo 'FailAt 21'
echo 'CD SANPCRX:'
echo 'Echo >SYS:SanpCorners.txt "SanpCorners report"'
echo 'RequestChoice "SanpOS Update" "This update rounds the corners of windows.*NIt replaces the SanpOS kernel and Intuition wherever they are found and keeps backups (.precorner).*N*NInstall now?" "Install" "Cancel" >T:sanp_cr'
echo 'Search T:sanp_cr "1" QUIET'
echo 'IF WARN'
echo '  Skip END'
echo 'ENDIF'
for X in SYS:boot/pc/kernel SYS:boot/kernel SYS:kernel SYS:Boot/pc/kernel BOOT:boot/pc/kernel BOOT:kernel DH0:boot/pc/kernel DH1:boot/pc/kernel DH2:boot/pc/kernel DH3:boot/pc/kernel; do
cat <<EOK
IF EXISTS $X
  IF NOT EXISTS $X.precorner
    Copy $X $X.precorner QUIET
  ENDIF
  Copy SANPCRX:kernel $X.new QUIET
  Delete $X QUIET
  Rename $X.new $X
  Echo >>SYS:SanpCorners.txt "kernel updated: $X"
ENDIF
EOK
done
cat <<'EOK'
IF EXISTS SYS:Libs/intuition.library
  IF NOT EXISTS SYS:Libs/intuition.library.precorner
    Copy SYS:Libs/intuition.library SYS:Libs/intuition.library.precorner QUIET
  ENDIF
  Copy SANPCRX:intuition.library SYS:Libs/intuition.library CLONE QUIET
  Echo >>SYS:SanpCorners.txt "intuition.library updated"
ENDIF
EOK
if [ $NEEDINPUT = 1 ]; then cat <<'EOK'
IF EXISTS SYS:Devs/input.device
  IF NOT EXISTS SYS:Devs/input.device.precorner
    Copy SYS:Devs/input.device SYS:Devs/input.device.precorner QUIET
  ENDIF
  Copy SANPCRX:input.device SYS:Devs/input.device CLONE QUIET
  Echo >>SYS:SanpCorners.txt "input.device updated (256 KB stack)"
ENDIF
EOK
fi
cat <<'EOK'
RequestChoice "SanpOS Update" "Done. What was changed is listed in SYS:SanpCorners.txt.*NRestart now to use it." "Restart" "Later" >T:sanp_cr
Search T:sanp_cr "1" QUIET
IF NOT WARN
  Reboot
ENDIF
LAB END
EOK
} > "$W/Update"
cat > "$W/Restore" <<'EOR'
.key dummy
FailAt 21
IF EXISTS SYS:Libs/intuition.library.precorner
  Copy SYS:Libs/intuition.library.precorner SYS:Libs/intuition.library CLONE QUIET
ENDIF
IF EXISTS SYS:Devs/input.device.precorner
  Copy SYS:Devs/input.device.precorner SYS:Devs/input.device CLONE QUIET
ENDIF
IF EXISTS SYS:boot/pc/kernel.precorner
  Copy SYS:boot/pc/kernel.precorner SYS:boot/pc/kernel QUIET
ENDIF
IF EXISTS BOOT:boot/pc/kernel.precorner
  Copy BOOT:boot/pc/kernel.precorner BOOT:boot/pc/kernel QUIET
ENDIF
IF EXISTS SYS:boot/kernel.precorner
  Copy SYS:boot/kernel.precorner SYS:boot/kernel QUIET
ENDIF
RequestChoice "SanpOS Update" "The files from before the corner update are back.*NRestart to use them." "OK" >NIL:
EOR
sed -i "s/SANPCRX/$VOL/" "$W/Update"
ISO="/mnt/c/Users/theme/Desktop/SanpCorners_$T.iso"
if command -v xorriso >/dev/null; then xorriso -as mkisofs -V $VOL -J -R -o "$ISO" "$W" 2>&1 | tail -1
else genisoimage -quiet -V $VOL -J -R -o "$ISO" "$W"; fi
[ -f "$ISO" ] && echo "DONE: C:\\Users\\theme\\Desktop\\SanpCorners_$T.iso - take a VMware snapshot, mount it, then in CLine:  Execute $VOL:Update   (undo later: Execute $VOL:Restore)" || echo "ISO FAILED"

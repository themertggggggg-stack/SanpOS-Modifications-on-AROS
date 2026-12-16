#!/bin/bash
# Rounded bottom window corners (+ optional flat border colour). Builds C:Decoration and makes an installer ISO.
#   cd /mnt/c/Users/theme/Desktop/wanderer_toolbar && bash build_decor.sh decor1
N=${1:?give an iso name, e.g. decor1}
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HOME/arosbuilds; SRC=$A/AROS/workbench/c/Decoration; B=$A/core-pc-x86_64
[ -f $SRC/windowdecorclass.c ] || { echo "can't find $SRC/windowdecorclass.c"; exit 1; }
[ -f $SRC/windowdecorclass.c.orig ] || cp $SRC/windowdecorclass.c $SRC/windowdecorclass.c.orig
cp $SRC/windowdecorclass.c.orig $SRC/windowdecorclass.c
python3 $HERE/patch_decor_safe.py $SRC/windowdecorclass.c || exit 1
cd $B || exit 1
echo "building Decoration..."
make workbench-c-decoration > $HERE/build_decor2.log 2>&1 || { echo "BUILD FAILED. Errors:"; grep -n "error" $HERE/build_decor2.log | head -20; tail -20 $HERE/build_decor2.log; exit 1; }
BIN=$(find $B/bin -type f -name Decoration -path "*AROS/C/*" | head -1)
[ -n "$BIN" ] || { echo "no Decoration binary found"; exit 1; }
rm -rf /tmp/dc_iso && mkdir -p /tmp/dc_iso/Decor && cp $BIN /tmp/dc_iso/Decor/Decoration
cat > /tmp/dc_iso/Decor/InstallDecor <<'E1'
; Rounded bottom window corners. Undo: Execute RestoreDecor
If NOT EXISTS SYS:C/Decoration.orig
  Copy SYS:C/Decoration SYS:C/Decoration.orig
EndIf
Copy Decoration SYS:C/Decoration
Protect SYS:C/Decoration +e
Echo "Installed. Reboot."
E1
cat > /tmp/dc_iso/Decor/RestoreDecor <<'E2'
If EXISTS SYS:C/Decoration.orig
  Copy SYS:C/Decoration.orig SYS:C/Decoration
  Protect SYS:C/Decoration +e
  Echo "Restored. Reboot."
EndIf
E2
genisoimage -V "$N" -J -R -o /mnt/c/Users/theme/Desktop/$N.iso /tmp/dc_iso >/dev/null 2>&1 && ls -la /mnt/c/Users/theme/Desktop/$N.iso

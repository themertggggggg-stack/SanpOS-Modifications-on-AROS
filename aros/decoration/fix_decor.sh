#!/bin/bash
# One-shot: UNDO the old (crashy) decoration patch in the source, apply the SAFE one, build, make an ISO.
#   cd /mnt/c/Users/theme/Desktop/wanderer_decor && bash fix_decor.sh
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HOME/arosbuilds; R=$A/AROS; D=workbench/c/Decoration; SRC=$R/$D/windowdecorclass.c; B=$A/core-pc-x86_64
OUT=/mnt/c/Users/theme/Desktop/decor_safe_$(date +%H%M%S).iso
[ -f "$SRC" ] || { echo "can't find $SRC"; exit 1; }

echo "[1/4] undoing old patch -> pristine source"
if (cd $R && git rev-parse --git-dir >/dev/null 2>&1 && git checkout -- $D/windowdecorclass.c 2>/dev/null); then
  echo "      restored from git"
elif [ -f $SRC.orig ] && ! grep -q SANP_DECOR $SRC.orig; then
  cp $SRC.orig $SRC; echo "      restored from .orig"
else
  echo "      no clean copy found (git + .orig both unusable)"; exit 1
fi
grep -q SANP_DECOR $SRC && { echo "      still patched?!"; exit 1; }

echo "[2/4] applying SAFE patch"
python3 $HERE/patch_decor_safe.py $SRC || exit 1

echo "[3/4] building"
cd $B || exit 1
make workbench-c-decoration > $HERE/build_decor2.log 2>&1 || { echo "BUILD FAILED:"; grep -n "error" $HERE/build_decor2.log | head -20; tail -15 $HERE/build_decor2.log; exit 1; }
BIN=$(find $B/bin -type f -name Decoration -path "*AROS/C/*" | head -1)
[ -n "$BIN" ] || { echo "no Decoration binary"; exit 1; }

echo "[4/4] making ISO"
S=/tmp/dc_safe; rm -rf $S; mkdir -p $S/Decor; cp $BIN $S/Decor/Decoration
cat > $S/Decor/InstallDecor <<'E1'
; SAFE rounded bottom corners. Overwrites any older (crashy) Decoration. Undo: Execute RestoreDecor
If NOT EXISTS SYS:C/Decoration.orig
  Copy SYS:C/Decoration SYS:C/Decoration.orig
EndIf
Copy Decoration SYS:C/Decoration
Protect SYS:C/Decoration +e
Echo "Installed. Reboot."
E1
cat > $S/Decor/RestoreDecor <<'E2'
If EXISTS SYS:C/Decoration.orig
  Copy SYS:C/Decoration.orig SYS:C/Decoration
  Protect SYS:C/Decoration +e
  Echo "Restored original. Reboot."
EndIf
E2
genisoimage -V DECORSAFE -J -R -o "$OUT" $S >/dev/null 2>&1 && echo "DONE: $OUT"

#!/bin/bash
# One command: patches Intuition (window effects), rebuilds the kernel, makes a SanpOS update CD -> Desktop\SanpOSWinFx_<n>.iso
#   bash "/mnt/c/Users/theme/Desktop/Ndev/SANPRANTA source code/build_winfx.sh"
SRC="/mnt/c/Users/theme/Desktop/Ndev/SANPRANTA source code"
AROS=~/arosbuilds/AROS; BUILD=~/arosbuilds/core-pc-x86_64
K="$BUILD/bin/pc-x86_64/AROS/boot/pc/kernel"
[ -d "$AROS/rom/intuition" ] || { echo "AROS tree not found: $AROS"; exit 1; }
P=$HOME/winfx_pkg; rm -rf "$P"; mkdir -p "$P"; cd "$P" || exit 1
unzip -q "$SRC/SanpOS_WinFx_kernel.zip" || { echo "unzip failed"; exit 1; }
echo "== patching Intuition"
python3 "$P/apply_winfx.py" "$AROS" || exit 1
echo "== building Intuition + the kernel (a few minutes)"
rm -f /mnt/c/Users/theme/Desktop/SanpOSWinFx_*.iso
touch "$AROS/rom/intuition/winfx.c"
find "$BUILD" -name "intuition.library" -type f -delete 2>/dev/null; find "$BUILD" -path "*rom/intuition*" -name "*.o" -delete 2>/dev/null; rm -f "$K"
( cd "$BUILD" && make kernel-intuition 2>&1 ) > "$P/build.log"
( cd "$BUILD" && make kernel-pc-x86_64-kernel 2>&1 ) >> "$P/build.log"
tail -6 "$P/build.log"
if grep -qE "error:|\*\*\* |Error [0-9]" "$P/build.log"; then grep -E "error:|\*\*\* |Error [0-9]" "$P/build.log" | head -10; echo "BUILD ERRORS - send the lines above "; exit 1; fi
if grep -q "intuition/winfx.c" "$P/build.log"; then echo "OK: winfx.c was compiled into Intuition"; else echo "WARNING: winfx.c was NOT compiled - send build.log lines"; grep -n "rom/intuition" "$P/build.log" | head -5; fi
L=$(find "$BUILD/bin/pc-x86_64/AROS" -name "intuition.library" -type f 2>/dev/null | head -1)
echo "intuition.library file: ${L:-none (it is inside the kernel file)}"
if [ -n "$L" ] && grep -aq "SanpWinFxStamp:8294400" "$L"; then echo "CHECK OK: new limit (3840x2160) is inside intuition.library"; else echo "CHECK FAILED: new limit NOT in intuition.library - check this whole output"; exit 1; fi
if grep -aq "SanpWinFxStamp:8294400" "$K"; then echo "CHECK: new limit is also visible inside the kernel file"; else echo "(kernel file is packed, cannot see inside - fine if the line above says OK)"; fi
[ -f "$K" ] || { echo "no kernel built"; exit 1; }
T=$(date +%H%M%S); VOL="SANPFX$T"; W=$HOME/sanpos_winfx_build
rm -rf "$W" && mkdir -p "$W" || exit 1
[ -n "$L" ] || { echo "intuition.library was not found in the build - check the lines above"; exit 1; }
cp "$L" "$W/intuition.library" || exit 1
cp "$K" "$W/kernel" || exit 1
{
echo '.key dummy'
echo 'FailAt 21'
echo 'CD SANPFXX:'
echo 'Echo >SYS:SanpFx.txt "SanpFx report"'
echo 'Assign LIST >>SYS:SanpFx.txt'
echo 'Dir SYS: >>SYS:SanpFx.txt'
echo 'Dir SYS:boot ALL >>SYS:SanpFx.txt'
echo 'RequestChoice "SanpOS Update" "This update lets Intuition open windows off-screen so the open animation can play from the real window.*NIt replaces the SanpOS kernel and Intuition wherever they are found and keeps backups.*N*NInstall now?" "Install" "Cancel" >T:sanp_up'
echo 'Search T:sanp_up "1" QUIET'
echo 'IF WARN'
echo '  Skip END'
echo 'ENDIF'
for P in SYS:boot/pc/kernel SYS:boot/kernel SYS:kernel SYS:Boot/pc/kernel BOOT:boot/pc/kernel BOOT:kernel DH0:boot/pc/kernel DH1:boot/pc/kernel DH2:boot/pc/kernel DH3:boot/pc/kernel; do
cat <<EOK
IF EXISTS $P
  IF NOT EXISTS $P.orig
    Copy $P $P.orig QUIET
  ENDIF
  Copy SANPFXX:kernel $P.new QUIET
  Delete $P QUIET
  Rename $P.new $P
  Echo >>SYS:SanpFx.txt "kernel updated: $P"
ENDIF
EOK
done
cat <<'EOK'
IF EXISTS SYS:Libs/intuition.library
  IF NOT EXISTS SYS:Libs/intuition.library.orig
    Copy SYS:Libs/intuition.library SYS:Libs/intuition.library.orig QUIET
  ENDIF
  Copy SANPFXX:intuition.library SYS:Libs/intuition.library CLONE QUIET
  Echo >>SYS:SanpFx.txt "intuition.library updated"
ENDIF
RequestChoice "SanpOS Update" "Done. What was changed is listed in SYS:SanpFx.txt.*NRestart now to use it." "Restart" "Later" >T:sanp_up
Search T:sanp_up "1" QUIET
IF NOT WARN
  Reboot
ENDIF
LAB END
EOK
} > "$W/Update"
cat > "$W/Restore" <<'EOR'
.key dummy
FailAt 21
IF EXISTS SYS:Libs/intuition.library.orig
  Copy SYS:Libs/intuition.library.orig SYS:Libs/intuition.library CLONE QUIET
ENDIF
IF EXISTS SYS:boot/pc/kernel.orig
  Copy SYS:boot/pc/kernel.orig SYS:boot/pc/kernel QUIET
ENDIF
IF EXISTS BOOT:boot/pc/kernel.orig
  Copy BOOT:boot/pc/kernel.orig BOOT:boot/pc/kernel QUIET
ENDIF
IF EXISTS SYS:boot/kernel.orig
  Copy SYS:boot/kernel.orig SYS:boot/kernel QUIET
ENDIF
RequestChoice "SanpOS Update" "The original files are back (where backups existed).*NRestart to use them." "OK" >NIL:
EOR
sed -i "s/SANPFXX/$VOL/" "$W/Update"
ISO="/mnt/c/Users/theme/Desktop/SanpOSWinFx_$T.iso"
if command -v xorriso >/dev/null; then xorriso -as mkisofs -V $VOL -J -R -o "$ISO" "$W" 2>&1 | tail -1
else genisoimage -quiet -V $VOL -J -R -o "$ISO" "$W"; fi
[ -f "$ISO" ] && echo "DONE: C:\\Users\\theme\\Desktop\\SanpOSWinFx_$T.iso - mount it in VMware, then in CLine:  Execute $VOL:Update   (restore later: Execute $VOL:Restore)" || echo "ISO FAILED"

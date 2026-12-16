#!/bin/bash
# One command: makes sure the task.resource crash fix is in your AROS source, rebuilds the kernel, PACKS it the way SanpOS boots it (kernel.gz)
# and makes an update CD -> Desktop\SanpKernel_<n>.iso.
#   bash "/mnt/c/Users/theme/Desktop/Ndev/SANPRANTA source code/SanpKernel/build_kernel_update.sh"
HERE="$(cd "$(dirname "$0")" && pwd)"
AROS=~/arosbuilds/AROS; BUILD=~/arosbuilds/core-pc-x86_64
F="$AROS/rom/task/task_execfuncs.c"
KD="$BUILD/bin/pc-x86_64/AROS/boot/pc"
[ -f "$F" ] || { echo "not found: $F"; exit 1; }
sed -i 's/\r$//' "$HERE"/*.py 2>/dev/null
echo "== task.resource fix"
cp -n "$F" "$F.orig"
python3 "$HERE/fix_taskres.py" "$F" || exit 1
python3 - "$F" <<'PY' || exit 1
import sys
f=sys.argv[1]; s=open(f,newline='').read(); crlf='\r\n' in s; s=s.replace('\r\n','\n')
if 'SanpTaskFix:1' in s: print("stamp already there"); sys.exit(0)
a='#define DTS(x)\n'
if s.count(a)!=1: print("stamp anchor not found"); sys.exit(1)
s=s.replace(a,a+'\nstatic const char SanpTaskFixStamp[] __attribute__((used)) = "SanpTaskFix:1";\n',1)
if crlf: s=s.replace('\n','\r\n')
open(f,'w',newline='').write(s); print("stamp added")
PY
grep -q "SanpOS fix: the NewTasks scan" "$F" || { echo "the fix is not in the source"; exit 1; }
echo "== building the kernel (a few minutes)"
P=$HOME/kernel_pkg; rm -rf "$P"; mkdir -p "$P"
rm -f /mnt/c/Users/theme/Desktop/SanpKernel_*.iso 2>/dev/null
touch "$F"; find "$BUILD" -path "*rom/task*" -name "*.o" -delete 2>/dev/null
rm -f "$KD/kernel" "$KD/kernel.gz"
( cd "$BUILD" && make kernel-pc-x86_64-kernel 2>&1 ) > "$P/build.log"
tail -4 "$P/build.log"
if grep -qE "error:|\*\*\* |Error [0-9]" "$P/build.log"; then grep -E "error:|\*\*\* |Error [0-9]" "$P/build.log" | head -10; echo "BUILD ERRORS - send the lines above "; exit 1; fi
[ -f "$KD/kernel" ] || { echo "no kernel built - check the lines above"; exit 1; }
if grep -aq "SanpTaskFix:1" "$KD/kernel"; then echo "CHECK OK: the fix is inside the new kernel"; else echo "CHECK FAILED: the fix is NOT inside the kernel - check this whole output"; exit 1; fi
# pack exactly like the AROS build does (gzip -9 -f kernel -> kernel.gz); keep an unpacked copy for the check
cp "$KD/kernel" "$P/kernel.unpacked"
gzip -9 -f "$KD/kernel" || { echo "gzip failed"; exit 1; }
[ -f "$KD/kernel.gz" ] || { echo "kernel.gz was not made"; exit 1; }
zcat "$KD/kernel.gz" | grep -aq "SanpTaskFix:1" && echo "CHECK OK: kernel.gz unpacks and holds the fix" || { echo "CHECK FAILED: kernel.gz does not hold the fix"; exit 1; }
cmp -s <(zcat "$KD/kernel.gz") "$P/kernel.unpacked" || { echo "CHECK FAILED: kernel.gz does not match the kernel"; exit 1; }
T=$(date +%H%M%S); VOL="SANPKR$T"; W=$HOME/sanpos_kernel_build
rm -rf "$W" && mkdir -p "$W" || exit 1
cp "$KD/kernel.gz" "$W/kernel.gz" || exit 1
{
echo '.key dummy'
echo 'FailAt 21'
echo 'CD SANPKRX:'
echo 'Echo >SYS:SanpKernel.txt "SanpKernel report"'
echo 'RequestChoice "SanpOS Update" "This update fixes the crashes at the start of PdfCraft, CADCraft, LightCraft and VectorCraft (task list corruption in the kernel).*NIt replaces the boot kernel (kernel.gz) and keeps a backup (.prekfix).*N*NInstall now?" "Install" "Cancel" >T:sanp_kr'
echo 'Search T:sanp_kr "1" QUIET'
echo 'IF WARN'
echo '  Skip END'
echo 'ENDIF'
for X in SYS:boot/pc/kernel.gz SYS:boot/kernel.gz BOOT:boot/pc/kernel.gz DH0:boot/pc/kernel.gz DH1:boot/pc/kernel.gz DH2:boot/pc/kernel.gz; do
cat <<EOK
IF EXISTS $X
  Delete $X.new QUIET
  Copy SANPKRX:kernel.gz $X.new QUIET
  IF ERROR
    Delete $X.new QUIET
    Echo >>SYS:SanpKernel.txt "COPY FAILED, nothing changed: $X"
  ELSE
    IF NOT EXISTS $X.prekfix
      Rename $X $X.prekfix
    ELSE
      Delete $X QUIET
    ENDIF
    Rename $X.new $X
    Echo >>SYS:SanpKernel.txt "kernel updated: $X"
  ENDIF
ENDIF
EOK
done
cat <<'EOK'
Search SYS:SanpKernel.txt "kernel updated" QUIET
IF WARN
  RequestChoice "SanpOS Update" "No boot kernel (kernel.gz) was found, nothing was changed.*NSee SYS:SanpKernel.txt" "OK" >NIL:
  Skip END
ENDIF
RequestChoice "SanpOS Update" "Done. What was changed is listed in SYS:SanpKernel.txt.*NRestart now to use it." "Restart" "Later" >T:sanp_kr
Search T:sanp_kr "1" QUIET
IF NOT WARN
  Reboot
ENDIF
LAB END
EOK
} > "$W/Update"
cat > "$W/Restore" <<'EOR'
.key dummy
FailAt 21
IF EXISTS SYS:boot/pc/kernel.gz.prekfix
  Copy SYS:boot/pc/kernel.gz.prekfix SYS:boot/pc/kernel.gz QUIET
ENDIF
IF EXISTS BOOT:boot/pc/kernel.gz.prekfix
  Copy BOOT:boot/pc/kernel.gz.prekfix BOOT:boot/pc/kernel.gz QUIET
ENDIF
IF EXISTS SYS:boot/kernel.gz.prekfix
  Copy SYS:boot/kernel.gz.prekfix SYS:boot/kernel.gz QUIET
ENDIF
RequestChoice "SanpOS Update" "The kernel from before this update is back.*NRestart to use it." "OK" >NIL:
EOR
sed -i "s/SANPKRX/$VOL/" "$W/Update"
ISO="/mnt/c/Users/theme/Desktop/SanpKernel_$T.iso"
if command -v xorriso >/dev/null; then xorriso -as mkisofs -V $VOL -J -R -o "$ISO" "$W" 2>&1 | tail -1
else genisoimage -quiet -V $VOL -J -R -o "$ISO" "$W"; fi
[ -f "$ISO" ] && echo "DONE: C:\\Users\\theme\\Desktop\\SanpKernel_$T.iso - take a VMware snapshot, mount it, then in CLine:  Execute $VOL:Update   (undo later: Execute $VOL:Restore)" || echo "ISO FAILED"

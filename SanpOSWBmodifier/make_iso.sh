#!/bin/bash
# Makes a NEW-named ISO with the bar + install/restore scripts (run in WSL from this folder)
cd "$(dirname "$0")"
[ -f SanpOSWBmodifier ] || { echo "Build first: ./build.sh"; exit 1; }
grep -q TRAYDEPTH SanpOSWBmodifier || { echo "STOP: this SanpOSWBmodifier is an OLD build (no depth gadget). Run: bash build.sh  and check it prints OK."; exit 1; }
STAMP=$(date +%d-%b-%H:%M:%S)
rm -rf isostage; mkdir -p isostage/Bar
cp SanpOSWBmodifier isostage/Bar/
cat > isostage/Bar/InstallBar <<EOS
.key dummy
; the bar that SanpOS starts at boot is SYS:S/SanpOS/SanpOSWBmodifier
IF NOT EXISTS SYS:S/SanpOS/SanpOSWBmodifier.orig
  IF EXISTS SYS:S/SanpOS/SanpOSWBmodifier
    Copy SYS:S/SanpOS/SanpOSWBmodifier SYS:S/SanpOS/SanpOSWBmodifier.orig QUIET
  EndIf
EndIf
Copy BARDRAWERS:Bar/SanpOSWBmodifier SYS:S/SanpOS/SanpOSWBmodifier CLONE
Echo "Installed bar build $STAMP (with depth gadget) into SYS:S/SanpOS. Reboot now."
List SYS:S/SanpOS/SanpOSWBmodifier
EOS
cat > isostage/Bar/RestoreBar <<'EOS'
.key dummy
Copy SYS:S/SanpOS/SanpOSWBmodifier.orig SYS:S/SanpOS/SanpOSWBmodifier CLONE QUIET
Echo "Restored the old bar. Reboot."
EOS
N=Bar_drawers_$(date +%H%M%S).iso
genisoimage -quiet -V BARDRAWERS -J -R -o "/mnt/c/Users/theme/Desktop/$N" isostage && echo "ISO on your Desktop: $N"

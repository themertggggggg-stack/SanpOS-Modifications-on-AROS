#!/bin/bash
# Rebuilds workbench.library + Wanderer's IconVolumeList (default file browser + RAM Disk hiding) and makes a small ADD-ON ISO.
# Usage: bash sanpos-update-wb.sh        -> Desktop/SanpWBUpdate_<time>.iso   (in SanpOS: Execute SANPWB:InstallWB, then reboot)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
BUILD=~/arosbuilds/core-pc-x86_64; BIN=$BUILD/bin/pc-x86_64/AROS
OUT=/mnt/c/Users/theme/Desktop/SanpWBUpdate_$(date +%H%M%S).iso
bash "$HERE/apply_browser_patch.sh" >/dev/null
bash "$HERE/apply_ram_patch.sh"
cd "$BUILD"
for T in workbench-libs-workbench workbench-system-wanderer; do echo "== make $T"; make $T-quick 2>&1 | tail -3 || make $T; done
L="$BIN/Libs/workbench.library"; V="$BIN/Classes/Zune/IconVolumeList.mui"
[ -f "$L" ] && [ -f "$V" ] || { echo "Built files not found: $L / $V"; exit 1; }
ST=$(mktemp -d); mkdir -p "$ST/Files/Libs" "$ST/Files/Classes/Zune"
cp "$L" "$ST/Files/Libs/"; cp "$V" "$ST/Files/Classes/Zune/"
cat > "$ST/InstallWB" <<'EOF'
.KEY dummy
; SanpOS: default file browser (Directory Surfer) + RAM Disk hiding. Backs up the originals as *.sanp_orig. Reboot afterwards.
IF NOT EXISTS SYS:Libs/workbench.library.sanp_orig
  Copy SYS:Libs/workbench.library SYS:Libs/workbench.library.sanp_orig
ENDIF
IF NOT EXISTS SYS:Classes/Zune/IconVolumeList.mui.sanp_orig
  Copy SYS:Classes/Zune/IconVolumeList.mui SYS:Classes/Zune/IconVolumeList.mui.sanp_orig
ENDIF
Copy SANPWB:Files/Libs/workbench.library SYS:Libs/workbench.library
Copy SANPWB:Files/Classes/Zune/IconVolumeList.mui SYS:Classes/Zune/IconVolumeList.mui
Echo "Installed. Reboot SanpOS, then turn the options on in Directory Surfer > Settings."
EOF
xorriso -as mkisofs -V SANPWB -J -r -o "$OUT" "$ST" 2>&1 | tail -2
rm -rf "$ST"; echo; echo "Done: $OUT"

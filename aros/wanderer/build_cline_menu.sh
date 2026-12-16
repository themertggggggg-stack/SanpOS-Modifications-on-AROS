#!/bin/bash
# Patches Wanderer (CLine Terminal menu + toolbar, quick access, auto-arrange, auto-snapshot), rebuilds it + the icon classes, makes an installer ISO.
#   cd /mnt/c/Users/theme/Desktop/wanderer_cline && bash build_cline_menu.sh clinemenu1      (new ISO name each time)
N=${1:?give an iso name, e.g. toolbar3}
HERE=$(cd "$(dirname "$0")" && pwd)
A=$HOME/arosbuilds; SRC=$A/AROS/workbench/system/Wanderer; B=$A/core-pc-x86_64
[ -f $SRC/panel_toolbar.c ] || { echo "can't find $SRC/panel_toolbar.c"; exit 1; }
FILES="panel_toolbar.c wanderer.c iconwindow.c iconwindow_volumelist.c Classes/icondrawerlist.c Classes/iconlist.c Classes/iconlist_private.h"
for f in $FILES; do [ -f $SRC/$f.orig ] || cp $SRC/$f $SRC/$f.orig; cp $SRC/$f.orig $SRC/$f; done   # always patch pristine copies
python3 $HERE/patch_toolbar.py    $SRC/panel_toolbar.c || exit 1
python3 $HERE/patch_wanderer.py $SRC/wanderer.c || exit 1
python3 $HERE/patch_cline.py $SRC/wanderer.c || exit 1
python3 $HERE/patch_iconwindow.py $SRC/iconwindow.c || exit 1
python3 $HERE/patch_snapshot.py $SRC/iconwindow.c $SRC/iconwindow_volumelist.c || exit 1
python3 $HERE/patch_drawerlist.py $SRC/Classes/icondrawerlist.c || exit 1
python3 $HERE/patch_iconlist.py   $SRC/Classes/iconlist.c $SRC/Classes/iconlist_private.h || exit 1
python3 $HERE/patch_listicon.py   $SRC/Classes/iconlist.c || exit 1
touch $HERE/.stamp
cd $B || exit 1
echo "building Wanderer + icon classes (a few minutes)..."
{ make wanderer-classes-iconlist && make wanderer-classes-icondrawerlist && make wanderer-classes-iconvolumelist && make wanderer-classes-iconlistview && make workbench-system-wanderer-app; } > $HERE/build.log 2>&1 \
  || { echo "BUILD FAILED. Errors:"; grep -n "error" $HERE/build.log | head -20; echo "--- last lines of $HERE/build.log:"; tail -25 $HERE/build.log; exit 1; }
BIN=$(find $B/bin -type f -name Wanderer -path "*System/Wanderer*" | head -1)
[ -n "$BIN" ] || { echo "no Wanderer binary found"; exit 1; }
rm -rf /tmp/tb_iso && mkdir -p /tmp/tb_iso/Toolbar/Images /tmp/tb_iso/Toolbar/Classes
cp $BIN /tmp/tb_iso/Toolbar/Wanderer && cp $HERE/Images/*.png /tmp/tb_iso/Toolbar/Images/
INST=/tmp/tb_iso/Toolbar/InstallToolbar; REST=/tmp/tb_iso/Toolbar/RestoreToolbar
{ echo "; Installs the new Wanderer toolbar. Undo: Execute RestoreToolbar"
  echo "If NOT EXISTS SYS:System/Wanderer/Wanderer.orig"
  echo "  Rename SYS:System/Wanderer/Wanderer SYS:System/Wanderer/Wanderer.orig"
  echo "EndIf"
  echo "Copy Wanderer SYS:System/Wanderer/Wanderer"
  echo "Protect SYS:System/Wanderer/Wanderer +e"
  echo "If NOT EXISTS SYS:System/Wanderer/Images"
  echo "  MakeDir SYS:System/Wanderer/Images"
  echo "EndIf"
  echo "Copy Images SYS:System/Wanderer/Images ALL"; } > $INST
{ echo "If EXISTS SYS:System/Wanderer/Wanderer.orig"
  echo "  Copy SYS:System/Wanderer/Wanderer.orig SYS:System/Wanderer/Wanderer"
  echo "  Protect SYS:System/Wanderer/Wanderer +e"
  echo "EndIf"; } > $REST
for M in IconList IconDrawerList IconVolumeList IconListview; do
  F=$(find $B/bin -type f -name "$M.mui" -path "*Classes/Zune*" | head -1)
  [ -n "$F" ] || { echo "missing $M.mui"; exit 1; }
  REL=$(echo "$F" | sed 's|.*/AROS/||')
  cp $F /tmp/tb_iso/Toolbar/Classes/$M.mui
  { echo "If NOT EXISTS SYS:$REL.orig"; echo "  Copy SYS:$REL SYS:$REL.orig"; echo "EndIf"; echo "Copy Classes/$M.mui SYS:$REL"; } >> $INST
  { echo "If EXISTS SYS:$REL.orig"; echo "  Copy SYS:$REL.orig SYS:$REL"; echo "EndIf"; } >> $REST
done
echo 'Echo "Installed. Reboot to start the new Wanderer."' >> $INST
echo 'Echo "Original Wanderer restored. Reboot."' >> $REST
genisoimage -V "$N" -J -R -o /mnt/c/Users/theme/Desktop/$N.iso /tmp/tb_iso >/dev/null 2>&1 && ls -la /mnt/c/Users/theme/Desktop/$N.iso

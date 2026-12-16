#!/bin/bash
# Build SanpOSWBmodifier in Ubuntu WSL (run from this folder)
TC=$HOME/arosbuilds/toolchain-core-x86_64/x86_64-aros-gcc
D=$HOME/arosbuilds/core-pc-x86_64/bin/pc-x86_64/AROS/Development
FLAGS="-O2 -Wall -Wno-pointer-sign -B$D/lib/ -I$D/include -I$D/include/aros/stdc -I$D/include/aros/posixc"
cd "$(dirname "$0")"
mkdir -p obj
sed -i 's/\r$//' *.c *.h 2>/dev/null
fail=0
cc() { # src out extra...
  s=$1; o=$2; shift 2
  if ! $TC $FLAGS "$@" -c $s -o obj/$o 2>obj/$o.err; then echo "FAILED: $s"; cat obj/$o.err; fail=1; fi
}
cc launcher.c launcher.o -DNODETACH
cc launcherprefs.c launcherprefs.o -Dmain=launcherprefs_main
cc sideprefs.c sideprefs.o -Dmain=sideprefs_main
cc app_net.c app_net.o -Dmain=net_main
for f in sanposwb fade boot themewatch winfx topbar quickpanel popup tray netctl apps wbutil app_batt app_bt app_cal app_cfg glass drawerpop mmenu icon64 editmode sidebar confirm quick widgets wall watchdog; do cc $f.c $f.o; done
# widgets: the weather download needs the socket headers; without them the widget only shows what SanpOS Weather saved
if ! $TC $FLAGS -c widgets_net.c -o obj/widgets_net.o 2>obj/widgets_net.err; then echo "(socket headers not found - Weather widget will not download by itself)"; cc widgets_net.c widgets_net.o -DWG_NO_NET; fi
# panel (volume slider): real sound-card volume through AHI; without the AHI headers the slider only remembers its level
if ! $TC $FLAGS -DUSE_AHI -c panel.c -o obj/panel.o 2>obj/panel.err; then
  echo "(AHI headers not found - the volume slider will not control the sound card)"
  cc panel.c panel.o
fi
# battery: try the power HIDD, fall back to stubs
if ! $TC $FLAGS -DHAVE_POWER_HIDD -c batt.c -o obj/batt.o 2>obj/batt.err; then
  echo "(battery HIDD headers not found - building without battery support)"
  cc batt.c batt.o
fi
[ $fail = 1 ] && { echo "Compile errors above."; exit 1; }
for L in "-lmui -lm" "-lm" "-lmui" ""; do
  if $TC $FLAGS obj/*.o $L -o SanpOSWBmodifier 2>obj/link.err; then echo "OK -> SanpOSWBmodifier (libs: $L)"; exit 0; fi
done
echo "LINK FAILED:"; cat obj/link.err; exit 1

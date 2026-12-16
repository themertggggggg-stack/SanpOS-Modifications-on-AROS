#!/bin/bash
# Copies the Wanderer menu/shell code to this folder so it can be read. Run in WSL.
HERE="$(cd "$(dirname "$0")" && pwd)"
S=$HOME/arosbuilds/AROS/workbench/system/Wanderer
F=$S/wanderer.c.orig; [ -f "$F" ] || F=$S/wanderer.c
{
echo "== file: $F"; grep -n -i "shell" "$F" | head -60
echo; echo "== menu strip region"; grep -n "NM_TITLE\|MEN_WANDERER\|MEN_WINDOW_\|MEN_ICON_OPEN\b" "$F" | head -80
} > "$HERE/wanderer_menu_src.txt" 2>&1
L=$(grep -n "NM_TITLE" "$F" | head -1 | cut -d: -f1)
[ -n "$L" ] && sed -n "$((L-5)),$((L+90))p" "$F" >> "$HERE/wanderer_menu_src.txt"
cp "$F" "$HERE/wanderer.c.pristine"
echo "done -> $HERE/wanderer_menu_src.txt"

#!/bin/bash
# copies the ORIGINAL (unpatched) Decoration sources to the Desktop so they can be read
D=/mnt/c/Users/theme/Desktop/wanderer_decor/src_orig; mkdir -p $D
R=$HOME/arosbuilds/AROS
cd $R && for f in windowdecorclass.c config.h; do git show HEAD:workbench/c/Decoration/$f > $D/$f 2>/dev/null || echo "no $f"; done
git show HEAD:workbench/c/Decoration/windowdecorclass.c | wc -l
ls -la $D

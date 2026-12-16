#!/usr/bin/env python3
# Auto-snapshot: whenever icons are moved in a window, store the positions (desktop and drawers). Apply to ORIGINAL iconwindow.c.
import sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_SNAPSHOT' in s:
    print("already patched"); sys.exit(0)
old = """        DoMethod
          (
            _newIconWin__IconListObj, MUIM_Notify, MUIA_IconList_Clicked, MUIV_EveryTime,
            (IPTR) self, 1, MUIM_IconWindow_Clicked
          );
"""
if s.count(old) != 1:
    print("PATCH FAILED: anchor"); sys.exit(1)
s = s.replace(old, old + """
        /* SANP_SNAPSHOT: remember icon positions automatically after every move */
        DoMethod
          (
            _newIconWin__IconListObj, MUIM_Notify, MUIA_IconList_IconMoved, MUIV_EveryTime,
            (IPTR) self, 2, MUIM_IconWindow_Snapshot, (IPTR) TRUE
          );
""")
open(p, 'w').write(s); print("patched OK")

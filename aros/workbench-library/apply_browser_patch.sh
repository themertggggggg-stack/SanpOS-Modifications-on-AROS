#!/bin/bash
# SanpOS: lets workbench.library open drawers/disks in Directory Surfer when ENV:SanpOS/DefaultBrowser = DirectorySurfer.
# Also saves a list of Wanderer's drawer-opening code to the Desktop. Safe to run twice.
SRC=~/arosbuilds/AROS/workbench/libs/workbench/openworkbenchobjecta.c
OUT=/mnt/c/Users/theme/Desktop
grep -rnE "OpenWorkbenchObject|WBHM_TYPE_OPEN|CreateDrawerWindow|DoubleClick|MUIM_Wanderer_.*Open" ~/arosbuilds/AROS/workbench/system/Wanderer 2>/dev/null | cut -c1-240 | head -80 > "$OUT/wanderer_open2.txt"
python3 - "$SRC" <<'PY'
import sys
p=sys.argv[1]; s=open(p,encoding='utf-8',errors='surrogateescape').read()
if 'SanpOS: default file browser' in s: print("already patched"); sys.exit(0)
anchor="    UnLock(lock);\n\n    if\n    (\n           (wbcm     = CreateWBCM(WBCM_TYPE_RELAY)) != NULL"
if s.count(anchor)!=1: print("!! anchor not found (%d)"%s.count(anchor)); sys.exit(1)
code='''    UnLock(lock);

    /* SanpOS: default file browser - open drawers and disks in Directory Surfer when the user chose it in its settings */
    {
        TEXT sanpvar[24];
        if (GetVar("SanpOS/DefaultBrowser", sanpvar, sizeof(sanpvar), 0) > 0 && sanpvar[0] == 'D')
        {
            BPTR sanptl = Lock("SYS:Tools/DirectorySurfer", ACCESS_READ);
            if (sanptl != BNULL)
            {
                TEXT sanpcmd[700];
                LONG si = 0, sj = 0;
                BPTR sanpin, sanpout;
                UnLock(sanptl);
                {
                    CONST_STRPTR pre = "\\"SYS:Tools/DirectorySurfer\\" \\"";
                    while (pre[si] && sj < 120) sanpcmd[sj++] = pre[si++];
                    for (si = 0; name[si] && sj < 660; si++) sanpcmd[sj++] = name[si];
                    sanpcmd[sj++] = '"'; sanpcmd[sj] = 0;
                }
                sanpin  = Open("NIL:", MODE_OLDFILE);
                sanpout = Open("NIL:", MODE_NEWFILE);
                if (SystemTags(sanpcmd, SYS_Asynch, TRUE, SYS_Input, (IPTR)sanpin, SYS_Output, (IPTR)sanpout,
                               NP_StackSize, 65536, TAG_DONE) != -1)
                    return TRUE;
                if (sanpin)  Close(sanpin);
                if (sanpout) Close(sanpout);
            }
        }
    }

    if
    (
           (wbcm     = CreateWBCM(WBCM_TYPE_RELAY)) != NULL'''
s=s.replace(anchor,code,1)
if '<dos/dostags.h>' not in s:
    i=s.index('#include'); s=s[:i]+'#include <dos/dostags.h>\n'+s[i:]
open(p+'.orig_sanp','w',encoding='utf-8',errors='surrogateescape').write(open(p,encoding='utf-8',errors='surrogateescape').read()) if not __import__('os').path.exists(p+'.orig_sanp') else None
open(p,'w',encoding='utf-8',errors='surrogateescape').write(s)
print("patched",p)
PY
echo "Saved $OUT/wanderer_open2.txt"

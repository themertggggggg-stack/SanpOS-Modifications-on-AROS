#!/bin/bash
# SanpOS: Wanderer hides the "RAM Disk" icon when ENV:SanpOS/ShowRamDisk = 0 (set from Directory Surfer > Settings). Safe to run twice.
SRC=~/arosbuilds/AROS/workbench/system/Wanderer/Classes/iconvolumelist.c
python3 - "$SRC" <<'PY'
import sys,os
p=sys.argv[1]; s=open(p,encoding='utf-8',errors='surrogateescape').read()
if 'SanpOS: hide RAM Disk' in s: print("already patched"); sys.exit(0)
a="                LONG len = AROS_BSTR_strlen(dl->dol_Name);\n\n                D(bug(\"[IconVolumeList] %s: Found volume %b"
if s.count(a)!=1: print("!! anchor not found (%d)"%s.count(a)); sys.exit(1)
new='''                LONG len = AROS_BSTR_strlen(dl->dol_Name);

                /* SanpOS: hide RAM Disk when the user turned it off */
                if (len == 8 && (dosname[0] | 32) == 'r' && (dosname[1] | 32) == 'a' && (dosname[2] | 32) == 'm' && dosname[3] == ' ')
                {
                    TEXT sanpv[8];
                    if (GetVar("SanpOS/ShowRamDisk", sanpv, sizeof(sanpv), 0) > 0 && sanpv[0] == '0')
                        continue;
                }

                D(bug("[IconVolumeList] %s: Found volume %b'''
if not os.path.exists(p+'.orig_sanp'): open(p+'.orig_sanp','w',encoding='utf-8',errors='surrogateescape').write(s)
open(p,'w',encoding='utf-8',errors='surrogateescape').write(s.replace(a,new,1)); print("patched",p)
PY

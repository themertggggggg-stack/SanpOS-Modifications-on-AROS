#!/usr/bin/env python3
"""Adds rounded BOTTOM window corners to Intuition (rom/intuition/intuition_misc.c). Safe to run twice. Usage: apply_corners.py <AROS source dir>"""
import sys, os
root = sys.argv[1]
path = os.path.join(root, "rom/intuition/intuition_misc.c")
src = open(path, newline="").read()
nl = "\r\n" if "\r\n" in src else "\n"
s = src.replace("\r\n", "\n")
if "SanpRoundCorners" in s:
    print("corners patch already in place"); sys.exit(0)
if "SanpRoundBottom" in s:                                    # first version of the patch: go back to the untouched file and patch again
    bak = path + ".precorner"
    if not os.path.exists(bak): print("old patch found but no .precorner backup - restore intuition_misc.c by hand"); sys.exit(1)
    src = open(bak, newline="").read(); nl = "\r\n" if "\r\n" in src else "\n"; s = src.replace("\r\n", "\n")
helper = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "sanp_corners.inc")).read()
a1 = "AROS_UFH3(BOOL, DefaultWindowShapeFunc,"
a2 = "    shape = (struct Region *)DoMethodA(GetPrivScreen(win->WScreen)->WinDecorObj, (Msg)&shapemsg);\n"
if s.count(a1) != 1 or s.count(a2) != 1:
    print("ANCHOR NOT FOUND (DefaultWindowShapeFunc differs from the expected source) - nothing was changed"); sys.exit(1)
s = s.replace(a1, helper + "\n" + a1, 1)
s = s.replace(a2, a2 + "    shape = SanpRoundCorners(win, shape, shapemsg.wdp_Width, shapemsg.wdp_Height, GfxBase);   /* SanpCorners: round the corners of the outline */\n", 1)
if "shape = SanpRoundCorners(win" not in s:
    print("patch failed"); sys.exit(1)
open(path + ".precorner", "w", newline="").write(src) if not os.path.exists(path + ".precorner") else None
open(path, "w", newline="").write(s.replace("\n", nl))
print("OK: window corners added to DefaultWindowShapeFunc (backup: intuition_misc.c.precorner)")

#!/usr/bin/env python3
# SAFE rounded bottom window corners. Pure region maths only: NO file I/O, NO printf/scanf, NO big stack buffers.
# (v1 read System/Config with DOS Open/FGets/sscanf inside the draw hook; Intuition calls that on input.device,
#  which is a plain Task with a small stack -> DOS from a non-Process + stack overflow = "Privilege violation".)
import sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_DECOR' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

HELP = r'''/* SANP_DECOR: cut the two bottom corners out of a window shape (same steps as the top corners). Region ops only. */
static void sanp_round_bottom(struct Region *r, LONG w, LONG h)
{
    static const UBYTE inset[9] = { 9, 6, 4, 3, 2, 2, 1, 1, 1 };
    LONG dy;
    if (!r || w < 40 || h < 40) return;
    for (dy = 0; dy < 9; dy++)
    {
        struct Rectangle rc;
        rc.MinY = rc.MaxY = h - 1 - dy;
        rc.MinX = 0;             rc.MaxX = inset[dy] - 1;  ClearRectRegion(r, &rc);
        rc.MinX = w - inset[dy]; rc.MaxX = w - 1;          ClearRectRegion(r, &rc);
    }
}

'''
rep1("static IPTR windecor_draw_winborder(Class *cl, Object *obj, struct wdpDrawWinBorder *msg)", HELP + "static IPTR windecor_draw_winborder(Class *cl, Object *obj, struct wdpDrawWinBorder *msg)")

rep1("        /* Make a copy of region and return it */\n        return (IPTR)CopyRegion(wd->tbarshape.shape);",
     "        /* Make a copy of region and return it */\n        {\n            struct Region *sanp_r = CopyRegion(wd->tbarshape.shape);\n            sanp_round_bottom(sanp_r, msg->wdp_Width, msg->wdp_Height);\n            return (IPTR)sanp_r;\n        }")

a = s.index("static IPTR windecor_windowshape")
b = s.index("static IPTR windecor_initwindow")
body = s[a:b]
steps = [0, 1, 2, 3, 4, 6, 9]
parts = body.split("rect.MaxY = y2;")
if len(parts) != 8:
    print("PATCH FAILED: BarRounded rects", len(parts) - 1); sys.exit(1)
out = parts[0]
for i, st in enumerate(steps):
    out += "rect.MaxY = y2 - %d;" % st + parts[i + 1]
s = s[:a] + out + s[b:]
open(p, 'w').write(s); print("patched OK (safe)")

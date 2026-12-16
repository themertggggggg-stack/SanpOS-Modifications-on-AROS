#!/usr/bin/env python3
# v4 (3-step small radius experiment) rounded bottom corners. Only OrRectRegion / AndRegionRegion with VALID rectangles; windows < 60x60 are left alone.
# v2 could hand Intuition an inverted rectangle for small windows (MaxY < MinY) and used ClearRectRegion on a copied region.
import sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_DECOR' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

HELP = r'''/* SANP_DECOR: region of the whole window with both bottom corners cut off. NULL if anything fails. */
static struct Region *sanp_body(LONG w, LONG h)
{
    static const UBYTE inset[4] = { 4, 3, 2, 1 };
    struct Region *r;
    struct Rectangle rc;
    LONG dy;
    BOOL ok = TRUE;
    if (w < 60 || h < 60) return NULL;
    if (!(r = NewRegion())) return NULL;
    rc.MinX = 0; rc.MinY = 0; rc.MaxX = w - 1; rc.MaxY = h - 5;
    ok &= OrRectRegion(r, &rc);
    for (dy = 0; dy < 4 && ok; dy++)
    {
        rc.MinX = inset[dy]; rc.MaxX = w - 1 - inset[dy];
        rc.MinY = rc.MaxY = h - 1 - dy;
        ok &= OrRectRegion(r, &rc);
    }
    if (!ok) { DisposeRegion(r); return NULL; }
    return r;
}

'''
rep1("static IPTR windecor_windowshape(Class *cl, Object *obj, struct wdpWindowShape *msg)", HELP + "static IPTR windecor_windowshape(Class *cl, Object *obj, struct wdpWindowShape *msg)")

rep1("        /* Make a copy of region and return it */\n        return (IPTR)CopyRegion(wd->tbarshape.shape);",
"""        /* Make a copy of region and return it */
        {
            struct Region *sanp_r = CopyRegion(wd->tbarshape.shape);   /* SANP_DECOR */
            struct Region *sanp_b = sanp_r ? sanp_body(msg->wdp_Width, msg->wdp_Height) : NULL;
            if (sanp_b)
            {
                struct Region *sanp_c = CopyRegion(sanp_r);
                if (sanp_c && AndRegionRegion(sanp_b, sanp_c)) { DisposeRegion(sanp_r); sanp_r = sanp_c; }
                else if (sanp_c) DisposeRegion(sanp_c);
                DisposeRegion(sanp_b);
            }
            return (IPTR)sanp_r;
        }""")

rep1("    int y2 = msg->wdp_Height-1;\n", "    int y2 = msg->wdp_Height-1;\n    LONG sb = (msg->wdp_Width >= 60 && msg->wdp_Height >= 60) ? 1 : 0;   /* SANP_DECOR */\n")

a = s.index("static IPTR windecor_windowshape")
b = s.index("static IPTR windecor_initwindow")
body = s[a:b]
steps = [5, 5, 0, 1, 2, 3, 4]
parts = body.split("rect.MaxY = y2;")
if len(parts) != 8:
    print("PATCH FAILED: BarRounded rects", len(parts) - 1); sys.exit(1)
out = parts[0]
for i, st in enumerate(steps):
    out += "rect.MaxY = y2 - sb * %d;" % st + parts[i + 1]
s = s[:a] + out + s[b:]
open(p, 'w').write(s); print("patched OK (v4)")

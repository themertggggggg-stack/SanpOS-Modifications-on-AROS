#!/usr/bin/env python3
# List view: draw each row's REAL icon (your SanpOS drawer/file icons), scaled down to 16x16. Apply to iconlist.c.
import sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_LISTICON' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

HELPER = r'''/* SANP_LISTICON: draw the entry's own icon, shrunk to 16x16 (box filter) */
static BOOL sanp_draw_scaled(struct RastPort *rp, struct DiskObject *dob, LONG x, LONG y)
{
    ULONG *argb = NULL;
    struct Rectangle r;
    LONG w, h, ix, iy, sx, sy;
    ULONG buf[16 * 16];
    struct TagItem tags[] = { { ICONCTRLA_GetARGBImageData1, (IPTR)&argb }, { TAG_DONE, 0 } };

    if (!dob) return FALSE;
    IconControlA(dob, tags);
    if (!argb) return FALSE;
    GetIconRectangleA(NULL, dob, NULL, &r, __iconList_DrawIconStateTags);
    w = r.MaxX - r.MinX + 1;
    h = r.MaxY - r.MinY + 1;
    if (w <= 0 || h <= 0 || w > 512 || h > 512) return FALSE;

    for (iy = 0; iy < 16; iy++)
    {
        LONG y0 = (iy * h) / 16, y1 = ((iy + 1) * h) / 16;
        if (y1 <= y0) y1 = y0 + 1;
        for (ix = 0; ix < 16; ix++)
        {
            LONG x0 = (ix * w) / 16, x1 = ((ix + 1) * w) / 16;
            ULONG sa = 0, sr = 0, sg = 0, sb = 0, n = 0;
            if (x1 <= x0) x1 = x0 + 1;
            for (sy = y0; sy < y1 && sy < h; sy++)
                for (sx = x0; sx < x1 && sx < w; sx++)
                {
                    ULONG px = argb[sy * w + sx], a = px >> 24;
                    sa += a;
                    sr += ((px >> 16) & 0xff) * a;
                    sg += ((px >> 8) & 0xff) * a;
                    sb += (px & 0xff) * a;
                    n++;
                }
            if (n == 0 || sa == 0) { buf[iy * 16 + ix] = 0; continue; }
            buf[iy * 16 + ix] = ((sa / n) << 24) | ((sr / sa) << 16) | ((sg / sa) << 8) | (sb / sa);
        }
    }
    WritePixelArrayAlpha(buf, 0, 0, 16 * sizeof(ULONG), rp, x, y, 16, 16, 0xffffffff);
    return TRUE;
}

'''
rep1("static void RenderEntryField(Object *obj, struct IconList_DATA *data,", HELPER + "static void RenderEntryField(Object *obj, struct IconList_DATA *data,")
rep1("""    if (text == renderflag)
    {
        if (entry->ie_IconListEntry.type == ST_USERDIR)""", """    if (text == renderflag)
    {
        if (sanp_draw_scaled(rp, entry->ie_DiskObj, rect->MinX + 1, rect->MinY + 1))
        {
            /* drawn with the entry's own icon */
        }
        else if (entry->ie_IconListEntry.type == ST_USERDIR)""")
open(p, 'w').write(s); print("patched OK")

/* SanpCorners: rounds window corners in the window outline (shape) Intuition asks the decoration for.
 * If the decoration gave an outline (its top corners are already round) only the two BOTTOM corners are trimmed; if it gave none (square theme),
 * a plain outline is made here and all four corners are trimmed.  Only NewRectRegion + ClearRectRegion with valid rectangles: no DOS, no files,
 * a few bytes of stack.  Out of memory: no outline (square window) or one square corner - the region stays valid either way. */
static const char SanpCornersStamp[] __attribute__((used)) = "SanpCornersStamp:2";
static struct Region *SanpRoundCorners(struct Window *win, struct Region *shape, LONG w, LONG h, struct GfxBase *GfxBase)
{
    static const UBYTE rows[6] = { 1, 1, 1, 1, 2, 3 };      /* rows with the same cut ...                       */
    static const UBYTE cut[6]  = { 9, 6, 4, 3, 2, 1 };      /* ... and how many pixels are cut (9,6,4,3,2,2,1,1,1) */
    LONG minx, maxx, miny, maxy, row, k, side;
    struct Rectangle r;
    BOOL top = FALSE;

    if (!win || !win->WScreen) return shape;
    if (win->Flags & WFLG_BACKDROP) return shape;
    if (!shape)
    {
        if (w < 60 || h < 40 || w >= win->WScreen->Width) return shape;
        shape = NewRectRegion(0, 0, w - 1, h - 1);
        if (!shape) return NULL;
        top = TRUE;
    }
    minx = shape->bounds.MinX; maxx = shape->bounds.MaxX; miny = shape->bounds.MinY; maxy = shape->bounds.MaxY;
    if (maxx - minx + 1 < 60 || maxy - miny + 1 < 40) return shape;           /* tiny windows keep square corners */
    if (maxx - minx + 1 >= win->WScreen->Width) return shape;                 /* maximised windows keep square corners */
    for (side = 0; side < 2; side++)                                          /* 0 = bottom, 1 = top (only when we made the outline) */
    {
        if (side == 1 && !top) break;
        row = 0;
        for (k = 0; k < 6; k++)
        {
            if (side == 0) { r.MinY = maxy - row - rows[k] + 1; r.MaxY = maxy - row; }
            else           { r.MinY = miny + row; r.MaxY = miny + row + rows[k] - 1; }
            r.MinX = minx; r.MaxX = minx + cut[k] - 1;
            ClearRectRegion(shape, &r);
            r.MinX = maxx - cut[k] + 1; r.MaxX = maxx;
            ClearRectRegion(shape, &r);
            row += rows[k];
        }
    }
    return shape;
}

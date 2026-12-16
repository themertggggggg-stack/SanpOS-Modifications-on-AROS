/* mock of the few AROS types/functions the helper touches, to test the exact helper source */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define TRUE 1
#define FALSE 0
typedef long LONG; typedef unsigned char UBYTE; typedef int BOOL;
struct Rectangle { LONG MinX, MinY, MaxX, MaxY; };
struct Screen { LONG Width; }; struct Window { struct Screen *WScreen; unsigned long Flags; }; struct GfxBase { int x; };
#define WFLG_BACKDROP 0x100
static unsigned char mask[300 * 200]; static int MW = 300;
struct Region { struct Rectangle bounds; };
static int allocfail;
static struct Region g_r;
static struct Region *NewRectRegion(LONG a, LONG b, LONG c, LONG d) { LONG x, y; if (allocfail) return NULL; g_r.bounds.MinX = a; g_r.bounds.MinY = b; g_r.bounds.MaxX = c; g_r.bounds.MaxY = d; memset(mask, 0, sizeof mask); for (y = b; y <= d; y++) for (x = a; x <= c; x++) mask[y * MW + x] = 1; return &g_r; }
static int clears;
static BOOL ClearRectRegion(struct Region *R, struct Rectangle *r)
{ LONG x, y; clears++;
  if (r->MinX > r->MaxX || r->MinY > r->MaxY) { puts("INVALID RECT"); exit(1); }
  if (r->MinX < R->bounds.MinX || r->MaxX > R->bounds.MaxX || r->MinY < R->bounds.MinY || r->MaxY > R->bounds.MaxY) { puts("RECT OUTSIDE BOUNDS"); exit(1); }
  for (y = r->MinY; y <= r->MaxY; y++) for (x = r->MinX; x <= r->MaxX; x++) mask[y * MW + x] = 0; return 1; }
#include "sanp_corners.inc"
static int run(int w, int h, int sw, unsigned long flags, int mode)   /* mode 0: nothing expected, 1: decorator shape (bottom only), 2: no shape given (all four) */
{
    struct Screen s = { sw }; struct Window win = { &s, flags }; struct Region R, *out; struct GfxBase gb; int x, y, cut = 0, bad = 0, expect = mode == 1 ? 58 : mode == 2 ? 116 : 0;
    memset(mask, 0, sizeof mask); R.bounds.MinX = 0; R.bounds.MinY = 0; R.bounds.MaxX = w - 1; R.bounds.MaxY = h - 1; clears = 0;
    if (mode != 2) for (y = 0; y < h; y++) for (x = 0; x < w; x++) mask[y * MW + x] = 1;
    out = SanpRoundCorners(&win, mode == 2 ? NULL : &R, w, h, &gb);
    if (mode == 0 && mode != 2) { if (!out && !(mode == 2)) { } }
    if (mode == 2 || expect == 0) { if (expect == 0 && out != (mode == 2 ? NULL : &R) && out) bad++; }
    if (expect) { if (!out) { bad++; } else for (y = 0; y < h; y++) for (x = 0; x < w; x++) { if (!mask[y * MW + x]) { cut++; if (mask[y * MW + (w - 1 - x)]) bad++; if (mask[(h - 1 - y) * MW + x] && mode == 2) bad++; if (y > 9 && y < h - 9) bad++; if (mode == 1 && y < h - 9) bad++; } } }
    else for (y = 0; y < h; y++) for (x = 0; x < w; x++) if (mode == 1 && !mask[y * MW + x]) cut++;
    if (cut != expect) bad++;
    printf("%dx%d screen %d flags %lx mode %d: cut %d (want %d), %d clears, bad %d\n", w, h, sw, flags, mode, cut, expect, clears, bad);
    if (expect == 116) { for (y = 0; y < 10; y++) { for (x = 0; x < 12; x++) putchar(mask[y * MW + x] ? '#' : '.'); putchar('\n'); } }
    return bad;
}
int main(void)
{
    int bad = 0;
    bad += run(200, 120, 1024, 0, 1);
    bad += run(200, 120, 1024, 0, 2);
    bad += run(60, 40, 1024, 0, 2);
    bad += run(59, 100, 1024, 0, 0);
    bad += run(200, 39, 1024, 0, 0);
    bad += run(300, 100, 300, 0, 0);
    bad += run(200, 100, 1024, WFLG_BACKDROP, 0);
    allocfail = 1; { struct Screen s = { 1024 }; struct Window win = { &s, 0 }; struct GfxBase g; if (SanpRoundCorners(&win, NULL, 200, 100, &g) != NULL) bad++; } allocfail = 0;
    { struct GfxBase g; struct Window w = { NULL, 0 }; struct Region R = { {0,0,199,99} }; if (SanpRoundCorners(NULL, &R, 200, 100, &g) != &R) bad++; if (SanpRoundCorners(&w, &R, 200, 100, &g) != &R) bad++; if (SanpRoundCorners(&w, NULL, 200, 100, &g) != NULL) bad++; }
    puts(bad ? "FAILED" : "ALL OK"); return bad;
}

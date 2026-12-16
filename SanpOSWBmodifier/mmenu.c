/*
 * mmenu.c - the SanpOS glass menu: the same look as the Workbench and Directory Surfer right-click menus
 * (blurred copy of what is behind, a barely-there veil, soft shadow, hairline edge; light or dark from SanpOS/mode).
 *
 * One borderless window.  The desktop behind it is captured, the card (rounded corners, soft shadow, no border) is
 * composed on top in an RGB buffer and blitted in one go; the text is drawn afterwards with the normal font routines.
 * On screens below 15 bits it falls back to flat rectangles.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/rpattr.h>
#include <libraries/gadtools.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "mmenu.h"
#include "os_font.h"      /* Open Sans Bold 24 px, the same glyphs as the Directory Surfer menu */

struct Library *MM_DiskfontBase = NULL;
#define DiskfontBase MM_DiskfontBase
#include <proto/diskfont.h>

#define SM 22            /* shadow margin around the card */
#define RAD 21           /* corner radius (same as the Workbench and Directory Surfer menus) */
#define PADX 20          /* text indent */

/* colours: set by LoadLook() from SanpOS/mode (dark text on light glass, light text on dark glass) */
static UBYTE cBg[3] = { 255, 255, 255 }, cHi[3] = { 0, 0, 0 }, cLn[3] = { 0, 0, 0 };
static UBYTE cTx[3] = { 26, 26, 26 }, cOff[3] = { 160, 160, 168 };
static float hiA = 0.10f, lnA = 0.13f, edgeA = 0.55f, tintA = 0.10f;
static BOOL darkMode = FALSE;
static void ApplyLook(BOOL dark)      /* dark = the glass is dark -> light text; otherwise dark text */
{
    int k;
    darkMode = dark;
    for (k = 0; k < 3; k++) { cHi[k] = cLn[k] = darkMode ? 255 : 0; cBg[k] = darkMode ? 40 : 255; }
    cTx[0] = darkMode ? 244 : 26; cTx[1] = darkMode ? 244 : 26; cTx[2] = darkMode ? 247 : 26;
    cOff[0] = darkMode ? 128 : 160; cOff[1] = darkMode ? 128 : 160; cOff[2] = darkMode ? 138 : 168;
    hiA = darkMode ? 0.16f : 0.10f; lnA = darkMode ? 0.16f : 0.13f; edgeA = darkMode ? 0.20f : 0.55f; tintA = 0.10f;
}
static void LoadLook(void)           /* first guess from SanpOS/mode; refined from the real background in MMenu_Run */
{
    char mode[16];
    ApplyLook(GetVar((CONST_STRPTR)"SanpOS/mode", (STRPTR)mode, sizeof mode, GVF_GLOBAL_ONLY) > 0 && (mode[0] == 'd' || mode[0] == 'D'));
}
static void mm_blur(UBYTE *b, int w, int h, int r)               /* one separable box-blur pass */
{
    int x, y, k, n = 2 * r + 1; UBYTE *t = (UBYTE *)AllocVec((ULONG)(w > h ? w : h) * 3, MEMF_ANY);
    if (!t) return;
    for (y = 0; y < h; y++)
    {
        UBYTE *row = b + (size_t)y * w * 3;
        for (k = 0; k < 3; k++)
        {
            long sum = 0; for (x = -r; x <= r; x++) sum += row[(x < 0 ? 0 : (x >= w ? w - 1 : x)) * 3 + k];
            for (x = 0; x < w; x++)
            {
                t[x * 3 + k] = (UBYTE)(sum / n);
                sum += row[((x + r + 1) >= w ? w - 1 : x + r + 1) * 3 + k] - row[((x - r) < 0 ? 0 : x - r) * 3 + k];
            }
        }
        memcpy(row, t, (size_t)w * 3);
    }
    for (x = 0; x < w; x++)
    {
        for (k = 0; k < 3; k++)
        {
            long sum = 0; for (y = -r; y <= r; y++) sum += b[((size_t)(y < 0 ? 0 : (y >= h ? h - 1 : y)) * w + x) * 3 + k];
            for (y = 0; y < h; y++)
            {
                t[y * 3 + k] = (UBYTE)(sum / n);
                sum += b[((size_t)((y + r + 1) >= h ? h - 1 : y + r + 1) * w + x) * 3 + k] - b[((size_t)((y - r) < 0 ? 0 : y - r) * w + x) * 3 + k];
            }
        }
        for (y = 0; y < h; y++) memcpy(b + ((size_t)y * w + x) * 3, t + y * 3, 3);
    }
    FreeVec(t);
}

static int os_idx(int c) { if (c >= 32 && c <= 126) return c - 32; if (c >= 160 && c <= 255) return 95 + (c - 160); return 31; }
static LONG OsW(const char *s) { long w16 = 0; for (; *s; s++) w16 += os_g[os_idx((unsigned char)*s)].adv16; return (LONG)((w16 + 8) >> 4); }
static void OsDraw(UBYTE *buf, LONG W, LONG H, LONG x, LONG top, const char *s, const UBYTE *c)
{
    long pen16 = 0;
    for (; *s; s++)
    {
        const OsGlyph *g = &os_g[os_idx((unsigned char)*s)];
        LONG gx = x + ((pen16 + 8) >> 4) + g->bx, gy = top + OS_ASC + g->by, xx, yy;
        const unsigned char *b = os_bits + g->off;
        for (yy = 0; yy < g->h; yy++)
            for (xx = 0; xx < g->w; xx++)
            {
                int v = b[yy * g->w + xx]; UBYTE *p; int k;
                LONG px = gx + xx, py = gy + yy;
                if (!v || px < 0 || py < 0 || px >= W || py >= H) continue;
                p = buf + ((size_t)py * W + px) * 3;
                for (k = 0; k < 3; k++) p[k] = (UBYTE)(p[k] + (c[k] - p[k]) * v / 255);
            }
        pen16 += g->adv16;
    }
}

static float sdf(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - r;
}
static float cl01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

static void put(UBYTE *buf, LONG w, LONG h, LONG x, LONG y, const UBYTE *c, float a)
{
    UBYTE *p; int k;
    if (a <= 0 || x < 0 || y < 0 || x >= w || y >= h) return;
    p = buf + ((size_t)y * w + x) * 3;
    for (k = 0; k < 3; k++) p[k] = (UBYTE)(p[k] + (c[k] - p[k]) * a + 0.5f);
}

static void rrect(UBYTE *buf, LONG w, LONG h, float x0, float y0, float rw, float rh, float r, const UBYTE *c, float alpha)
{
    LONG xx, yy;
    float cx = x0 + rw / 2, cy = y0 + rh / 2;
    for (yy = (LONG)y0 - 1; yy < (LONG)(y0 + rh) + 2; yy++)
        for (xx = (LONG)x0 - 1; xx < (LONG)(x0 + rw) + 2; xx++)
            put(buf, w, h, xx, yy, c, alpha * cl01(0.5f - sdf(xx + 0.5f, yy + 0.5f, cx, cy, rw / 2, rh / 2, r)));
}

static void disc(UBYTE *buf, LONG w, LONG h, float cx, float cy, float r, const UBYTE *c)
{
    LONG xx, yy;
    for (yy = (LONG)(cy - r) - 1; yy <= (LONG)(cy + r) + 1; yy++)
        for (xx = (LONG)(cx - r) - 1; xx <= (LONG)(cx + r) + 1; xx++)
        {
            float d = sqrtf((xx + 0.5f - cx) * (xx + 0.5f - cx) + (yy + 0.5f - cy) * (yy + 0.5f - cy)) - r;
            put(buf, w, h, xx, yy, c, cl01(0.5f - d));
        }
}

static void seg(UBYTE *buf, LONG w, LONG h, float ax, float ay, float bx, float by, float th, const UBYTE *c)
{
    LONG xx, yy, x0 = (LONG)(ax < bx ? ax : bx) - 3, x1 = (LONG)(ax > bx ? ax : bx) + 3, y0 = (LONG)(ay < by ? ay : by) - 3, y1 = (LONG)(ay > by ? ay : by) + 3;
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    for (yy = y0; yy <= y1; yy++)
        for (xx = x0; xx <= x1; xx++)
        {
            float px = xx + 0.5f - ax, py = yy + 0.5f - ay, t = l2 > 0 ? (px * dx + py * dy) / l2 : 0, d;
            t = cl01(t);
            d = sqrtf((px - t * dx) * (px - t * dx) + (py - t * dy) * (py - t * dy)) - th / 2;
            put(buf, w, h, xx, yy, c, cl01(0.5f - d));
        }
}

static LONG Pen(struct ColorMap *cm, const UBYTE *c)
{
    return ObtainBestPen(cm, c[0] * 0x01010101UL, c[1] * 0x01010101UL, c[2] * 0x01010101UL, OBP_Precision, PRECISION_EXACT, TAG_DONE);
}

/* text drawn as an alpha mask, scaled by f (so the menu text is big even with a small bitmap font) */
struct Mask { UBYTE *a; LONG w, h; };

static BOOL MakeMask(struct Screen *scr, struct TextFont *font, const char *txt, float f, struct Mask *m)
{
    LONG len = (LONG)strlen(txt), sw, sh, dw, dh, x, y;
    struct RastPort r;
    struct BitMap *bm;
    UBYTE *rgb;
    InitRastPort(&r);
    SetFont(&r, font);
    sw = TextLength(&r, (STRPTR)txt, len) + 4; sh = font->tf_YSize + 4;
    m->a = NULL; m->w = m->h = 0;
    if (len <= 0) return TRUE;
    bm = AllocBitMap((ULONG)sw, (ULONG)sh, 24, BMF_MINPLANES, scr->RastPort.BitMap);
    rgb = (UBYTE *)AllocVec((ULONG)(sw * sh * 3), MEMF_ANY);
    if (!bm || !rgb) { if (bm) FreeBitMap(bm); FreeVec(rgb); return FALSE; }
    r.BitMap = bm;
    SetRPAttrs(&r, RPTAG_PenMode, FALSE, RPTAG_FgColor, 0x000000, TAG_DONE);
    RectFill(&r, 0, 0, sw - 1, sh - 1);
    SetRPAttrs(&r, RPTAG_PenMode, FALSE, RPTAG_FgColor, 0xFFFFFF, TAG_DONE);
    SetDrMd(&r, JAM1);
    Move(&r, 2, 2 + font->tf_Baseline);
    Text(&r, (STRPTR)txt, len);
    WaitBlit();
    ReadPixelArray(rgb, 0, 0, (ULONG)(sw * 3), &r, 0, 0, (ULONG)sw, (ULONG)sh, RECTFMT_RGB);
    FreeBitMap(bm);
    dw = (LONG)(sw * f + 0.5f); dh = (LONG)(sh * f + 0.5f);
    m->a = (UBYTE *)AllocVec((ULONG)(dw * dh), MEMF_CLEAR);
    if (!m->a) { FreeVec(rgb); return FALSE; }
    m->w = dw; m->h = dh;
    for (y = 0; y < dh; y++)
        for (x = 0; x < dw; x++)
        {
            float fx = (x + 0.5f) / f - 0.5f, fy = (y + 0.5f) / f - 0.5f, tx, ty, v;
            LONG ix = (LONG)floorf(fx), iy = (LONG)floorf(fy), k;
            tx = fx - ix; ty = fy - iy; v = 0;
            for (k = 0; k < 4; k++)
            {
                LONG px = ix + (k & 1), py = iy + (k >> 1);
                float wt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                if (px < 0) px = 0; if (py < 0) py = 0; if (px >= sw) px = sw - 1; if (py >= sh) py = sh - 1;
                v += wt * rgb[((size_t)py * sw + px) * 3 + 1];
            }
            m->a[(size_t)y * dw + x] = (UBYTE)(v > 255 ? 255 : v);
        }
    FreeVec(rgb);
    return TRUE;
}

static void PutMask(UBYTE *buf, LONG w, LONG h, LONG x0, LONG y0, const struct Mask *m, const UBYTE *c)
{
    LONG x, y;
    if (!m->a) return;
    for (y = 0; y < m->h; y++)
        for (x = 0; x < m->w; x++)
        {
            int a = m->a[(size_t)y * m->w + x];
            if (a) put(buf, w, h, x0 + x, y0 + y, c, a / 255.0f);
        }
}

int MMenu_Run(struct Screen *scr, LONG x, LONG y, struct MMItem *it, int n, int *slider, void (*onSlide)(int, int))
{
    struct TextFont *font = NULL, *own = NULL;
    struct RastPort tmp;
    struct Window *w = NULL;
    struct RastPort *rp;
    struct ColorMap *cm = scr->ViewPort.ColorMap;
    LONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    LONG rowH, sepH = 11, hdrH, CW, CH, WW, WH, wx, wy, i, cy, tw, maxw = 0, fh, base, sw = scr->Width, shh = scr->Height;
    LONG *ry = NULL;                                  /* top of every row inside the card */
    LONG sx0 = 0, sx1 = 0;                            /* slider track (card coordinates) */
    UBYTE *desk = NULL, *comp = NULL, *buf = NULL;
    LONG pTx = -1, pOff = -1, pBg = -1, pHi = -1, pLn = -1;
    int result = 0, hover = -1, key = -1, dragging = 0, firstDraw = 1;
    float ts = 1.0f;                                  /* text scale (used when only a small font exists) */
    BOOL done = FALSE, truecol = (depth >= 15);
    struct TextAttr ta;
    ULONG t0, t1;

    if (n <= 0) return 0;
    LoadLook();
    ry = (LONG *)AllocVec(sizeof(LONG) * (ULONG)(n + 1), MEMF_CLEAR);
    if (!ry) return 0;

    /* font: a bigger one when the disk font is there, the screen font otherwise */
    MM_DiskfontBase = truecol ? NULL : OpenLibrary("diskfont.library", 0);   /* truecolour: the embedded Open Sans Bold is used */
    if (MM_DiskfontBase)
    {
        static const char *names[] = { "arial.font", "DejaVu Sans.font", "helvetica.font", "verdana.font", NULL };
        static const UWORD sizes[] = { 24, 22, 20 };
        int a, b;
        for (a = 0; names[a] && !own; a++)
            for (b = 0; b < 3 && !own; b++)
            {
                ta.ta_Name = (STRPTR)names[a]; ta.ta_YSize = sizes[b]; ta.ta_Style = 0; ta.ta_Flags = 0;
                own = OpenDiskFont(&ta);
                if (own && own->tf_YSize < 17) { CloseFont(own); own = NULL; }
            }
    }
    font = own ? own : scr->RastPort.Font;
    InitRastPort(&tmp);
    SetFont(&tmp, font);
    if (!own && truecol && font->tf_YSize < 18) ts = 24.0f / (float)font->tf_YSize;   /* only a small font: draw it scaled up */
    fh = (LONG)(font->tf_YSize * ts + 0.5f); base = (LONG)(font->tf_Baseline * ts + 0.5f);
    if (truecol) { fh = OS_HEIGHT; base = OS_ASC; ts = 1.0f; }
    rowH = fh + 2; if (rowH < 36) rowH = 36;      /* compact rows, like the Workbench menu */
    hdrH = rowH - 4;

    /* size */
    for (i = 0; i < n; i++)
    {
        if (it[i].flags & MMF_SEP) continue;
        tw = truecol ? OsW(it[i].label) : (LONG)(TextLength(&tmp, (STRPTR)it[i].label, (LONG)strlen(it[i].label)) * ts + 0.5f);
        if (it[i].flags & MMF_SLIDER) tw += 170;
        if (tw > maxw) maxw = tw;
    }
    CW = maxw + PADX * 2 + 30;                        /* 30: room for the check mark */
    if (CW < 260) CW = 260;
    CH = 8;
    for (i = 0; i < n; i++)
    {
        ry[i] = CH;
        CH += (it[i].flags & MMF_SEP) ? sepH : ((it[i].flags & MMF_HDR) ? hdrH : rowH);
    }
    CH += 8;
    WW = CW + 2 * SM; WH = CH + 2 * SM;

    /* where: the card's corner is at (x,y); open upward / leftward if there is no room */
    wx = x - SM; wy = y - SM;
    if (y + CH > shh - 4) wy = y - CH - SM;
    if (x + CW > sw - 4) wx = x - CW - SM;
    if (wx < 0) wx = 0;
    if (wy < 0) wy = 0;
    if (wx + WW > sw) wx = sw - WW;
    if (wy + WH > shh) wy = shh - WH;
    if (wx < 0) wx = 0;
    if (wy < 0) wy = 0;
    if (WW > sw) WW = sw;
    if (WH > shh) WH = shh;

    if (truecol)
    {
        desk = (UBYTE *)AllocVec((ULONG)(WW * WH * 3), MEMF_ANY);
        comp = (UBYTE *)AllocVec((ULONG)(WW * WH * 3), MEMF_ANY);
        buf  = (UBYTE *)AllocVec((ULONG)(WW * WH * 3), MEMF_ANY);
        if (!desk || !comp || !buf) truecol = FALSE;
    }
    if (truecol)
    {
        float cx = SM + CW / 2.0f, cyy = SM + CH / 2.0f;
        LONG xx, yy;
        ReadPixelArray(desk, 0, 0, WW * 3, &scr->RastPort, wx, wy, WW, WH, RECTFMT_RGB);
        CopyMem(desk, comp, (ULONG)(WW * WH * 3));
        /* glass card: blurred copy of what is behind + a barely-there veil + soft shadow + hairline edge (as the Workbench menu) */
        {   UBYTE *bl = (UBYTE *)AllocVec((ULONG)(WW * WH * 3), MEMF_ANY);
            int pass;
            if (bl) { CopyMem(desk, bl, (ULONG)(WW * WH * 3)); for (pass = 0; pass < 3; pass++) mm_blur(bl, (int)WW, (int)WH, 5); }
            {   /* text colour follows what is really behind the card: dark glass -> light text, light glass -> dark text */
                const UBYTE *sp = bl ? bl : desk; long sum = 0, cnt = 0; LONG ax, ay;
                for (ay = SM; ay < SM + CH && ay < WH; ay += 3)
                    for (ax = SM; ax < SM + CW && ax < WW; ax += 3)
                    { const UBYTE *q = sp + ((size_t)ay * WW + ax) * 3; sum += (q[0] * 54 + q[1] * 183 + q[2] * 19) >> 8; cnt++; }
                if (cnt) ApplyLook((sum / cnt) < 128);
            }
            for (yy = 0; yy < WH; yy++)
                for (xx = 0; xx < WW; xx++)
                {
                    static const UBYTE black[3] = { 0, 0, 0 }, white[3] = { 255, 255, 255 };
                    float fx = xx + 0.5f, fy = yy + 0.5f, ds = sdf(fx, fy - 4.0f, cx, cyy, CW / 2.0f, CH / 2.0f, (float)RAD), d = sdf(fx, fy, cx, cyy, CW / 2.0f, CH / 2.0f, (float)RAD), bd;
                    if (ds > 0.0f && ds < (float)SM) { float t = 1.0f - ds / (float)SM; put(comp, WW, WH, xx, yy, black, 0.22f * t * t); }
                    if (d < 0.5f)
                    {
                        const UBYTE *p = bl ? bl + ((size_t)yy * WW + xx) * 3 : desk + ((size_t)yy * WW + xx) * 3; UBYTE v[3]; int k;
                        for (k = 0; k < 3; k++) v[k] = (UBYTE)(p[k] + (cBg[k] - p[k]) * tintA);
                        put(comp, WW, WH, xx, yy, v, d < -0.5f ? 1.0f : 0.5f - d);
                    }
                    bd = 1.0f - fabsf(d + 0.5f);
                    if (bd > 0.0f) put(comp, WW, WH, xx, yy, white, edgeA * bd);
                }
            FreeVec(bl);
        }
        /* separators */
        for (i = 0; i < n; i++)
            if (it[i].flags & MMF_SEP)
            {
                LONG ly = SM + ry[i] + sepH / 2;
                for (xx = SM + 16; xx < SM + CW - 16; xx++) put(comp, WW, WH, xx, ly, cLn, lnA);
            }
    }
    else
    {
        pBg = Pen(cm, cBg); pHi = Pen(cm, cHi); pLn = Pen(cm, cLn);
    }
    pTx = Pen(cm, cTx); pOff = Pen(cm, cOff);

    w = OpenWindowTags(NULL, WA_Left, wx, WA_Top, wy, WA_Width, WW, WA_Height, WH, WA_Borderless, TRUE, WA_Activate, TRUE,
        WA_RMBTrap, TRUE, WA_CustomScreen, (IPTR)scr, WA_ReportMouse, TRUE, WA_BackFill, LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW | IDCMP_RAWKEY, TAG_DONE);
    if (!w) goto out;
    rp = w->RPort;
    SetFont(rp, font);
    SetDrMd(rp, JAM1);
    CurrentTime(&t0, &t1);
    if (slider && onSlide) { for (i = 0; i < n; i++) if (it[i].flags & MMF_SLIDER) { sx1 = CW - PADX; sx0 = PADX + 14 + (maxw - 170) + 4; break; } }

    for (;;)
    {
        struct IntuiMessage *m;
        int cur = (hover >= 0) ? hover : key;

        /* draw */
        if (truecol)
        {
            CopyMem(comp, buf, (ULONG)(WW * WH * 3));
            if (cur >= 0 && !(it[cur].flags & (MMF_SEP | MMF_OFF | MMF_HDR | MMF_SLIDER)))
                rrect(buf, WW, WH, (float)(SM + 8), (float)(SM + ry[cur]), (float)(CW - 16), (float)rowH, 14.0f, cHi, hiA);
            for (i = 0; i < n; i++)
            {
                LONG ty = SM + ry[i];
                if ((it[i].flags & MMF_CHECK) && !(it[i].flags & MMF_SEP))
                {
                    float kx = SM + 17.0f, ky = ty + rowH / 2.0f;
                    seg(buf, WW, WH, kx - 5, ky, kx - 1.5f, ky + 4, 2.2f, cTx);
                    seg(buf, WW, WH, kx - 1.5f, ky + 4, kx + 6, ky - 5, 2.2f, cTx);
                }
                if ((it[i].flags & MMF_SLIDER) && slider)
                {
                    float tx0 = (float)(SM + sx0), tx1 = (float)(SM + sx1), mid = ty + rowH / 2.0f, kx = tx0 + (tx1 - tx0) * (*slider) / 100.0f;
                    rrect(buf, WW, WH, tx0, mid - 2.5f, tx1 - tx0, 5.0f, 2.5f, cLn, lnA * 2.0f);
                    rrect(buf, WW, WH, tx0, mid - 2.5f, kx - tx0, 5.0f, 2.5f, cTx, 1.0f);
                    disc(buf, WW, WH, kx, mid, 8.0f, cTx);
                }
            }
            for (i = 0; i < n; i++)
                if (!(it[i].flags & MMF_SEP))
                {
                    LONG rh = (it[i].flags & MMF_HDR) ? hdrH : rowH;
                    OsDraw(buf, WW, WH, SM + PADX + 14, SM + ry[i] + (rh - OS_HEIGHT) / 2, it[i].label, (it[i].flags & (MMF_OFF | MMF_HDR)) ? cOff : cTx);
                }
            WritePixelArray(buf, 0, 0, WW * 3, rp, 0, 0, WW, WH, RECTFMT_RGB);
        }
        else
        {
            SetAPen(rp, pBg); RectFill(rp, 0, 0, WW - 1, WH - 1);
            for (i = 0; i < n; i++)
            {
                LONG ty = ry[i];
                if (it[i].flags & MMF_SEP) { SetAPen(rp, pLn); RectFill(rp, 14, ty + sepH / 2, WW - 15, ty + sepH / 2); }
                else if (i == cur && !(it[i].flags & (MMF_OFF | MMF_HDR | MMF_SLIDER))) { SetAPen(rp, pHi); RectFill(rp, 6, ty, WW - 7, ty + rowH - 1); }
                if ((it[i].flags & MMF_CHECK) && !(it[i].flags & MMF_SEP)) { SetAPen(rp, pTx); RectFill(rp, 10, ty + rowH / 2 - 2, 15, ty + rowH / 2 + 2); }
                if ((it[i].flags & MMF_SLIDER) && slider)
                {
                    LONG mid = ty + rowH / 2, kx = sx0 + (sx1 - sx0) * (*slider) / 100;
                    SetAPen(rp, pLn); RectFill(rp, sx0, mid - 2, sx1, mid + 2);
                    SetAPen(rp, pTx); RectFill(rp, sx0, mid - 2, kx, mid + 2); RectFill(rp, kx - 4, mid - 7, kx + 4, mid + 7);
                }
            }
        }
        {   LONG ox = truecol ? SM : 0, oy = truecol ? SM : 0;
            for (i = 0; i < n; i++)
            {
                if ((it[i].flags & MMF_SEP) || truecol) continue;
                SetAPen(rp, (it[i].flags & (MMF_OFF | MMF_HDR)) ? pOff : pTx);
                Move(rp, ox + PADX + 14, oy + ry[i] + (((it[i].flags & MMF_HDR) ? hdrH : rowH) - fh) / 2 + base);
                Text(rp, (STRPTR)it[i].label, (LONG)strlen(it[i].label));
            }
        }
        firstDraw = 0;

        WaitPort(w->UserPort);
        while ((m = (struct IntuiMessage *)GetMsg(w->UserPort)))
        {
            ULONG cl = m->Class; UWORD code = m->Code; WORD mx = m->MouseX, my = m->MouseY;
            int idx = -1;
            ReplyMsg((struct Message *)m);
            {   LONG ox = truecol ? SM : 0, oy = truecol ? SM : 0, cxm = mx - ox, cym = my - oy;
                for (i = 0; i < n; i++)
                {
                    LONG hh = (it[i].flags & MMF_SEP) ? sepH : ((it[i].flags & MMF_HDR) ? hdrH : rowH);
                    if (!(it[i].flags & (MMF_SEP | MMF_HDR)) && cym >= ry[i] && cym < ry[i] + hh && cxm >= 0 && cxm < CW) idx = i;
                }
                if (cl == IDCMP_MOUSEMOVE)
                {
                    if (dragging && slider)
                    {
                        int v = (int)((cxm - sx0) * 100 / (sx1 - sx0));
                        v = v < 0 ? 0 : (v > 100 ? 100 : v);
                        *slider = v; if (onSlide) onSlide(v, 0);
                    }
                    else { hover = idx; key = -1; }
                }
                else if (cl == IDCMP_INACTIVEWINDOW) done = TRUE;
                else if (cl == IDCMP_RAWKEY)
                {
                    if (code == 0x45) done = TRUE;                                              /* Esc */
                    else if (code == 0x4C || code == 0x4D)                                       /* up / down */
                    {
                        int dir = (code == 0x4D) ? 1 : -1, k = (hover >= 0 ? hover : key), tries;
                        for (tries = 0; tries < n; tries++)
                        {
                            k = (k < 0) ? (dir > 0 ? 0 : n - 1) : (k + dir + n) % n;
                            if (!(it[k].flags & (MMF_SEP | MMF_OFF | MMF_HDR | MMF_SLIDER))) break;
                        }
                        key = k; hover = -1;
                    }
                    else if (code == 0x44 || code == 0x43)                                       /* Return / Enter */
                    {
                        int k = (hover >= 0 ? hover : key);
                        if (k >= 0 && !(it[k].flags & (MMF_SEP | MMF_OFF | MMF_HDR | MMF_SLIDER))) { result = it[k].id; done = TRUE; }
                    }
                }
                else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP) { if (dragging) { dragging = 0; if (onSlide && slider) onSlide(*slider, 1); } else if (idx >= 0 && !(it[idx].flags & (MMF_OFF | MMF_SLIDER))) { /* a press-and-slide pick */ } }
                else if (cl == IDCMP_MOUSEBUTTONS && (code == SELECTDOWN || code == MENUUP))
                {
                    ULONG s2, m2; LONG el;
                    CurrentTime(&s2, &m2);
                    el = (LONG)((s2 - t0) * 1000) + (LONG)(m2 / 1000) - (LONG)(t1 / 1000);
                    if (idx < 0 && slider && code == SELECTDOWN && sx1 > sx0)
                    {   /* the slider row: grab it */
                        for (i = 0; i < n; i++)
                            if ((it[i].flags & MMF_SLIDER) && cym >= ry[i] && cym < ry[i] + rowH && cxm >= sx0 - 12 && cxm <= sx1 + 12)
                            {
                                int v = (int)((cxm - sx0) * 100 / (sx1 - sx0));
                                v = v < 0 ? 0 : (v > 100 ? 100 : v);
                                *slider = v; dragging = 1; if (onSlide) onSlide(v, 0);
                                idx = -2; break;
                            }
                    }
                    if (idx == -2) { }
                    else if (idx >= 0 && !(it[idx].flags & MMF_OFF) && (code == SELECTDOWN || el > 350)) { result = it[idx].id; done = TRUE; }
                    else if (code == SELECTDOWN) done = TRUE;
                }
                else if (cl == IDCMP_MOUSEBUTTONS && code == MENUDOWN) done = TRUE;
            }
        }
        if (done) break;
    }
    CloseWindow(w);
    w = NULL;
out:
    if (w) CloseWindow(w);
    if (pTx >= 0) ReleasePen(cm, pTx);
    if (pOff >= 0) ReleasePen(cm, pOff);
    if (pBg >= 0) ReleasePen(cm, pBg);
    if (pHi >= 0) ReleasePen(cm, pHi);
    if (pLn >= 0) ReleasePen(cm, pLn);
    if (own) CloseFont(own);
    if (MM_DiskfontBase) { CloseLibrary(MM_DiskfontBase); MM_DiskfontBase = NULL; }
    FreeVec(desk); FreeVec(comp); FreeVec(buf); FreeVec(ry);
    (void)firstDraw;
    return result;
}

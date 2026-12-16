/*
 * icon64.c - every icon of the icon bar is shown in a 64 x 64 box.
 * The icon's pixels are fetched from icon.library (PNG icons directly, any other icon format by drawing it on
 * black and on white and working out the alpha), then scaled down (area average) or up (bilinear) to fit the
 * box, keeping the aspect ratio.  Drawing blends the result onto whatever is already in the rastport.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/clip.h>
#include <graphics/rpattr.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "icon64.h"

/* raw RGBA of an icon in one state; NULL if it cannot be read */
static unsigned char *Raw(struct DiskObject *d, struct Screen *scr, int state, int *ow, int *oh)
{
    IPTR w = 0, h = 0;
    struct BitMap *bm; struct RastPort rp; unsigned char *b, *wh, *o;
    int i, n, pass;

    IconControl(d, ICONCTRLA_GetWidth, (IPTR)&w, ICONCTRLA_GetHeight, (IPTR)&h, TAG_DONE);
    if (w < 4 || h < 4 || w > 512 || h > 512) return NULL;
    n = (int)(w * h);
    {
        ULONG *argb = NULL;
        IconControl(d, state ? ICONCTRLA_GetARGBImageData2 : ICONCTRLA_GetARGBImageData1, (IPTR)&argb, TAG_DONE);
        if (!argb && state) IconControl(d, ICONCTRLA_GetARGBImageData1, (IPTR)&argb, TAG_DONE);
        if (argb)
        {
            int k; unsigned char *oo = (unsigned char *)AllocVec((ULONG)(n * 4), MEMF_ANY);
            if (oo)
            {
                /* the byte order of the ARGB data differs between builds: the alpha channel is the one that is mostly 0 / 255 */
                const unsigned char *bp = (const unsigned char *)argb; long e0 = 0, e3 = 0; int step = n > 4096 ? n / 4096 : 1;
                for (k = 0; k < n; k += step) { if (bp[k * 4] == 0 || bp[k * 4] == 255) e0++; if (bp[k * 4 + 3] == 0 || bp[k * 4 + 3] == 255) e3++; }
                if (e0 > e3) for (k = 0; k < n; k++) { oo[k * 4] = bp[k * 4 + 1]; oo[k * 4 + 1] = bp[k * 4 + 2]; oo[k * 4 + 2] = bp[k * 4 + 3]; oo[k * 4 + 3] = bp[k * 4]; }
                else         for (k = 0; k < n; k++) { oo[k * 4] = bp[k * 4]; oo[k * 4 + 1] = bp[k * 4 + 1]; oo[k * 4 + 2] = bp[k * 4 + 2]; oo[k * 4 + 3] = bp[k * 4 + 3]; }
                *ow = (int)w; *oh = (int)h;
                return oo;
            }
        }
    }
    /* not a PNG icon: draw it twice and take the difference */
    bm = AllocBitMap((ULONG)w, (ULONG)h, 24, BMF_MINPLANES, scr->RastPort.BitMap);
    b = (unsigned char *)AllocVec((ULONG)(w * h * 3 * 2), MEMF_ANY);
    o = (unsigned char *)AllocVec((ULONG)(w * h * 4), MEMF_ANY);
    if (!bm || !b || !o) { if (bm) FreeBitMap(bm); if (b) FreeVec(b); if (o) FreeVec(o); return NULL; }
    wh = b + w * h * 3;
    InitRastPort(&rp); rp.BitMap = bm;
    for (pass = 0; pass < 2; pass++)
    {
        struct TagItem dt[4];
        SetRPAttrs(&rp, RPTAG_PenMode, FALSE, RPTAG_FgColor, pass ? 0xFFFFFF : 0x000000, TAG_DONE);
        RectFill(&rp, 0, 0, (LONG)w - 1, (LONG)h - 1);
        dt[0].ti_Tag = ICONDRAWA_Frameless;       dt[0].ti_Data = TRUE;
        dt[1].ti_Tag = ICONDRAWA_Borderless;      dt[1].ti_Data = TRUE;
        dt[2].ti_Tag = ICONDRAWA_EraseBackground; dt[2].ti_Data = FALSE;
        dt[3].ti_Tag = TAG_DONE;                  dt[3].ti_Data = 0;
        DrawIconStateA(&rp, d, NULL, 0, 0, state ? IDS_SELECTED : IDS_NORMAL, dt);
        WaitBlit();
        ReadPixelArray(pass ? wh : b, 0, 0, (ULONG)(w * 3), &rp, 0, 0, (ULONG)w, (ULONG)h, RECTFMT_RGB);
    }
    {
        int diff = 0;
        for (i = 0; i < n * 3 && !diff; i++) if (b[i] != wh[i]) diff = 1;
        if (!diff)                                   /* the fill did not work: key out the corner colour */
        {
            for (i = 0; i < n; i++)
            {
                int same = abs(b[i * 3] - b[0]) < 6 && abs(b[i * 3 + 1] - b[1]) < 6 && abs(b[i * 3 + 2] - b[2]) < 6;
                o[i * 4] = b[i * 3]; o[i * 4 + 1] = b[i * 3 + 1]; o[i * 4 + 2] = b[i * 3 + 2]; o[i * 4 + 3] = same ? 0 : 255;
            }
            FreeVec(b); FreeBitMap(bm);
            *ow = (int)w; *oh = (int)h;
            return o;
        }
    }
    for (i = 0; i < n; i++)
    {
        int c, a = 0;
        for (c = 0; c < 3; c++) { int dd = 255 - (wh[i * 3 + c] - b[i * 3 + c]); if (dd > a) a = dd; }
        if (a < 0) a = 0;
        if (a > 255) a = 255;
        o[i * 4 + 3] = (unsigned char)a;
        for (c = 0; c < 3; c++) { int v = a ? b[i * 3 + c] * 255 / a : 0; o[i * 4 + c] = (unsigned char)(v > 255 ? 255 : v); }
    }
    FreeVec(b); FreeBitMap(bm);
    *ow = (int)w; *oh = (int)h;
    return o;
}

/* fit into box x box (centred, aspect kept): area average when shrinking, bilinear when enlarging; alpha weighted */
static unsigned char *Fit(const unsigned char *s, int sw, int sh, int box)
{
    int dw, dh, ox, oy, x, y;
    unsigned char *d = (unsigned char *)AllocVec((ULONG)(box * box * 4), MEMF_CLEAR);
    if (!d) return NULL;
    if (sw >= sh) { dw = box; dh = sh * box / sw; } else { dh = box; dw = sw * box / sh; }
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    ox = (box - dw) / 2; oy = (box - dh) / 2;
    for (y = 0; y < dh; y++)
        for (x = 0; x < dw; x++)
        {
            float a = 0, r = 0, g = 0, bl = 0, wsum = 0;
            unsigned char *q = d + ((size_t)(y + oy) * box + (x + ox)) * 4;
            if (sw > dw)                                           /* shrink: box filter */
            {
                int x0 = x * sw / dw, x1 = (x + 1) * sw / dw, y0 = y * sh / dh, y1 = (y + 1) * sh / dh, xx, yy, cnt = 0;
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                for (yy = y0; yy < y1 && yy < sh; yy++)
                    for (xx = x0; xx < x1 && xx < sw; xx++)
                    {
                        const unsigned char *p = s + ((size_t)yy * sw + xx) * 4;
                        a += p[3]; r += p[0] * p[3]; g += p[1] * p[3]; bl += p[2] * p[3]; cnt++;
                    }
                if (a > 0) { q[0] = (unsigned char)(r / a); q[1] = (unsigned char)(g / a); q[2] = (unsigned char)(bl / a); q[3] = (unsigned char)(a / cnt); }
            }
            else                                                   /* enlarge (or equal): bilinear */
            {
                float fx = (x + 0.5f) * sw / dw - 0.5f, fy = (y + 0.5f) * sh / dh - 0.5f, tx, ty;
                int ix = (int)floorf(fx), iy = (int)floorf(fy), k;
                tx = fx - ix; ty = fy - iy;
                for (k = 0; k < 4; k++)
                {
                    int px = ix + (k & 1), py = iy + (k >> 1);
                    float wt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                    const unsigned char *p;
                    if (px < 0) px = 0;
                    if (py < 0) py = 0;
                    if (px >= sw) px = sw - 1;
                    if (py >= sh) py = sh - 1;
                    p = s + ((size_t)py * sw + px) * 4;
                    a += wt * p[3]; r += wt * p[0] * p[3]; g += wt * p[1] * p[3]; bl += wt * p[2] * p[3]; wsum += wt;
                }
                if (a > 0.01f)
                {
                    q[0] = (unsigned char)(r / a + 0.5f); q[1] = (unsigned char)(g / a + 0.5f); q[2] = (unsigned char)(bl / a + 0.5f);
                    q[3] = (unsigned char)(a / (wsum > 0 ? wsum : 1) + 0.5f);
                }
            }
        }
    return d;
}

unsigned char *Icon64_Make(struct DiskObject *d, struct Screen *scr, int state, int box)
{
    int w = 0, h = 0;
    unsigned char *raw, *out;
    if (!d || !scr) return NULL;
    raw = Raw(d, scr, state, &w, &h);
    if (!raw) return NULL;
    out = Fit(raw, w, h, box);
    FreeVec(raw);
    return out;
}

void Icon64_Free(unsigned char *p) { if (p) FreeVec(p); }

void Icon64_Blit(struct RastPort *rp, const unsigned char *px, LONG x, LONG y, int box)
{
    UBYTE *bg;
    LONG bw, bh, x0 = x, y0 = y, cw = box, ch = box, sx = 0, sy = 0, r, c;
    if (!rp || !px || !rp->BitMap) return;
    bw = (LONG)GetBitMapAttr(rp->BitMap, BMA_WIDTH);
    bh = (LONG)GetBitMapAttr(rp->BitMap, BMA_HEIGHT);
    if (rp->Layer) { bw = rp->Layer->bounds.MaxX - rp->Layer->bounds.MinX + 1; bh = rp->Layer->bounds.MaxY - rp->Layer->bounds.MinY + 1; }
    if (x0 < 0) { sx = -x0; cw += x0; x0 = 0; }
    if (y0 < 0) { sy = -y0; ch += y0; y0 = 0; }
    if (x0 + cw > bw) cw = bw - x0;
    if (y0 + ch > bh) ch = bh - y0;
    if (cw <= 0 || ch <= 0) return;
    bg = (UBYTE *)AllocVec((ULONG)(cw * ch * 3), MEMF_ANY);
    if (!bg) return;
    ReadPixelArray(bg, 0, 0, (ULONG)(cw * 3), rp, x0, y0, (ULONG)cw, (ULONG)ch, RECTFMT_RGB);
    for (r = 0; r < ch; r++)
        for (c = 0; c < cw; c++)
        {
            const unsigned char *s = px + ((size_t)(r + sy) * box + (c + sx)) * 4;
            UBYTE *d = bg + ((size_t)r * cw + c) * 3;
            int a = s[3];
            if (!a) continue;
            d[0] = (UBYTE)((d[0] * (255 - a) + s[0] * a) / 255);
            d[1] = (UBYTE)((d[1] * (255 - a) + s[1] * a) / 255);
            d[2] = (UBYTE)((d[2] * (255 - a) + s[2] * a) / 255);
        }
    WritePixelArray(bg, 0, 0, (ULONG)(cw * 3), rp, x0, y0, (ULONG)cw, (ULONG)ch, RECTFMT_RGB);
    FreeVec(bg);
}

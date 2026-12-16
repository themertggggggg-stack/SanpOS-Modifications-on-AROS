/*
 * SanpOS drawer menu: a frosted-glass card that slides up out of the bar and shows the contents of a drawer.
 * The desktop behind the card is captured, blurred and tinted with the bar's own blur/tint/corner values.
 * Every item shows its icon with the first 7 letters of its name on a small frosted pill (quiet, tinted text);
 * the full name of the item under the pointer appears in the header.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/rpattr.h>
#include <graphics/layers.h>
#include <workbench/icon.h>
#include <workbench/workbench.h>
#include <devices/rawkeycodes.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/workbench.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdio.h>
extern BOOL Wall_Read(UBYTE *dst, struct Screen *scr, LONG x, LONG y, LONG w, LONG h);
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "glass.h"
#include "drawerpop.h"
#include <math.h>
#include <stdio.h>
#include "widgets_draw.h"      /* Open Sans Bold (Wg_Text, face 3 = 20 px ascent) for every drawer label */

#define MAXSCAN 80
#define MAXCOL  5
#define LABCH   7                       /* letters shown under an item */

struct DItem {
    char  name[108];
    char  full[300];
    char  lab[LABCH + 1];
    BOOL  isdir;
    struct DiskObject *obj;
    LONG  iw, ih;
};

static LONG Cl(LONG v, LONG lo, LONG hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float Clf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float Sdf(float px, float py, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - r;
}

/* lighten (amt > 0) or darken (amt < 0) a rounded rectangle inside an RGB buffer, with soft edges */
void DP_Blend(UBYTE *px, LONG w, LONG h, LONG x0, LONG y0, LONG pw, LONG ph, float r, float amt)
{
    LONG x, y, c;
    float cx = x0 + pw / 2.0f, cy = y0 + ph / 2.0f;
    for (y = y0 - 1; y <= y0 + ph; y++)
        for (x = x0 - 1; x <= x0 + pw; x++)
        {
            float cov;
            UBYTE *p;
            if (x < 0 || y < 0 || x >= w || y >= h) continue;
            cov = Clf(0.5f - Sdf(x + 0.5f, y + 0.5f, cx, cy, pw / 2.0f, ph / 2.0f, r), 0, 1);
            if (cov <= 0) continue;
            p = px + ((size_t)y * w + x) * 3;
            for (c = 0; c < 3; c++)
            {
                float v = p[c], t = amt > 0 ? v + (255.0f - v) * amt : v * (1.0f + amt);
                p[c] = (UBYTE)(v * (1.0f - cov) + t * cov + 0.5f);
            }
        }
}

/* the card: blurred + tinted copy of the backdrop, rounded on ALL four corners, with the same two edge rings as the bar */
static void Compose(UBYTE *out, const UBYTE *raw, LONG w, LONG h, LONG R, const struct DPStyle *st)
{
    UBYTE *bl = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    LONG x, y, c;
    memcpy(out, raw, (size_t)w * h * 3);
    if (!bl) return;
    memcpy(bl, raw, (size_t)w * h * 3);
    glass_set_tint(st->tr, st->tg, st->tb, (int)st->tint);
    glass_blur_tint_rgb(bl, (int)w, (int)h, (int)(st->blur < 15 ? 15 : st->blur));
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            float d = Sdf(x + 0.5f, y + 0.5f, w / 2.0f, h / 2.0f, w / 2.0f, h / 2.0f, (float)R);
            float cov = Clf(0.5f - d, 0, 1), t = -d, w1, w2;
            UBYTE *o = out + ((size_t)y * w + x) * 3;
            const UBYTE *g = bl + ((size_t)y * w + x) * 3;
            if (cov <= 0) continue;
            w1 = Clf((t + 0.5f < 1.0f ? t + 0.5f : 1.0f) - (t - 0.5f > 0.0f ? t - 0.5f : 0.0f), 0, 1);
            w2 = Clf((t + 0.5f < 2.0f ? t + 0.5f : 2.0f) - (t - 0.5f > 1.0f ? t - 0.5f : 1.0f), 0, 1);
            for (c = 0; c < 3; c++)
            {
                float col = g[c];
                col = col * (1.0f - 0.20f * w1) + 0.20f * w1 * (col * 0.55f);
                col = col * (1.0f - 0.32f * w2) + 0.32f * w2 * (col + (255.0f - col) * 0.55f);
                o[c] = (UBYTE)(o[c] * (1.0f - cov) + col * cov + 0.5f);
            }
        }
    FreeVec(bl);
}

static int CiCmp(const char *a, const char *b)
{
    while (*a && *b)
    {
        int ca = tolower((unsigned char)*a), cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++; b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

static int CmpItem(const void *pa, const void *pb)
{
    const struct DItem *a = (const struct DItem *)pa, *b = (const struct DItem *)pb;
    if (a->isdir != b->isdir) return b->isdir - a->isdir;      /* drawers first */
    return CiCmp(a->name, b->name);
}

static int Scan(const char *path, struct DItem *it, int max)
{
    BPTR lock = Lock((STRPTR)path, ACCESS_READ);
    struct FileInfoBlock *fib;
    int n = 0;
    if (!lock) return 0;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib && Examine(lock, fib))
    {
        while (n < max && ExNext(lock, fib))
        {
            const char *nm = (const char *)fib->fib_FileName;
            size_t len = strlen(nm);
            if (nm[0] == '.' || nm[0] == '\0') continue;
            if (len >= 5 && CiCmp(nm + len - 5, ".info") == 0) continue;       /* the icon files */
            {   /* hidden like in Wanderer: an item without an icon (.info) file is not shown */
                char ip[320];
                BPTR il;
                strncpy(ip, path, sizeof(ip) - 8); ip[sizeof(ip) - 8] = 0;
                AddPart((STRPTR)ip, (STRPTR)nm, sizeof(ip));
                strncat(ip, ".info", sizeof(ip) - strlen(ip) - 1);
                il = Lock((STRPTR)ip, ACCESS_READ);
                if (!il) continue;
                UnLock(il);
            }
            memset(&it[n], 0, sizeof(it[n]));
            strncpy(it[n].name, nm, sizeof(it[n].name) - 1);
            strncpy(it[n].full, path, sizeof(it[n].full) - 1);
            AddPart((STRPTR)it[n].full, (STRPTR)nm, sizeof(it[n].full));
            it[n].isdir = fib->fib_DirEntryType > 0;
            strncpy(it[n].lab, nm, LABCH);
            it[n].lab[LABCH] = 0;
            n++;
        }
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    UnLock(lock);
    qsort(it, (size_t)n, sizeof(it[0]), CmpItem);
    return n;
}

static void Launch(const char *p)
{
    BPTR old = CurrentDir(0);
    OpenWorkbenchObject((STRPTR)p, TAG_DONE);
    CurrentDir(old);
}

/* ---------------------------------------------------------------- the menu */
void DrawerPopup_Run(const char *path, const char *title, LONG anchorX, LONG bottomY,
                     const struct DPStyle *st, struct TextFont *font)
{
    struct Screen *scr;
    struct Window *win = NULL;
    struct BitMap *bmBack = NULL, *bmCard = NULL;
    struct RastPort rpBack, rpCard, rpTmp;
    struct DItem *it = NULL;
    UBYTE *raw = NULL, *glassPx = NULL, *work = NULL;
    LONG n = 0, i, cols, rows, maxRows, w, h, x, y, depth, ys, base, LH, IW = 40, IH = 30, cw, ch, pad = 14, hdr, gx, R;
    LONG ar = 0, ag = 0, ab = 0, cnt = 0, lum, frames, k, e, off;
    BOOL light, done = FALSE;
    LONG hover = -2, pressed = -1, launch = -1;
    UBYTE tcol[3], tcol2[3];
    ULONG col, col2;
    char hdrbuf[120];
    struct TextFont *useFont;

    if (!path || !st) return;
    if (!(scr = LockPubScreen(NULL))) return;
    depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    if (depth < 15)                                         /* needs a hi/true-colour screen: let Wanderer show the drawer */
    {
        UnlockPubScreen(NULL, scr);
        Launch(path);
        return;
    }

    it = (struct DItem *)AllocVec(sizeof(struct DItem) * MAXSCAN, MEMF_CLEAR);
    if (!it) { UnlockPubScreen(NULL, scr); return; }
    n = Scan(path, it, MAXSCAN);

    InitRastPort(&rpTmp);
    useFont = font ? font : scr->RastPort.Font;
    SetFont(&rpTmp, useFont);
    ys = useFont->tf_YSize;
    if (ys < 26) ys = 26;                       /* Open Sans Bold face 3 is 26 px high */
    base = useFont->tf_Baseline;
    LH = ys + 4;

    /* icons first: their size decides the grid */
    cols = n < MAXCOL ? n : MAXCOL;
    if (cols < 1) cols = 1;
    maxRows = (bottomY - 12 - (ys + 14) - 2 * pad) / (IH + 6 + LH + 12);
    if (maxRows < 1) maxRows = 1;
    if (n > cols * maxRows) n = cols * maxRows;
    for (i = 0; i < n; i++)
    {
        it[i].obj = GetIconTags((STRPTR)it[i].full, ICONGETA_FailIfUnavailable, FALSE, ICONGETA_RemapIcon, FALSE, TAG_DONE);
        if (it[i].obj)
        {
            IconControl(it[i].obj, ICONCTRLA_GetWidth, &it[i].iw, ICONCTRLA_GetHeight, &it[i].ih, TAG_END);
            if (it[i].iw <= 0) it[i].iw = it[i].obj->do_Gadget.Width;
            if (it[i].ih <= 0) it[i].ih = it[i].obj->do_Gadget.Height;
            LayoutIcon(it[i].obj, scr, NULL);
            if (it[i].iw > IW) IW = it[i].iw;
            if (it[i].ih > IH) IH = it[i].ih;
        }
    }
    IW = Cl(IW, 40, 72);
    IH = Cl(IH, 30, 72);
    {
        LONG pw = 0;
        for (i = 0; i < n; i++)
        {
            LONG tw = Wg_TextW(3, it[i].lab) + 12;
            if (tw > pw) pw = tw;
        }
        cw = (IW > pw ? IW : pw) + 20;
    }
    ch = IH + 6 + LH + 12;
    rows = n ? (n + cols - 1) / cols : 1;
    hdr = ys + 14;
    w = 2 * pad + cols * cw;
    if (w < 170) w = 170;
    h = hdr + pad + (n ? rows * ch : 34);
    R = Cl(st->corner + 4, 10, 26);
    gx = (w - cols * cw) / 2;
    x = Cl(anchorX - w / 2, 4, scr->Width - w - 4);
    y = bottomY - h;
    if (y < 2) y = 2;

    /* backdrop */
    bmBack = AllocBitMap(w, h, depth, BMF_MINPLANES, scr->RastPort.BitMap);
    bmCard = AllocBitMap(w, h, depth, BMF_MINPLANES, scr->RastPort.BitMap);
    raw = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    glassPx = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    work = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    if (!bmBack || !bmCard || !raw || !glassPx || !work) goto out;
    InitRastPort(&rpBack); rpBack.BitMap = bmBack; rpBack.Layer = NULL;
    InitRastPort(&rpCard); rpCard.BitMap = bmCard; rpCard.Layer = NULL;
    BltBitMapRastPort(scr->RastPort.BitMap, x, y, &rpBack, 0, 0, w, h, 0xC0);
    ReadPixelArray(raw, 0, 0, w * 3, &rpBack, 0, 0, w, h, RECTFMT_RGB);
    Wall_Read(raw, scr, x, y, w, h);          /* bare wallpaper behind the glass (keeps the screen copy if unavailable) */

    Compose(glassPx, raw, w, h, R, st);

    /* brightness of the glass decides the (quiet) text and pill colours */
    for (i = hdr; i < h - 6; i += 5)
        for (k = 8; k < w - 8; k += 5)
        {
            UBYTE *p = glassPx + ((size_t)i * w + k) * 3;
            ar += p[0]; ag += p[1]; ab += p[2]; cnt++;
        }
    if (cnt) { ar /= cnt; ag /= cnt; ab /= cnt; }
    lum = (ar * 30 + ag * 59 + ab * 11) / 100;
    light = lum > 135;
    {
        LONG tr = light ? 38 : 236, tg = light ? 42 : 239, tb = light ? 54 : 246;
        tcol[0]  = (UBYTE)((ar * 36 + tr * 64) / 100); tcol[1]  = (UBYTE)((ag * 36 + tg * 64) / 100); tcol[2]  = (UBYTE)((ab * 36 + tb * 64) / 100);
        tcol2[0] = (UBYTE)((ar * 52 + tr * 48) / 100); tcol2[1] = (UBYTE)((ag * 52 + tg * 48) / 100); tcol2[2] = (UBYTE)((ab * 52 + tb * 48) / 100);
        col  = ((ULONG)tcol[0] << 16)  | ((ULONG)tcol[1] << 8)  | tcol[2];
        col2 = ((ULONG)tcol2[0] << 16) | ((ULONG)tcol2[1] << 8) | tcol2[2];
    }
    for (i = 0; i < n; i++)                                  /* the frosted pills under the items */
    {
        LONG cx = gx + (i % cols) * cw, cy = hdr + 6 + (i / cols) * ch;
        LONG pw = Wg_TextW(3, it[i].lab) + 12;
        DP_Blend(glassPx, w, h, cx + (cw - pw) / 2, cy + IH + 6, pw, LH, LH / 2.0f, light ? -0.17f : 0.15f);
    }

    /* a frame for the given hovered cell, drawn into bmCard */
#define FRAME(hv) do { \
        memcpy(work, glassPx, (size_t)w * h * 3); \
        if ((hv) >= 0 && (hv) < n) \
            DP_Blend(work, w, h, gx + ((hv) % cols) * cw + 3, hdr + 6 + ((hv) / cols) * ch - 2, cw - 6, ch - 2, 12.0f, light ? -0.10f : 0.14f); \
        { \
            WgImg wim; wim.p = work; wim.w = (int)w; wim.h = (int)h; \
            for (i = 0; i < n; i++) { \
                LONG cx = gx + (i % cols) * cw, cy = hdr + 6 + (i / cols) * ch; \
                Wg_Text(&wim, 3, (int)(cx + cw / 2), (int)(cy + IH + 6 + (LH - 26) / 2 + 20), it[i].lab, (int)col, 1.0f, 1); \
            } \
            { \
                const char *hs = ((hv) >= 0 && (hv) < n) ? it[(hv)].name : (title && title[0] ? title : path); \
                LONG hl, maxw = w - 2 * pad - 8; \
                strncpy(hdrbuf, hs, sizeof(hdrbuf) - 1); hdrbuf[sizeof(hdrbuf) - 1] = 0; \
                hl = (LONG)strlen(hdrbuf); \
                while (hl > 1 && Wg_TextW(3, hdrbuf) > maxw) hdrbuf[--hl] = 0; \
                Wg_Text(&wim, 3, (int)(pad + 4), 8 + 20, hdrbuf, (int)col2, 1.0f, 0); \
                if (n == 0) Wg_Text(&wim, 3, (int)(w / 2), (int)(hdr + 20 + 20), "Empty drawer", (int)col, 1.0f, 1); \
            } \
        } \
        WritePixelArray(work, 0, 0, w * 3, &rpCard, 0, 0, w, h, RECTFMT_RGB); \
        for (i = 0; i < n; i++) { \
            LONG cx = gx + (i % cols) * cw, cy = hdr + 6 + (i / cols) * ch; \
            if (it[i].obj) \
                DrawIconState(&rpCard, it[i].obj, NULL, cx + (cw - it[i].iw) / 2, cy + (IH - it[i].ih) / 2, IDS_NORMAL, \
                    ICONDRAWA_Frameless, TRUE, ICONDRAWA_Borderless, TRUE, ICONDRAWA_EraseBackground, FALSE, TAG_DONE); \
        } \
    } while (0)

    FRAME(-1);

    win = OpenWindowTags(NULL,
        WA_Left, x, WA_Top, y, WA_Width, w, WA_Height, h,
        WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE,
        WA_PubScreen, (IPTR)scr,
        WA_BackFill, (IPTR)LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW | IDCMP_RAWKEY,
        TAG_DONE);
    if (!win) goto out;

    /* slide up out of the bar */
    frames = 18 / Cl(st->speed, 1, 5);
    if (frames < 4) frames = 4;
    for (k = 1; k <= frames; k++)
    {
        LONG t = (k * 1000) / frames;
        e = 1000 - ((1000 - t) * (1000 - t) / 1000) * (1000 - t) / 1000;       /* ease-out cubic */
        off = h - (h * Cl(e, 0, 1000)) / 1000;
        if (off > 0) BltBitMapRastPort(bmBack, 0, 0, win->RPort, 0, 0, w, off, 0xC0);
        if (off < h) BltBitMapRastPort(bmCard, 0, 0, win->RPort, 0, off, w, h - off, 0xC0);
        Delay(1);
    }
    BltBitMapRastPort(bmCard, 0, 0, win->RPort, 0, 0, w, h, 0xC0);
    hover = -1;

    while (!done)
    {
        struct IntuiMessage *m;
        ULONG sig = Wait((1UL << win->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) break;
        while ((m = (struct IntuiMessage *)GetMsg(win->UserPort)))
        {
            ULONG cls = m->Class;
            UWORD code = m->Code;
            WORD mx = m->MouseX, my = m->MouseY;
            ReplyMsg((struct Message *)m);
            if (cls == IDCMP_MOUSEMOVE || cls == IDCMP_MOUSEBUTTONS)
            {
                LONG hit = -1;
                if (mx >= gx && my >= hdr + 4 && n > 0)
                {
                    LONG cc = (mx - gx) / cw, rr = (my - (hdr + 4)) / ch;
                    if (cc >= 0 && cc < cols && rr >= 0) hit = rr * cols + cc;
                    if (hit >= n) hit = -1;
                }
                if (cls == IDCMP_MOUSEMOVE || (cls == IDCMP_MOUSEBUTTONS && hit != hover))
                {
                    if (hit != hover)
                    {
                        hover = hit;
                        FRAME(hover);
                        BltBitMapRastPort(bmCard, 0, 0, win->RPort, 0, 0, w, h, 0xC0);
                    }
                }
                if (cls == IDCMP_MOUSEBUTTONS)
                {
                    if (code == SELECTDOWN) pressed = hit;
                    else if (code == SELECTUP)
                    {
                        if (hit >= 0 && hit == pressed) { launch = hit; done = TRUE; }
                        else if (mx < 0 || my < 0 || mx >= w || my >= h) done = TRUE;
                        pressed = -1;
                    }
                    else if (code == MENUDOWN) done = TRUE;
                }
            }
            else if (cls == IDCMP_INACTIVEWINDOW) done = TRUE;
            else if (cls == IDCMP_RAWKEY && code == RAWKEY_ESCAPE) done = TRUE;
        }
    }

    /* slide back down into the bar */
    if (hover != -1) { FRAME(-1); }
    for (k = 1; k <= frames; k++)
    {
        LONG t = (k * 1000) / frames;
        e = (t * t) / 1000;                                                   /* ease-in */
        off = (h * Cl(e, 0, 1000)) / 1000;
        if (off > 0) BltBitMapRastPort(bmBack, 0, 0, win->RPort, 0, 0, w, off, 0xC0);
        if (off < h) BltBitMapRastPort(bmCard, 0, 0, win->RPort, 0, off, w, h - off, 0xC0);
        Delay(1);
    }

out:
    if (win) CloseWindow(win);
    if (launch >= 0 && launch < n) Launch(it[launch].full);
    for (i = 0; it && i < MAXSCAN; i++) if (it[i].obj) FreeDiskObject(it[i].obj);
    FreeVec(raw); FreeVec(glassPx); FreeVec(work);
    if (bmBack) FreeBitMap(bmBack);
    if (bmCard) FreeBitMap(bmCard);
    FreeVec(it);
    UnlockPubScreen(NULL, scr);
}

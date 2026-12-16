/* winfx.c - SanpOS window open / close animation (replaces the old WinAnim program in WBStartup).
 *
 * Needs the patched Intuition kernel (build_winfx.sh).  Without it nothing here ever fires and windows behave as usual.
 *
 * OPEN : Intuition opens the window HIDDEN, lets the program draw into it off-screen, copies the finished picture and sends it to us
 *        (SNOTIFY_WINDOWFX).  We put a cover with the plain background over the place, reveal the real window UNDER the cover, play
 *        a grow + fade-in from the real picture, and remove the cover on the last frame, which is the real window pixel for pixel.
 *        The window is never seen before the animation.
 * CLOSE: Intuition tells us before it closes a window (SNOTIFY_BEFORE_CLOSEWINDOW, the closer waits for our reply).  We photograph
 *        the window, put a cover with that photo exactly over it, reply, and shrink the photo while the real window closes behind it.
 * No blur, no card: every frame is one scaled copy of the real window.  Time based, so a slow machine skips frames, never runs long.
 * Skipped: borderless / backdrop / small windows, windows that are not on the Workbench screen, everything while the boot runs.
 * Off: Echo "" >ENV:SanpOS/NoWinFx.   Length: ENV:SanpOS/WinFxMs (60-600, default 170).   No close animation: ENV:SanpOS/NoCloseFx.
 */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/regions.h>
#include <graphics/layers.h>
#include <utility/tagitem.h>
#include <cybergraphx/cybergraphics.h>
#include <aros/libcall.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/layers.h>
#include <proto/cybergraphics.h>
#include <string.h>
#include <stdlib.h>
#include "wbmod.h"

/* the same definitions as the patched intuition.h, so this builds before and after the headers are updated */
#ifndef SNOTIFY_WINDOWFX
#define SNOTIFY_WINDOWFX (1 << 19)
struct WinFxPic
{
    struct Window *wfx_Window;
    struct BitMap *wfx_BitMap;
    WORD wfx_Left, wfx_Top, wfx_Width, wfx_Height;
};
#endif

struct Library *LayersBase;
#define MAXPIX 8294400L

static struct Task *fxTask = NULL;
static volatile BOOL fxDone = FALSE;
static APTR hOpen = NULL;
static struct MsgPort *fxPort = NULL;

static ULONG Ms(void) { ULONG s, m; CurrentTime(&s, &m); return (s % 1000000UL) * 1000UL + m / 1000UL; }
static BOOL Exists(const char *p) { BPTR l = Lock((CONST_STRPTR)p, ACCESS_READ); if (l) { UnLock(l); return TRUE; } return FALSE; }

static LONG LenMs(void)
{
    char b[16]; LONG n = 170;
    if (GetVar((CONST_STRPTR)"SanpOS/WinFxMs", (STRPTR)b, sizeof b, GVF_GLOBAL_ONLY) > 0) { n = atol(b); if (n < 60) n = 60; if (n > 600) n = 600; }
    return n;
}
static int EaseOut(ULONG el, ULONG ms)                      /* 0..1000, fast start, soft landing */
{
    long t = el >= ms ? 1000 : (long)(el * 1000UL / ms), q = 1000 - t;
    return (int)(1000 - (q * q / 1000) * q / 1000);
}
static int EaseIn(ULONG el, ULONG ms)                       /* 0..1000, gentle start, quick end */
{
    long t = el >= ms ? 1000 : (long)(el * 1000UL / ms);
    return (int)(t * t / 1000);
}
static long ISqrt(long n) { long r = 0; while ((r + 1) * (r + 1) <= n) r++; return r; }

/* ---- our own covers: the close handler answers for them at once ---- */
#define NCOV 16
static struct Window *covs[NCOV];
static void CovAdd(struct Window *w) { int i; Forbid(); for (i = 0; i < NCOV; i++) if (!covs[i]) { covs[i] = w; break; } Permit(); }
static void CovDel(struct Window *w) { int i; Forbid(); for (i = 0; i < NCOV; i++) if (covs[i] == w) covs[i] = NULL; Permit(); }
static BOOL CovIs(struct Window *w) { int i; BOOL r = FALSE; Forbid(); for (i = 0; i < NCOV; i++) if (covs[i] == w) r = TRUE; Permit(); return r; }
static void CloseCover(struct Window *cv)
{
    if (!cv) return;
    CloseWindow(cv);                      /* the close handler is another process and replies at once */
    CovDel(cv);
}
static BOOL MemOK(LONG W, LONG H) { return AvailMem(MEMF_ANY) > (ULONG)((size_t)W * H * 3 * 6 + 16UL * 1024 * 1024); }

/* ---- pixels ---- */
static struct Window *Cover(struct Screen *s, LONG x, LONG y, LONG w, LONG h)
{
    struct TagItem t[] = { { WA_CustomScreen, (IPTR)s }, { WA_Left, x }, { WA_Top, y }, { WA_Width, w }, { WA_Height, h }, { WA_Borderless, TRUE },
                           { WA_NoCareRefresh, TRUE }, { WA_SimpleRefresh, TRUE }, { WA_Activate, FALSE }, { WA_RMBTrap, TRUE },
                           { WA_BackFill, (IPTR)LAYERS_NOBACKFILL }, { TAG_DONE, 0 } };
    { struct Window *w = OpenWindowTagList(NULL, t); if (w) CovAdd(w); return w; }
}

/* rounded-rectangle shape for a cover, in the cover's own coordinates */
static void SetShape(struct Window *cv, LONG x, LONG y, LONG w, LONG h)
{
    struct Region *r; struct Rectangle q; LONG rad, i;
    if (w < 4 || h < 4) return;
    r = NewRegion();
    if (!r) return;
    rad = (w < h ? w : h) / 2; if (rad > 10) rad = 10;
    if (h > 2 * rad) { q.MinX = x; q.MaxX = x + w - 1; q.MinY = y + rad; q.MaxY = y + h - rad - 1; OrRectRegion(r, &q); }
    for (i = 0; i < rad; i++)
    {
        long d = 2 * (rad - i) - 1, inset = rad - ISqrt(4L * rad * rad - d * d) / 2;
        q.MinX = x + inset; q.MaxX = x + w - 1 - inset; q.MinY = q.MaxY = y + i;
        if (q.MaxX >= q.MinX) { OrRectRegion(r, &q); q.MinY = q.MaxY = y + h - 1 - i; OrRectRegion(r, &q); }
    }
    { struct Region *old = ChangeWindowShape(cv, r, NULL); if (old) DisposeRegion(old); }
}

/* bilinear scaled copy of src (sw x sh, RGB) into dst (dw x dh) - fixed point, tables per column */
static LONG *colI = NULL, *colW = NULL; static LONG colCap = 0;
static BOOL Scale(const UBYTE *src, LONG sw, LONG sh, UBYTE *dst, LONG dw, LONG dh)
{
    LONG x, y;
    if (dw > colCap)
    {
        FreeVec(colI); FreeVec(colW);
        colI = (LONG *)AllocVec(dw * sizeof(LONG), MEMF_ANY); colW = (LONG *)AllocVec(dw * sizeof(LONG), MEMF_ANY); colCap = dw;
        if (!colI || !colW) { FreeVec(colI); FreeVec(colW); colI = colW = NULL; colCap = 0; return FALSE; }
    }
    for (x = 0; x < dw; x++)
    {
        LONG fx = dw > 1 ? (LONG)((long long)x * (sw - 1) * 256 / (dw - 1)) : 0;
        colI[x] = fx >> 8; colW[x] = fx & 255;
    }
    for (y = 0; y < dh; y++)
    {
        LONG fy = dh > 1 ? (LONG)((long long)y * (sh - 1) * 256 / (dh - 1)) : 0, y0 = fy >> 8, y1 = y0 + 1 < sh ? y0 + 1 : y0, wy = fy & 255;
        const UBYTE *r0 = src + (size_t)y0 * sw * 3, *r1 = src + (size_t)y1 * sw * 3; UBYTE *o = dst + (size_t)y * dw * 3;
        for (x = 0; x < dw; x++, o += 3)
        {
            LONG x0 = colI[x], x1 = x0 + 1 < sw ? x0 + 1 : x0, wx = colW[x]; const UBYTE *a0 = r0 + x0 * 3, *a1 = r0 + x1 * 3, *b0 = r1 + x0 * 3, *b1 = r1 + x1 * 3;
            o[0] = (UBYTE)((((a0[0] * (256 - wx) + a1[0] * wx) * (256 - wy)) + ((b0[0] * (256 - wx) + b1[0] * wx) * wy)) >> 16);
            o[1] = (UBYTE)((((a0[1] * (256 - wx) + a1[1] * wx) * (256 - wy)) + ((b0[1] * (256 - wx) + b1[1] * wx) * wy)) >> 16);
            o[2] = (UBYTE)((((a0[2] * (256 - wx) + a1[2] * wx) * (256 - wy)) + ((b0[2] * (256 - wx) + b1[2] * wx) * wy)) >> 16);
        }
    }
    return TRUE;
}

/* ---- log: RAM:SanpWinFx.log ---- */
#include <stdarg.h>
#include <stdio.h>
static void FxLog(const char *fmt, ...)
{
    static int n = 0; char line[200]; va_list ap; BPTR f; int len;
    if (n > 300) return;
    n++;
    va_start(ap, fmt); vsnprintf(line, sizeof line - 2, fmt, ap); va_end(ap);
    len = (int)strlen(line); line[len++] = '\n';
    f = Open((CONST_STRPTR)"RAM:SanpWinFx.log", MODE_READWRITE);
    if (f) { Seek(f, 0, OFFSET_END); Write(f, line, len); Close(f); }
}

/* quick-search style easing */
static float EaseOutF(float t) { t = 1.0f - t; return 1.0f - t * t * t; }
static float BackF(float t) { float c1 = 0.9f, c3 = c1 + 1.0f; t -= 1.0f; return 1.0f + c3 * t * t * t + c1 * t * t; }

/* what was behind each window when it opened: the close animation fades into it */
#define NBG 4
static struct { struct Window *win; LONG X, Y, W, H; UBYTE *px; } bgc[NBG]; static int bgNext = 0;
static void CacheDrop(struct Window *w)
{
    int i; UBYTE *old[NBG]; int n = 0;
    Forbid();
    for (i = 0; i < NBG; i++) if (bgc[i].win == w && bgc[i].px) { old[n++] = bgc[i].px; bgc[i].px = NULL; bgc[i].win = NULL; }
    Permit();
    while (n > 0) FreeVec(old[--n]);
}
static void CachePut(struct Window *w, LONG X, LONG Y, LONG W, LONG H, const UBYTE *bg, LONG CW, LONG wx, LONG wy)
{
    UBYTE *px = MemOK(W, H) ? (UBYTE *)AllocVec((ULONG)((size_t)W * H * 3), MEMF_ANY) : NULL, *old; LONG y;
    if (!px) return;
    for (y = 0; y < H; y++) memcpy(px + (size_t)y * W * 3, bg + ((size_t)(wy + y) * CW + wx) * 3, (size_t)W * 3);
    CacheDrop(w);
    Forbid();
    old = bgc[bgNext].px;
    bgc[bgNext].win = w; bgc[bgNext].X = X; bgc[bgNext].Y = Y; bgc[bgNext].W = W; bgc[bgNext].H = H; bgc[bgNext].px = px;
    bgNext = (bgNext + 1) % NBG;
    Permit();
    FreeVec(old);
}
/* the picture only when the window is still exactly where it opened (called from the handler process) */
static UBYTE *CacheTake(struct Window *w, LONG X, LONG Y, LONG W, LONG H)
{
    int i; UBYTE *px = NULL; BOOL same = FALSE;
    Forbid();
    for (i = 0; i < NBG; i++)
        if (bgc[i].win == w && bgc[i].px)
        {
            px = bgc[i].px; same = (bgc[i].X == X && bgc[i].Y == Y && bgc[i].W == W && bgc[i].H == H);
            bgc[i].px = NULL; bgc[i].win = NULL; break;
        }
    Permit();
    if (px && !same) { FreeVec(px); px = NULL; }
    return px;
}

/* ---- OPEN: a soft scale 0.94 -> 1.0 and a fade in, in the search bar's style ---- */
static void PlayOpen(struct WinFxPic *p)
{
    struct Screen *scr = LockPubScreen(NULL);
    LONG X = p->wfx_Left, Y = p->wfx_Top, W = p->wfx_Width, H = p->wfx_Height, ms = LenMs() * 115 / 100;
    LONG M = 10, CX, CY, CW, CH, wx, wy;
    UBYTE *bg = NULL, *src = NULL, *tmp = NULL, *out = NULL; struct Window *cv = NULL; struct RastPort brp; BOOL ok = FALSE;

    FxLog("open msg: %ld,%ld %ldx%ld screen=%p", (long)X, (long)Y, (long)W, (long)H, scr);
    if (scr && MemOK(W, H) && X >= 0 && Y >= 0 && W >= 40 && H >= 40 && X + W <= scr->Width && Y + H <= scr->Height && (long)W * H <= MAXPIX
        && !Exists("ENV:SanpOS/NoWinFx"))
    {
        size_t n, nw;
        CX = X - M < 0 ? 0 : X - M; CY = Y - M < 0 ? 0 : Y - M;
        CW = (X + W + M > scr->Width ? scr->Width : X + W + M) - CX; CH = (Y + H + M > scr->Height ? scr->Height : Y + H + M) - CY;
        wx = X - CX; wy = Y - CY; n = (size_t)CW * CH * 3; nw = (size_t)W * H * 3;
        bg = (UBYTE *)AllocVec(n, MEMF_ANY); out = (UBYTE *)AllocVec(n, MEMF_ANY); src = (UBYTE *)AllocVec(nw, MEMF_ANY); tmp = (UBYTE *)AllocVec((size_t)(W + 40) * (H + 40) * 3, MEMF_ANY);
        if (bg && src && tmp && out)
        {
            InitRastPort(&brp); brp.BitMap = p->wfx_BitMap;
            ReadPixelArray(src, 0, 0, W * 3, &brp, 0, 0, W, H, RECTFMT_RGB);                          /* the real window, drawn off-screen */
            ReadPixelArray(bg, 0, 0, CW * 3, &scr->RastPort, CX, CY, CW, CH, RECTFMT_RGB);            /* what is behind it right now */
            cv = Cover(scr, CX, CY, CW, CH);
            if (cv)
            {
                ULONG t0, w0;
                WritePixelArray(bg, 0, 0, CW * 3, cv->RPort, 0, 0, CW, CH, RECTFMT_RGB);              /* identical to the screen: no change seen */
                ShowWindow(p->wfx_Window, NULL);                                                       /* the real window appears UNDER the cover */
                w0 = Ms();
                while (!IsWindowVisible(p->wfx_Window) && Ms() - w0 < 250) Delay(1);
                ok = TRUE; t0 = Ms();
                for (;;)
                {
                    ULONG el = Ms() - t0; float t = (float)el / (float)ms; int a;
                    LONG sw, sh, ox, oy, y, x0, x1;
                    if (el >= (ULONG)ms) break;
                    {
                        float sc = 0.94f + 0.06f * BackF(t), al = EaseOutF(t) * 1.5f; if (al > 1.0f) al = 1.0f;
                        a = (int)(al * 1024.0f); sw = (LONG)(W * sc); sh = (LONG)(H * sc);
                    }
                    if (sw > W + 40) sw = W + 40; if (sh > H + 40) sh = H + 40;
                    if (sw < 8 || sh < 8 || !Scale(src, W, H, tmp, sw, sh)) break;
                    ox = wx + (W - sw) / 2; oy = wy + (H - sh) / 2;
                    memcpy(out, bg, n);
                    x0 = ox < 0 ? -ox : 0; x1 = ox + sw > CW ? CW - ox : sw;
                    for (y = 0; y < sh; y++)
                    {
                        const UBYTE *s0; UBYTE *d0; LONG x;
                        if (oy + y < 0 || oy + y >= CH) continue;
                        s0 = tmp + ((size_t)y * sw + x0) * 3; d0 = out + ((size_t)(oy + y) * CW + ox + x0) * 3;
                        for (x = 0; x < (x1 - x0) * 3; x++) d0[x] = (UBYTE)((d0[x] * (1024 - a) + s0[x] * a) >> 10);
                    }
                    WritePixelArray(out, 0, 0, CW * 3, cv->RPort, 0, 0, CW, CH, RECTFMT_RGB);
                    WaitTOF();
                }
                memcpy(out, bg, n);                                                                    /* last frame = the real window */
                { LONG y; for (y = 0; y < H; y++) memcpy(out + ((size_t)(wy + y) * CW + wx) * 3, src + (size_t)y * W * 3, (size_t)W * 3); }
                WritePixelArray(out, 0, 0, CW * 3, cv->RPort, 0, 0, CW, CH, RECTFMT_RGB);
                WaitTOF();
                CachePut(p->wfx_Window, X, Y, W, H, bg, CW, wx, wy);
                CloseCover(cv);
                FxLog("open played");
            }
        }
    }
    else FxLog("open skipped (size/pos/switch)");
    if (!ok) ShowWindow(p->wfx_Window, NULL);                                                          /* never leave it hidden */
    FreeVec(bg); FreeVec(src); FreeVec(tmp); FreeVec(out);
    if (scr) UnlockPubScreen(NULL, scr);
    if (p->wfx_BitMap) FreeBitMap(p->wfx_BitMap);
    FreeVec(p);
}

/* ---- CLOSE ---- */
struct Closing { struct Window *cv; LONG X, Y, W, H; UBYTE *snap; UBYTE *bg; struct Screen *scr; };

/* called while the closer is waiting for us: photograph + cover, then the caller replies */
static BOOL PrepareClose2(struct Window *win, struct Closing *c)
{
    struct Screen *scr; struct Layer *l; struct Rectangle b;
    if (boot_stage != BOOT_DONE || Exists("ENV:SanpOS/NoWinFx") || Exists("ENV:SanpOS/NoCloseFx")) return FALSE;
    if (!IsWindowVisible(win)) return FALSE;
    if (win->Flags & (WFLG_BORDERLESS | WFLG_BACKDROP | WFLG_GIMMEZEROZERO)) return FALSE;
    scr = win->WScreen; if (!scr) return FALSE;
    c->scr = scr; c->X = win->LeftEdge; c->Y = win->TopEdge; c->W = win->Width; c->H = win->Height;
    if (c->W < 120 || c->H < 70 || c->X < 0 || c->Y < 0 || c->X + c->W > scr->Width || c->Y + c->H > scr->Height || (long)c->W * c->H > MAXPIX || !MemOK(c->W, c->H)) return FALSE;
    { struct Screen *wb = LockPubScreen(NULL); BOOL same = (wb == scr); if (wb) UnlockPubScreen(NULL, wb); if (!same) return FALSE; }

    /* only a window nobody covers: anything in front of it that is not a borderless bar would show up in the shrinking photo */
    LockLayerInfo(&scr->LayerInfo);
    b.MinX = c->X; b.MinY = c->Y; b.MaxX = c->X + c->W - 1; b.MaxY = c->Y + c->H - 1;
    for (l = win->WLayer ? win->WLayer->front : NULL; l; l = l->front)
    {
        struct Window *ow = (struct Window *)l->Window;
        if (l->bounds.MaxX < b.MinX || l->bounds.MinX > b.MaxX || l->bounds.MaxY < b.MinY || l->bounds.MinY > b.MaxY) continue;
        if (ow && (ow->Flags & WFLG_BORDERLESS)) continue;
        UnlockLayerInfo(&scr->LayerInfo);
        return FALSE;
    }
    UnlockLayerInfo(&scr->LayerInfo);

    c->snap = (UBYTE *)AllocVec((ULONG)((size_t)c->W * c->H * 3), MEMF_ANY);
    if (!c->snap) return FALSE;
    ReadPixelArray(c->snap, 0, 0, c->W * 3, &scr->RastPort, c->X, c->Y, c->W, c->H, RECTFMT_RGB);
    c->cv = Cover(scr, c->X, c->Y, c->W, c->H);
    if (!c->cv) { FreeVec(c->snap); c->snap = NULL; return FALSE; }
    WritePixelArray(c->snap, 0, 0, c->W * 3, c->cv->RPort, 0, 0, c->W, c->H, RECTFMT_RGB);              /* the same pixels, right over the window */
    return TRUE;
}

static BOOL PrepareClose(struct Window *win, struct Closing *c)
{
    BOOL ok;
    memset(c, 0, sizeof *c);
    c->bg = CacheTake(win, win->LeftEdge, win->TopEdge, win->Width, win->Height);      /* what was behind it, if it has not moved */
    ok = PrepareClose2(win, c);
    if (!ok && c->bg) { FreeVec(c->bg); c->bg = NULL; }
    return ok;
}

/* the closer already got its reply and is closing the real window behind the cover */
static void PlayClose(struct Closing *c)
{
    LONG ms = LenMs() * 85 / 100, W = c->W, H = c->H; ULONG t0 = Ms();
    UBYTE *scaled = (UBYTE *)AllocVec((ULONG)((size_t)W * H * 3), MEMF_ANY), *out = c->bg ? (UBYTE *)AllocVec((ULONG)((size_t)W * H * 3), MEMF_ANY) : NULL;
    if (scaled && (!c->bg || out))
    {
        for (;;)
        {
            ULONG el = Ms() - t0; float t = (float)el / (float)ms, e = t * t;
            LONG sw, sh, ox, oy;
            if (el >= (ULONG)ms) break;
            sw = (LONG)(W * (1.0f - 0.04f * e)); sh = (LONG)(H * (1.0f - 0.04f * e)); ox = (W - sw) / 2; oy = (H - sh) / 2;
            if (sw < 8 || sh < 8 || !Scale(c->snap, W, H, scaled, sw, sh)) break;
            if (c->bg)
            {   /* fade into what was behind the window: the whole cover is redrawn, nothing is reshaped, nothing flickers */
                int a = (int)((1.0f - e) * 1024.0f); LONG y, x;
                memcpy(out, c->bg, (size_t)W * H * 3);
                for (y = 0; y < sh; y++)
                {
                    const UBYTE *s0 = scaled + (size_t)y * sw * 3; UBYTE *d0 = out + ((size_t)(oy + y) * W + ox) * 3;
                    for (x = 0; x < sw * 3; x++) d0[x] = (UBYTE)((d0[x] * (1024 - a) + s0[x] * a) >> 10);
                }
                WritePixelArray(out, 0, 0, W * 3, c->cv->RPort, 0, 0, W, H, RECTFMT_RGB);
            }
            else
            {   /* background unknown: shrink the cover and let the live screen show around it */
                SetShape(c->cv, ox, oy, sw, sh);
                WritePixelArray(scaled, 0, 0, sw * 3, c->cv->RPort, ox, oy, sw, sh, RECTFMT_RGB);
            }
            WaitTOF();
        }
    }
    FreeVec(scaled); FreeVec(out);
    CloseCover(c->cv);
    FreeVec(c->snap); FreeVec(c->bg);
}

/* ---- two processes ----
   H (handler): replies to every BEFORE_CLOSEWINDOW at once, never closes a window, never touches the notify list.
   P (player):  open pictures, diagnostics, and plays the close animations that H hands over. */
struct Job { struct Message msg; struct Closing c; };
static struct Task *hTask = NULL;
static volatile BOOL hDone = TRUE;
static struct MsgPort *jobPort = NULL;
static volatile BOOL hReady = FALSE;

static void HTask(void)
{
    struct MsgPort *port = CreateMsgPort(); APTR h = NULL;
    if (port) h = StartScreenNotifyTags(SNA_Notify, SNOTIFY_WAIT_REPLY | SNOTIFY_BEFORE_CLOSEWINDOW, SNA_MsgPort, (IPTR)port, SNA_Priority, 0, TAG_END);
    FxLog("handler started: port=%p notify=%p", port, h);
    hReady = TRUE;
    if (h)
    {
        ULONG sig = 1UL << port->mp_SigBit;
        while (!wb_quit)
        {
            struct ScreenNotifyMessage *m; ULONG got = Wait(sig | SIGBREAKF_CTRL_C);
            if (got & SIGBREAKF_CTRL_C) break;
            while ((m = (struct ScreenNotifyMessage *)GetMsg(port)))
            {
                struct Window *w = (struct Window *)m->snm_Object;
                struct Job *j = NULL;
                if (m->snm_Class == SNOTIFY_BEFORE_CLOSEWINDOW && !CovIs(w) && jobPort && (j = (struct Job *)AllocVec(sizeof *j, MEMF_CLEAR)))
                {
                    if (!PrepareClose(w, &j->c)) { FreeVec(j); j = NULL; FxLog("close skipped"); }
                }
                ReplyMsg((struct Message *)m);                       /* the closer goes on; nothing below can block it */
                if (j) PutMsg(jobPort, &j->msg);
            }
        }
        EndScreenNotify(h);
    }
    if (port)
    {
        struct Message *m; while ((m = GetMsg(port))) ReplyMsg(m);
        DeleteMsgPort(port);
    }
    hDone = TRUE;
}

static void Task(void)
{
    ULONG sig;
    LayersBase = OpenLibrary((CONST_STRPTR)"layers.library", 0);
    fxPort = CreateMsgPort();
    jobPort = CreateMsgPort();
    if (LayersBase && fxPort && jobPort)
    {
        hOpen = StartScreenNotifyTags(SNA_Notify, SNOTIFY_WINDOWFX, SNA_MsgPort, (IPTR)fxPort, SNA_Priority, 0, TAG_END);
        hDone = FALSE; hReady = FALSE;
        { struct Process *pr = CreateNewProcTags(NP_Entry, (IPTR)HTask, NP_Name, (IPTR)"SanpOS WinFx Handler", NP_StackSize, 32768, NP_Cli, FALSE, TAG_DONE);
          hTask = pr ? (struct Task *)pr : NULL; if (!pr) hDone = TRUE; }
    }
    FxLog("started: layers=%p port=%p open-notify=%p handler=%p", LayersBase, fxPort, hOpen, hTask);
    sig = 1UL << (fxPort ? fxPort->mp_SigBit : 0);
    while (fxPort && hOpen && !wb_quit)
    {
        struct ScreenNotifyMessage *m; struct Job *j; ULONG got = Wait(sig | (1UL << jobPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (got & SIGBREAKF_CTRL_C) break;
        while ((j = (struct Job *)GetMsg(jobPort)))
        {
            PlayClose(&j->c); FxLog("close played"); FreeVec(j);
        }
        while ((m = (struct ScreenNotifyMessage *)GetMsg(fxPort)))
        {
            if (m->snm_Class == SNOTIFY_WINDOWFX && m->snm_Code)
            {
                IPTR d = (IPTR)m->snm_Object;                                   /* a window the kernel left alone: say why */
                FxLog("kernel skipped a window: reason=%lu type=%lu w=%lu h=%lu flags=%08lx", (unsigned long)(m->snm_Code & 0xFF), (unsigned long)(m->snm_Code >> 8),
                      (unsigned long)((d >> 16) & 0xFFFF), (unsigned long)(d & 0xFFFF), (unsigned long)(d >> 32));
                ReplyMsg((struct Message *)m);
            }
            else if (m->snm_Class == SNOTIFY_WINDOWFX)
            {
                struct WinFxPic *p = (struct WinFxPic *)m->snm_Object;
                ReplyMsg((struct Message *)m);
                if (boot_stage != BOOT_DONE) { ShowWindow(p->wfx_Window, NULL); if (p->wfx_BitMap) FreeBitMap(p->wfx_BitMap); FreeVec(p); }
                else PlayOpen(p);
            }
            else ReplyMsg((struct Message *)m);
        }
    }
    if (hOpen) { EndScreenNotify(hOpen); hOpen = NULL; }          /* the kernel reveals any window still waiting */
    if (hTask) { int n = 0; Signal(hTask, SIGBREAKF_CTRL_C); while (!hDone && n++ < 100) Delay(5); hTask = NULL; }
    if (jobPort)
    {
        struct Job *j;                                              /* covers handed over but never played: close them */
        while ((j = (struct Job *)GetMsg(jobPort))) { CloseCover(j->c.cv); FreeVec(j->c.snap); FreeVec(j->c.bg); FreeVec(j); }
        DeleteMsgPort(jobPort); jobPort = NULL;
    }
    if (fxPort)
    {
        struct Message *m;
        while ((m = GetMsg(fxPort)))
        {
            struct ScreenNotifyMessage *sm = (struct ScreenNotifyMessage *)m;
            if (sm->snm_Class == SNOTIFY_WINDOWFX && !sm->snm_Code) { struct WinFxPic *p = (struct WinFxPic *)sm->snm_Object; ShowWindow(p->wfx_Window, NULL); if (p->wfx_BitMap) FreeBitMap(p->wfx_BitMap); FreeVec(p); }
            ReplyMsg(m);
        }
        DeleteMsgPort(fxPort); fxPort = NULL;
    }
    { int i; for (i = 0; i < NBG; i++) { FreeVec(bgc[i].px); bgc[i].px = NULL; bgc[i].win = NULL; } }
    FreeVec(colI); FreeVec(colW); colI = colW = NULL;
    if (LayersBase) CloseLibrary(LayersBase);
    fxDone = TRUE;
}

void Fx_Start(void)
{
    if (Exists("ENV:SanpOS/NoWinFx")) { fxDone = TRUE; return; }
    fxDone = FALSE;
    { struct Process *pr = CreateNewProcTags(NP_Entry, (IPTR)Task, NP_Name, (IPTR)"SanpOS WinFx", NP_StackSize, 65536, NP_Cli, FALSE, TAG_DONE);
      fxTask = pr ? (struct Task *)pr : NULL; if (!pr) fxDone = TRUE; }
}

void Fx_Stop(void)
{
    ULONG n = 0;
    if (!fxTask) return;
    Signal(fxTask, SIGBREAKF_CTRL_C);
    while (!fxDone && n++ < 100) Delay(5);
}

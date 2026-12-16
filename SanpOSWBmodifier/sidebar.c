/*
 * sidebar.c - the optional SECOND launcher: a free-floating frosted-glass bar on the right edge of the screen,
 * icons stacked top to bottom.  It is completely separate from the normal launcher:
 *   - its own prefs file   ENV:Iconbar2.prefs  (+ ENVARC:)   - its own settings window (sideprefs.c)
 *   - its own look: size, spacing, margin, corners, blur, tint, shadow, position, auto-hide
 * It always runs as a (sleeping) process; "@ENABLED=1" in the prefs file makes it appear, so it can be switched
 * on and off live from the bar's right-click menu or from the settings window.
 * Programs and drawers are both just paths: a click does OpenWorkbenchObject().
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <devices/inputevent.h>
#include <utility/tagitem.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/workbench.h>
#include <workbench/workbench.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "wbmod.h"
#include "glass.h"
#include "icon64.h"
#include "drawerpop.h"
#include "mmenu.h"
#include "editmode.h"
#include <intuition/intuitionbase.h>

#define SP_ENV     "ENV:Iconbar2.prefs"
#define SP_ENVARC  "ENVARC:Iconbar2.prefs"
#define MAXI  40
#define PATHL 256
#define TICK_MS 200
#define THIN  6                                   /* width of the strip an auto-hidden bar leaves on the screen */

struct SItem { char path[PATHL]; char label[40]; };

struct SSet {                                      /* the settings (same keys as the settings window writes) */
    LONG enabled, size, gap, pad, margin, corner, blur, tint, shadow, valign, autohide;
    ULONG color;
};

static struct SSet S;
static struct SItem it[MAXI];
static unsigned char *px0[MAXI], *px1[MAXI];
static int nIt = 0;

static struct Screen *scr = NULL;
static struct Window *win = NULL;
static unsigned char *glassBuf = NULL, *work = NULL;
static LONG rx, ry, rw, rh;                        /* the captured region (pill + shadow margin), screen coordinates */
static LONG pX, pY, pW, pH;                        /* the pill inside the region (region coordinates) */
static LONG sw0 = 0, sh0 = 0;
static LONG wx = 0, ww = 0;                        /* the window: left edge and width (thin when auto-hidden) */
static BOOL expanded = TRUE, lightBar = FALSE;
static LONG hover = -1, pressed = -1;
static int outTicks = 0;
/* "Add or remove programs": a small x on every icon, a + tile after the last one; a click on the Workbench ends it */
static BOOL edit = FALSE, editBusy = FALSE;
static ULONG editStamp = 0;
static unsigned char *plus0 = NULL, *plus1 = NULL;

/* ---------------------------------------------------------------- prefs */
static void DefaultSet(void)
{
    S.enabled = 0; S.size = 48; S.gap = 8; S.pad = 12; S.margin = 12; S.corner = 24; S.blur = 22; S.tint = 8;
    S.shadow = 40; S.valign = 0; S.autohide = 0; S.color = 0xFFFFFF;
}

static void trimnl(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ')) s[--n] = 0;
}

static LONG Cl(LONG v, LONG lo, LONG hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void Setting(char *s)
{
    char *v = strchr(s, '=');
    LONG n;
    if (!v) return;
    *v++ = 0; n = atoi(v);
    if      (!strcmp(s, "ENABLED"))   S.enabled = n ? 1 : 0;
    else if (!strcmp(s, "SIZE"))      S.size = Cl(n, 24, 96);
    else if (!strcmp(s, "GAP"))       S.gap = Cl(n, 0, 40);
    else if (!strcmp(s, "PAD"))       S.pad = Cl(n, 0, 40);
    else if (!strcmp(s, "MARGIN"))    S.margin = Cl(n, 0, 80);
    else if (!strcmp(s, "CORNER"))    S.corner = Cl(n, 0, 60);
    else if (!strcmp(s, "BLUR"))      S.blur = Cl(n, 0, 60);
    else if (!strcmp(s, "TINT"))      S.tint = Cl(n, 0, 100);
    else if (!strcmp(s, "SHADOW"))    S.shadow = Cl(n, 0, 100);
    else if (!strcmp(s, "VALIGN"))    S.valign = 0;
    else if (!strcmp(s, "AUTOHIDE"))  S.autohide = n ? 1 : 0;
    else if (!strcmp(s, "TINTCOLOR")) S.color = (ULONG)strtoul(v, NULL, 16);
}

static BPTR OpenPrefs(void)
{
    BPTR f = Open((STRPTR)SP_ENV, MODE_OLDFILE);
    if (!f) f = Open((STRPTR)SP_ENVARC, MODE_OLDFILE);
    return f;
}

static void LoadPrefs(void)
{
    BPTR f;
    char line[PATHL + 64];
    DefaultSet();
    nIt = 0;
    f = OpenPrefs();
    if (!f) return;
    if (FGets(f, (STRPTR)line, sizeof(line)))
    {
        while (nIt < MAXI && FGets(f, (STRPTR)line, sizeof(line)))
        {
            char *semi;
            trimnl(line);
            if (!line[0]) continue;
            if (line[0] == '@') { Setting(line + 1); continue; }
            memset(&it[nIt], 0, sizeof(it[nIt]));
            semi = strchr(line, ';');
            if (semi) { *semi = 0; strncpy(it[nIt].label, semi + 1, 39); }
            strncpy(it[nIt].path, line, PATHL - 1);
            nIt++;
        }
    }
    Close(f);
}

/* the date stamp of the prefs file, to notice changes */
static ULONG Stamp(void)
{
    ULONG v = 0;
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    BPTR l;
    if (!fib) return 0;
    l = Lock((STRPTR)SP_ENV, SHARED_LOCK);
    if (l)
    {
        if (Examine(l, fib)) v = (ULONG)fib->fib_Date.ds_Days * 2000003UL + (ULONG)fib->fib_Date.ds_Minute * 3001UL + (ULONG)fib->fib_Date.ds_Tick + (ULONG)fib->fib_Size * 7UL + 1;
        UnLock(l);
    }
    FreeDosObject(DOS_FIB, fib);
    return v;
}

/* ---- on / off, used by the bar menu and the settings window */
static BOOL Exists(const char *p)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    if (!l) return FALSE;
    UnLock(l);
    return TRUE;
}

BOOL Side_GetEnabled(void)                          /* read-only scan: safe to call from the other processes */
{
    BOOL on = FALSE;
    char line[PATHL + 64];
    BPTR f = OpenPrefs();
    if (!f) return FALSE;
    if (FGets(f, (STRPTR)line, sizeof(line)))
        while (FGets(f, (STRPTR)line, sizeof(line)))
            if (!strncmp(line, "@ENABLED=", 9)) { on = atoi(line + 9) != 0; break; }
    Close(f);
    return on;
}

void Side_SetEnabled(BOOL on)
{
    static const char *cand[] = { "SYS:Tools/CLine", "SYS:System/CLine", "SYS:Utilities/CLine", "SYS:Tools/Variables", "SYS:Utilities/SysMon", "SYS:Tools/SysMon",
                                  "SYS:Tools/DirectorySurfer", "SYS:Prefs/Prefs", "SYS:Tools/Edit", "SYS:Utilities/Edit", "SYS:Tools/Guru", "SYS:Utilities/Clock", "SYS:System/Shell", NULL };   /* the power-user set; what is not installed is left out */
    BPTR f;
    char line[PATHL + 64];
    static char keepLine[MAXI + 8][PATHL + 64];
    int n = 0, i;
    BOOL any = FALSE;

    f = OpenPrefs();
    if (f)
    {
        if (FGets(f, (STRPTR)line, sizeof(line)))
            while (n < MAXI + 8 && FGets(f, (STRPTR)line, sizeof(line)))
            {
                trimnl(line);
                if (!line[0]) continue;
                if (!strncmp(line, "@ENABLED=", 9)) continue;
                strncpy(keepLine[n], line, sizeof(keepLine[n]) - 1); keepLine[n][sizeof(keepLine[n]) - 1] = 0;
                if (keepLine[n][0] != '@') any = TRUE;
                n++;
            }
        Close(f);
    }
    if (!any && on)                                /* first time: start with the programs that exist on this system */
        for (i = 0; cand[i] && n < MAXI; i++)
            if (Exists(cand[i])) { strncpy(keepLine[n], cand[i], sizeof(keepLine[n]) - 1); keepLine[n][sizeof(keepLine[n]) - 1] = 0; n++; }
    for (i = 0; i < 2; i++)
    {
        int k;
        f = Open((STRPTR)(i ? SP_ENVARC : SP_ENV), MODE_NEWFILE);
        if (!f) continue;
        FPuts(f, (STRPTR)"BOING_PREFS\n");
        snprintf(line, sizeof(line), "@ENABLED=%d\n", on ? 1 : 0);
        FPuts(f, (STRPTR)line);
        for (k = 0; k < n; k++) { FPuts(f, (STRPTR)keepLine[k]); FPuts(f, (STRPTR)"\n"); }
        Close(f);
    }
}

/* change one "@KEY=value" line of the prefs file (both copies), everything else stays; the bar notices the new date stamp and redraws */
static void Side_SetKey(const char *key, int val)
{
    BPTR f;
    char line[PATHL + 64], tag[24];
    static char keepLine[MAXI + 8][PATHL + 64];
    int n = 0, i;
    snprintf(tag, sizeof(tag), "@%s=", key);
    f = OpenPrefs();
    if (f)
    {
        if (FGets(f, (STRPTR)line, sizeof(line)))
            while (n < MAXI + 8 && FGets(f, (STRPTR)line, sizeof(line)))
            {
                trimnl(line);
                if (!line[0]) continue;
                if (!strncmp(line, tag, strlen(tag))) continue;
                strncpy(keepLine[n], line, sizeof(keepLine[n]) - 1); keepLine[n][sizeof(keepLine[n]) - 1] = 0;
                n++;
            }
        Close(f);
    }
    for (i = 0; i < 2; i++)
    {
        int k;
        f = Open((STRPTR)(i ? SP_ENVARC : SP_ENV), MODE_NEWFILE);
        if (!f) continue;
        FPuts(f, (STRPTR)"BOING_PREFS\n");
        snprintf(line, sizeof(line), "%s%d\n", tag, val);
        FPuts(f, (STRPTR)line);
        for (k = 0; k < n; k++) { FPuts(f, (STRPTR)keepLine[k]); FPuts(f, (STRPTR)"\n"); }
        Close(f);
    }
}

/* ---------------------------------------------------------------- icons */
static void FreeIcons(void)
{
    int i;
    Icon64_Free(plus0); Icon64_Free(plus1); plus0 = plus1 = NULL;
    for (i = 0; i < MAXI; i++) { Icon64_Free(px0[i]); Icon64_Free(px1[i]); px0[i] = px1[i] = NULL; }
}

static void LoadIcons(LONG box)
{
    int i, k = 0;
    FreeIcons();
    for (i = 0; i < nIt; i++)
    {
        struct DiskObject *d = GetIconTags((STRPTR)it[i].path, ICONGETA_RemapIcon, FALSE, TAG_DONE);
        if (!d) continue;                          /* a program with no icon is left out */
        IconControl(d, ICONCTRLA_SetNewIconsSupport, TRUE, TAG_END);
        LayoutIcon(d, scr, NULL);
        px0[k] = Icon64_Make(d, scr, 0, (int)box);
        px1[k] = Icon64_Make(d, scr, 1, (int)box);
        FreeDiskObject(d);
        if (!px0[k]) { Icon64_Free(px1[k]); px1[k] = NULL; continue; }
        if (edit) { Edit_Badge(px0[k], (int)box); if (px1[k]) Edit_Badge(px1[k], (int)box); }
        if (k != i) it[k] = it[i];
        k++;
    }
    nIt = k;
    if (edit && nIt < MAXI) { plus0 = Edit_PlusTile((int)box, 0); plus1 = Edit_PlusTile((int)box, 1); }
}

/* ---------------------------------------------------------------- drawing */
static float RRDist(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0;
    float m = qx > qy ? qx : qy;
    return sqrtf(ax * ax + ay * ay) + (m < 0 ? m : 0) - r;
}

static BOOL PlusOn(void) { return edit && nIt < MAXI && plus0 != NULL; }
static LONG Slots(void) { LONG n = nIt + (PlusOn() ? 1 : 0); return n > 0 ? n : 1; }

static void Geometry(void)
{
    LONG n = Slots(), topOff = scr->BarHeight + 1, avail, SH = S.shadow > 0 ? 18 : 0, x1, y1;
    LONG size = S.size;
    avail = scr->Height - topOff - 2 * 12;
    pW = size + 2 * S.pad;
    pH = n * size + (n - 1) * S.gap + 2 * S.pad;
    while (pH > avail && size > 20) { size -= 2; pH = n * size + (n - 1) * S.gap + 2 * S.pad; }
    pW = size + 2 * S.pad;
    S.size = size;
    {
        LONG px = scr->Width - S.margin - pW, py;
        py = topOff + (scr->Height - topOff - pH) / 2;                  /* always centred on the right edge */
        if (py < topOff + 4) py = topOff + 4;
        rx = px - SH; ry = py - SH; x1 = px + pW + SH; y1 = py + pH + SH;
        if (rx < 0) rx = 0;
        if (ry < 0) ry = 0;
        if (x1 > scr->Width) x1 = scr->Width;
        if (y1 > scr->Height) y1 = scr->Height;
        rw = x1 - rx; rh = y1 - ry;
        pX = px - rx; pY = py - ry;
    }
}

static void BuildGlass(void)
{
    LONG x, y, SH = S.shadow > 0 ? 18 : 0, sr = 0, sg = 0, sb = 0, cnt = 0;
    float cr = (float)S.corner, hw = pW / 2.0f, hh = pH / 2.0f, cx = pX + hw, cy = pY + hh;
    if (glassBuf) { FreeVec(glassBuf); glassBuf = NULL; }
    if (work) { FreeVec(work); work = NULL; }
    glassBuf = (unsigned char *)AllocVec((ULONG)(rw * rh * 3), MEMF_ANY);
    work = (unsigned char *)AllocVec((ULONG)(rw * rh * 3), MEMF_ANY);
    if (!glassBuf || !work) return;
    if (!Wall_Read(glassBuf, scr, rx, ry, rw, rh)) ReadPixelArray(glassBuf, 0, 0, (ULONG)(rw * 3), &scr->RastPort, rx, ry, (ULONG)rw, (ULONG)rh, RECTFMT_RGB);
    if (cr > hw) cr = hw;
    glass_set_tint((int)((S.color >> 16) & 255), (int)((S.color >> 8) & 255), (int)(S.color & 255), (int)S.tint);
    glass_set_edges(0, 0); glass_set_noblur(S.blur <= 0); glass_set_full(1);
    blur_bar_rgb_ex(glassBuf, (int)rw, (int)rh, (int)pX, (int)pY, (int)pW, (int)pH, (int)S.corner, (int)S.blur, 0);
    glass_set_full(0); glass_set_noblur(0);
    if (SH > 0)                                    /* soft shadow outside the pill */
        for (y = 0; y < rh; y++)
            for (x = 0; x < rw; x++)
            {
                float d = RRDist(x + 0.5f, y + 0.5f, cx, cy + 3.0f, hw, hh, cr);
                if (d > 0.5f && d < SH)
                {
                    float t = 1.0f - d / SH, a = t * t * (S.shadow / 100.0f) * 0.6f;
                    unsigned char *p = glassBuf + ((size_t)y * rw + x) * 3;
                    p[0] = (unsigned char)(p[0] * (1.0f - a)); p[1] = (unsigned char)(p[1] * (1.0f - a)); p[2] = (unsigned char)(p[2] * (1.0f - a));
                }
            }
    for (y = pY + 4; y < pY + pH - 4; y += 4)
        for (x = pX + 4; x < pX + pW - 4; x += 4)
        {
            unsigned char *p = glassBuf + ((size_t)y * rw + x) * 3;
            sr += p[0]; sg += p[1]; sb += p[2]; cnt++;
        }
    if (cnt) lightBar = ((sr * 30 + sg * 59 + sb * 11) / (100 * cnt)) > 135;
}

static void Blend(unsigned char *dst, const unsigned char *src, LONG sz, LONG x0, LONG y0)
{
    LONG r, c;
    for (r = 0; r < sz; r++)
    {
        LONG yy = y0 + r;
        if (yy < 0 || yy >= rh) continue;
        for (c = 0; c < sz; c++)
        {
            LONG xx = x0 + c;
            const unsigned char *s = src + ((size_t)r * sz + c) * 4;
            unsigned char *d;
            int a = s[3];
            if (!a || xx < 0 || xx >= rw) continue;
            d = dst + ((size_t)yy * rw + xx) * 3;
            d[0] = (unsigned char)((d[0] * (255 - a) + s[0] * a) / 255);
            d[1] = (unsigned char)((d[1] * (255 - a) + s[1] * a) / 255);
            d[2] = (unsigned char)((d[2] * (255 - a) + s[2] * a) / 255);
        }
    }
}

static void SlotXY(int i, LONG *x, LONG *y)
{
    *x = pX + S.pad;
    *y = pY + S.pad + i * (S.size + S.gap);
}

static void ComposeWork(void)                       /* the pill with its icons, into work */
{
    int i;
    memcpy(work, glassBuf, (size_t)rw * rh * 3);
    if (nIt == 0 && !edit)                         /* nothing on the bar yet: a "+" that opens the settings */
    {
        LONG x, y, a = S.size / 2, t = 3, cx2, cy2, r, c;
        SlotXY(0, &x, &y);
        cx2 = x + S.size / 2; cy2 = y + S.size / 2;
        for (r = -a / 2; r <= a / 2; r++)
            for (c = -t / 2; c <= t / 2; c++)
            {
                LONG k;
                for (k = 0; k < 2; k++)
                {
                    LONG xx = k ? cx2 + r : cx2 + c, yy = k ? cy2 + c : cy2 + r;
                    unsigned char *d = work + ((size_t)yy * rw + xx) * 3;
                    d[0] = (unsigned char)(lightBar ? 40 : 240); d[1] = d[0]; d[2] = d[0];
                }
            }
    }
    for (i = 0; i < nIt; i++)
    {
        LONG x, y;
        const unsigned char *p = px0[i];
        SlotXY(i, &x, &y);
        if (i == hover)
        {
            DP_Blend(work, rw, rh, x - 5, y - 5, S.size + 10, S.size + 10, (S.size + 10) * 0.28f, lightBar ? -0.17f : 0.20f);
            if (px1[i]) p = px1[i];
            if (pressed == i) { x += 1; y += 1; }
        }
        Blend(work, p, S.size, x, y);
    }
    if (PlusOn())
    {
        LONG x, y; const unsigned char *p = plus0;
        SlotXY(nIt, &x, &y);
        if (hover == nIt)
        {
            DP_Blend(work, rw, rh, x - 5, y - 5, S.size + 10, S.size + 10, (S.size + 10) * 0.28f, lightBar ? -0.17f : 0.20f);
            if (plus1) p = plus1;
            if (pressed == nIt) { x += 1; y += 1; }
        }
        Blend(work, p, S.size, x, y);
    }
}

static void Redraw(void)
{
    if (!win || !glassBuf || !work) return;
    if (!expanded)
    {
        LONG sx = wx - rx;
        WritePixelArray(glassBuf, (UWORD)sx, 0, (UWORD)(rw * 3), win->RPort, 0, 0, (UWORD)ww, (UWORD)rh, RECTFMT_RGB);
        return;
    }
    ComposeWork();
    WritePixelArray(work, 0, 0, (UWORD)(rw * 3), win->RPort, 0, 0, (UWORD)rw, (UWORD)rh, RECTFMT_RGB);
}


/* ---------------------------------------------------------------- slide-in animation */
static float cl01f(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }
static float BackOut(float t) { float c1 = 1.1f, c3 = c1 + 1.0f; t -= 1.0f; return 1.0f + c3 * t * t * t + c1 * t * t; }

/* the pill glides in from the right edge (needs the screen as it is now, so call it before the window is open) */
static void PlayIn(void)
{
    LONG ew = scr->Width - rx, x, y, f, N = 14;
    unsigned char *bg, *fr;
    struct Window *aw;
    float hw = pW / 2.0f, hh = pH / 2.0f, cx = pX + hw, cy = pY + hh, cr = (float)S.corner, travel;
    if (ew <= rw || !glassBuf || !work) return;
    bg = (unsigned char *)AllocVec((ULONG)(ew * rh * 3), MEMF_ANY);
    fr = (unsigned char *)AllocVec((ULONG)(ew * rh * 3), MEMF_ANY);
    if (!bg || !fr) { if (bg) FreeVec(bg); if (fr) FreeVec(fr); return; }
    if (!Wall_Read(bg, scr, rx, ry, ew, rh)) ReadPixelArray(bg, 0, 0, (ULONG)(ew * 3), &scr->RastPort, rx, ry, (ULONG)ew, (ULONG)rh, RECTFMT_RGB);
    expanded = TRUE; hover = pressed = -1;
    ComposeWork();
    if (cr > hw) cr = hw;
    travel = (float)(ew - pX + 8);
    aw = OpenWindowTags(NULL, WA_Left, rx, WA_Top, ry, WA_Width, ew, WA_Height, rh,
        WA_Borderless, TRUE, WA_Activate, FALSE, WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, TAG_DONE);
    if (aw)
    {
        for (f = 1; f <= N; f++)
        {
            float t = (float)f / N, e = BackOut(t), a = cl01f(t * 2.2f);
            LONG dx = (LONG)(travel * (1.0f - e));
            memcpy(fr, bg, (size_t)ew * rh * 3);
            for (y = 0; y < rh; y++)
                for (x = 0; x < ew; x++)
                {
                    LONG sx = x - dx;
                    size_t o, so;
                    float d, c;
                    int k;
                    if (sx < 0 || sx >= rw) continue;
                    o = ((size_t)y * ew + x) * 3; so = ((size_t)y * rw + sx) * 3;
                    d = RRDist(sx + 0.5f, y + 0.5f, cx, cy, hw, hh, cr);
                    c = d < 0.5f ? (d > -0.5f ? 0.5f - d : 1.0f) : 0.0f;
                    if (c > 0)
                        for (k = 0; k < 3; k++) fr[o + k] = (unsigned char)(bg[o + k] + (work[so + k] - bg[o + k]) * c * a);
                    else
                        for (k = 0; k < 3; k++)                 /* the shadow: how much the screen darkened there */
                        {
                            int v = bg[o + k] + (int)((glassBuf[so + k] - ((sx < rw) ? bg[((size_t)y * ew + sx) * 3 + k] : 0)) * a);
                            fr[o + k] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
                        }
                }
            WritePixelArray(fr, 0, 0, (UWORD)(ew * 3), aw->RPort, 0, 0, (UWORD)ew, (UWORD)rh, RECTFMT_RGB);
            WaitTOF();
        }
        CloseWindow(aw);
    }
    FreeVec(bg); FreeVec(fr);
}

/* ---------------------------------------------------------------- window */
static void CloseWin(void)
{
    if (win) { CloseWindow(win); win = NULL; }
}

static BOOL OpenWin(BOOL full)
{
    LONG left;
    CloseWin();
    if (!glassBuf) return FALSE;
    expanded = full;
    if (full) { wx = rx; ww = rw; }
    else { wx = rx + pX + pW - THIN; ww = rx + rw - wx; }   /* the thin strip: the right edge of the pill + its shadow margin */
    left = wx;
    win = OpenWindowTags(NULL,
        WA_Left, left, WA_Top, ry, WA_Width, ww, WA_Height, rh,
        WA_Borderless, TRUE, WA_Activate, edit ? TRUE : FALSE, WA_RMBTrap, TRUE,
        WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW | IDCMP_RAWKEY,
        WA_ReportMouse, TRUE,
        TAG_DONE);
    if (!win) return FALSE;
    Redraw();
    return TRUE;
}

static void Teardown(void)
{
    CloseWin();
    if (glassBuf) { FreeVec(glassBuf); glassBuf = NULL; }
    if (work) { FreeVec(work); work = NULL; }
    FreeIcons();
    if (scr) { UnlockPubScreen(NULL, scr); scr = NULL; }
    hover = pressed = -1;
}

/* (re)read the prefs and show or hide the bar */
static void Reload(void)
{
    BOOL had = (win != NULL);
    Teardown();
    LoadPrefs();
    if (!S.enabled) { edit = FALSE; return; }
    scr = LockPubScreen(NULL);
    if (!scr) return;
    if (GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) < 15) { Teardown(); return; }   /* needs a hi/true-colour screen */
    sw0 = scr->Width; sh0 = scr->Height;
    Geometry();                                    /* sets S.size (it may shrink on a small screen) */
    LoadIcons(S.size);
    Geometry();                                    /* the number of icons may have changed */
    BuildGlass();
    outTicks = 0;
    if (!had && !S.autohide && !edit) PlayIn();            /* coming back or switched on: glide in */
    OpenWin(!S.autohide || edit);
    editStamp = Edit_Tenths();
}

/* ---------------------------------------------------------------- input */
static int HitTest(LONG mx, LONG my)               /* mx,my relative to the window */
{
    int i;
    LONG gx = mx + (wx - rx), gy = my;
    if (!expanded) return -1;
    if (nIt == 0 && !edit)
    {
        LONG x, y; SlotXY(0, &x, &y);
        return (gx >= x && gx < x + S.size && gy >= y && gy < y + S.size) ? -2 : -1;
    }
    for (i = 0; i < nIt + (PlusOn() ? 1 : 0); i++)
    {
        LONG x, y; SlotXY(i, &x, &y);
        if (gx >= x - S.gap / 2 && gx < x + S.size + S.gap / 2 && gy >= y - S.gap / 2 && gy < y + S.size + S.gap / 2 &&
            gx >= pX && gx < pX + pW)
            return i;
    }
    return -1;
}

static BOOL ClickedAway(void)
{
    struct Window *aw = ((struct IntuitionBase *)IntuitionBase)->ActiveWindow;
    if (editBusy || aw == win) return FALSE;                           /* a requester is open, or we are active again */
    if (Edit_Tenths() - editStamp < 8) return FALSE;                   /* a menu or requester just closed: stale message */
    return TRUE;
}

static void EditClick(int i, LONG mx, LONG my)                          /* mx,my relative to the window */
{
    LONG x, y, gx = mx + (wx - rx), gy = my;
    char path[PATHL];
    if (i < 0) return;
    if (i == nIt)                                                       /* the + : pick a program */
    {
        BOOL ok;
        editBusy = TRUE;
        ok = Edit_PickProgram(scr, path, sizeof(path));
        editBusy = FALSE;
        if (win) ActivateWindow(win);
        editStamp = Edit_Tenths();
        if (ok && Edit_PrefsAdd(SP_ENV, SP_ENVARC, path)) Reload();
        return;
    }
    if (i >= nIt) return;
    SlotXY(i, &x, &y);
    if (Edit_BadgeHit(gx - x, gy - y, (int)S.size))                     /* the x */
        if (Edit_PrefsRemove(SP_ENV, SP_ENVARC, it[i].path, 0)) Reload();
}

static void Launch(int i)
{
    BPTR old;
    if (i == -2) { App_Open(APP_SPREFS); return; }
    if (i < 0 || i >= nIt) return;
    {
        struct TagItem busy[2];
        busy[0].ti_Tag = WA_BusyPointer; busy[0].ti_Data = TRUE; busy[1].ti_Tag = TAG_DONE; busy[1].ti_Data = 0;
        SetWindowPointerA(win, busy);
    }
    old = CurrentDir(0);
    OpenWorkbenchObject((STRPTR)it[i].path, TAG_DONE);
    CurrentDir(old);
    Delay(20);
    if (win)
    {
        struct TagItem none[1];
        none[0].ti_Tag = TAG_DONE; none[0].ti_Data = 0;
        SetWindowPointerA(win, none);
    }
}

static void RightMenu(LONG mx, LONG my)
{
    struct MMItem m[16];
    int n = 0, id;
    m[n].label = "Side launcher"; m[n].id = 0; m[n].flags = MMF_HDR; n++;
    m[n].label = "Settings..."; m[n].id = 1; m[n].flags = 0; n++;
    m[n].label = "SanpOS Bar settings..."; m[n].id = 5; m[n].flags = 0; n++;
    m[n].label = edit ? "Done adding and removing" : "Add or remove programs"; m[n].id = 6; m[n].flags = 0; n++;
    m[n].label = ""; m[n].id = 0; m[n].flags = MMF_SEP; n++;
    m[n].label = "Hide when not in use"; m[n].id = 2; m[n].flags = S.autohide ? MMF_CHECK : 0; n++;
    m[n].label = "Small icons"; m[n].id = 10; m[n].flags = S.size <= 38 ? MMF_CHECK : 0; n++;
    m[n].label = "Medium icons"; m[n].id = 11; m[n].flags = (S.size > 38 && S.size <= 56) ? MMF_CHECK : 0; n++;
    m[n].label = "Large icons"; m[n].id = 12; m[n].flags = S.size > 56 ? MMF_CHECK : 0; n++;
    m[n].label = ""; m[n].id = 0; m[n].flags = MMF_SEP; n++;
    m[n].label = "Reload"; m[n].id = 3; m[n].flags = 0; n++;
    m[n].label = "Turn side launcher off"; m[n].id = 4; m[n].flags = 0; n++;
    id = MMenu_Run(scr, wx + mx, ry + my, m, n, NULL, NULL);
    if (id == 1) App_Open(APP_SPREFS);
    else if (id == 5) App_Open(APP_LPREFS);
    else if (id == 2) Side_SetKey("AUTOHIDE", S.autohide ? 0 : 1);
    else if (id == 10) Side_SetKey("SIZE", 32);
    else if (id == 11) Side_SetKey("SIZE", 48);
    else if (id == 12) Side_SetKey("SIZE", 64);
    else if (id == 3) Reload();
    else if (id == 6) edit = !edit, Reload();
    else if (id == 4) { edit = FALSE; Side_SetEnabled(FALSE); }
    editStamp = Edit_Tenths();
    if (edit && win) ActivateWindow(win);
}

static void HandleMsgs(void)
{
    struct IntuiMessage *msg;
    while (win && (msg = (struct IntuiMessage *)GetMsg(win->UserPort)))
    {
        ULONG cl = msg->Class; UWORD code = msg->Code; LONG mx = msg->MouseX, my = msg->MouseY;
        ReplyMsg((struct Message *)msg);
        outTicks = 0;
        if (cl == IDCMP_MOUSEMOVE)
        {
            if (!expanded) { OpenWin(TRUE); continue; }                       /* auto-hide: the strip was touched */
            { int h = HitTest(mx, my); if (h != hover) { hover = h; Redraw(); } }
        }
        else if (cl == IDCMP_INACTIVEWINDOW)
        {
            if (edit && ClickedAway()) { edit = FALSE; Reload(); }          /* a click on the Workbench ends the mode */
        }
        else if (cl == IDCMP_RAWKEY)
        {
            if (edit && code == 0x45) { edit = FALSE; Reload(); }           /* Esc */
        }
        else if (cl == IDCMP_MOUSEBUTTONS)
        {
            if (!expanded) { OpenWin(TRUE); continue; }
            if (code == SELECTDOWN) { pressed = HitTest(mx, my); hover = pressed; Redraw(); }
            else if (code == SELECTUP)
            {
                int h = HitTest(mx, my), p = pressed;
                pressed = -1; Redraw();
                if (p != -1 && h == p) { if (edit) EditClick(h, mx, my); else Launch(h); }
            }
            else if (code == MENUDOWN) RightMenu(mx, my);
        }
    }
}

static void Tick(void)
{
    LONG mx, my;
    if (!win || !scr) return;
    mx = scr->MouseX - wx; my = scr->MouseY - ry;
    if (mx < 0 || my < 0 || mx >= ww || my >= rh)
    {
        if (hover != -1 || pressed != -1) { hover = pressed = -1; Redraw(); }
        if (expanded && S.autohide && !edit && ++outTicks >= 4) { outTicks = 0; OpenWin(FALSE); }
    }
    else outTicks = 0;
}

/* ---------------------------------------------------------------- main loop */
int sidebar_main(void)
{
    struct MsgPort *tport = CreateMsgPort();
    struct timerequest *treq = NULL;
    ULONG sigs, stamp = Stamp(), tmask = 0, snMask = 0;
    int tickN = 0, pending = 0;
    LONG wstamp = Wall_Stamp();
    struct MsgPort *snPort = CreateMsgPort();
    APTR snHandle = NULL;
    BOOL run = TRUE;

    if (tport)
    {
        treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest));
        if (treq && OpenDevice((STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)treq, 0) == 0)
        {
            treq->tr_node.io_Command = TR_ADDREQUEST;
            treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = TICK_MS * 1000;
            SendIO((struct IORequest *)treq);
            tmask = 1UL << tport->mp_SigBit;
        }
        else { if (treq) DeleteIORequest((struct IORequest *)treq); treq = NULL; }
    }
    if (!treq) { if (tport) DeleteMsgPort(tport); return RETURN_FAIL; }

    pending = 12;                                  /* ~2.4 s: let Wanderer draw the wallpaper before the glass is captured */
    if (snPort)                                    /* Workbench screen reset (resolution change): step aside, come back after */
    {
        snHandle = StartScreenNotifyTags(SNA_Notify, SNOTIFY_WAIT_REPLY | SNOTIFY_BEFORE_CLOSEWB | SNOTIFY_AFTER_OPENWB,
                                         SNA_MsgPort, (IPTR)snPort, SNA_Priority, 0, TAG_END);
        if (snHandle) snMask = 1UL << snPort->mp_SigBit;
    }
    while (run)
    {
        ULONG wmask = win ? (1UL << win->UserPort->mp_SigBit) : 0;
        sigs = Wait(wmask | tmask | snMask | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) break;
        if (snMask && (sigs & snMask))
        {
            struct ScreenNotifyMessage *nm;
            while ((nm = (struct ScreenNotifyMessage *)GetMsg(snPort)))
            {
                if (nm->snm_Class == SNOTIFY_BEFORE_CLOSEWB) { Teardown(); pending = 0; }
                else if (nm->snm_Class == SNOTIFY_AFTER_OPENWB) pending = 10;        /* ~2 s: let the desktop draw its wallpaper first */
                ReplyMsg((struct Message *)nm);
            }
            continue;
        }
        if (sigs & wmask) HandleMsgs();
        if (sigs & tmask)
        {
            while (GetMsg(tport)) ;
            treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = TICK_MS * 1000;
            SendIO((struct IORequest *)treq);
            Tick();
            if (pending) { if (--pending == 0) { stamp = Stamp(); Reload(); } continue; }
            if (++tickN >= 5)                      /* once a second: did the prefs file or the screen change? */
            {
                ULONG st = Stamp();
                tickN = 0;
                LONG ws = Wall_Stamp();
                if (st != stamp || ws != wstamp) { stamp = st; wstamp = ws; Reload(); }
                else if (scr && (scr->Width != sw0 || scr->Height != sh0)) Reload();
            }
        }
        if (wb_quit) break;
    }
    if (snHandle) EndScreenNotify(snHandle);
    if (snPort) { struct Message *m; while ((m = GetMsg(snPort))) ReplyMsg(m); DeleteMsgPort(snPort); }
    Teardown();
    AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq);
    CloseDevice((struct IORequest *)treq); DeleteIORequest((struct IORequest *)treq); DeleteMsgPort(tport);
    return RETURN_OK;
}

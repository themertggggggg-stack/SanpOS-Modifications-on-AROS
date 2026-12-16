/* SanpOS Widgets - text-only desktop widgets on the Workbench: clock, calendar, system usage, disk usage, weather.
   They sit behind the windows, can be dragged anywhere (position is remembered), and draw black text on light wallpaper / white on dark.
   Opened from the SanpOS menu: "Add widgets to the Workbench". Settings: ENVARC:SanpOS/Widgets.cfg. Fonts: Open Sans Bold (Apache License 2.0). */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <dos/datetime.h>
#include <dos/var.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <devices/inputevent.h>
#include <utility/tagitem.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wbmod.h"
#include "glass.h"
#include "widgets_draw.h"

extern int Wg_FetchWeather(const char *loc);

#define CFG_ENV    "ENV:SanpOS/Widgets.cfg"
#define CFG_ARC    "ENVARC:SanpOS/Widgets.cfg"
#define WX_CACHE   "ENVARC:SanpOS/Weather.cache"
#define WX_PREFS   "ENVARC:SanpOS/Weather.prefs"

static const char *const KEYS[WK__N] = { "CLOCK", "CALENDAR", "SYSTEM", "DISK", "WEATHER" };
static const char *const TITLES[WK__N] = { "Clock", "Calendar", "System usage", "Disk usage", "Weather" };

struct Wd { BOOL on; LONG x, y; int w, h; struct Window *win; int fg; int nvol; int a; };   /* a: 0..255 fade-in opacity */
static BOOL doFade = FALSE; static LONG wallKey;
static struct Wd W[WK__N];
static struct Screen *scr;
static UBYTE *snap; static LONG sw, sh;               /* the Workbench as it looked before the widgets were opened */
static struct MsgPort *wport;
static WgData D;
static volatile BOOL wantPicker = FALSE, bootStart = TRUE;
static volatile LONG wxFetching = 0;
static ULONG wxStampKey = 0;

void Widgets_Show(void) { wantPicker = TRUE; bootStart = FALSE; App_Signal(APP_WIDGETS, SIGBREAKF_CTRL_E); }

/* ---------------------------------------------------------------- config */
static void LoadCfg(void)
{
    BPTR f = Open((CONST_STRPTR)CFG_ENV, MODE_OLDFILE); char line[96]; int k;
    if (!f) f = Open((CONST_STRPTR)CFG_ARC, MODE_OLDFILE);
    for (k = 0; k < WK__N; k++) { W[k].on = FALSE; W[k].x = W[k].y = -1; }
    D.firstMon = 0; D.hour24 = 0;
    if (!f) return;
    while (FGets(f, (STRPTR)line, sizeof line))
    {
        int n = (int)strlen(line), on = 0, x = -1, y = -1;
        while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (!strncmp(line, "FIRSTMON=", 9)) { D.firstMon = atoi(line + 9) != 0; continue; }
        for (k = 0; k < WK__N; k++)
        {
            size_t kl = strlen(KEYS[k]);
            if (!strncmp(line, KEYS[k], kl) && line[kl] == '=')
            {
                if (sscanf(line + kl + 1, "%d,%d,%d", &on, &x, &y) >= 1) { W[k].on = on != 0; W[k].x = x; W[k].y = y; }
                break;
            }
        }
    }
    Close(f);
}
static void WriteCfg(const char *name)
{
    BPTR f = Open((CONST_STRPTR)name, MODE_NEWFILE); char b[96]; int k;
    if (!f) return;
    for (k = 0; k < WK__N; k++) { snprintf(b, sizeof b, "%s=%d,%ld,%ld\n", KEYS[k], W[k].on ? 1 : 0, (long)W[k].x, (long)W[k].y); FPuts(f, (CONST_STRPTR)b); }
    snprintf(b, sizeof b, "FIRSTMON=%d\n", D.firstMon ? 1 : 0); FPuts(f, (CONST_STRPTR)b);
    Close(f);
}
static void SaveCfg(void)
{
    BPTR l = CreateDir((CONST_STRPTR)"ENV:SanpOS"); if (l) UnLock(l);
    l = CreateDir((CONST_STRPTR)"ENVARC:SanpOS"); if (l) UnLock(l);
    WriteCfg(CFG_ENV); WriteCfg(CFG_ARC);
}
static BOOL AnyOn(void) { int k; for (k = 0; k < WK__N; k++) if (W[k].on) return TRUE; return FALSE; }

static BOOL DarkMode(void)
{
    char m[16];
    return GetVar((CONST_STRPTR)"SanpOS/mode", (STRPTR)m, sizeof m, GVF_GLOBAL_ONLY) > 0 && (m[0] == 'd' || m[0] == 'D');
}

/* ---------------------------------------------------------------- data */
static void Civil(long z, int *y, int *m, int *d)
{
    long era, doe, yoe, doy, mp;
    z += 719468; era = (z >= 0 ? z : z - 146096) / 146097; doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365; *y = (int)(yoe + era * 400);
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100); mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1); *m = (int)(mp < 10 ? mp + 3 : mp - 9); if (*m <= 2) (*y)++;
}
static void ReadHour24(void)
{
    BPTR f = Open((CONST_STRPTR)"ENV:SanpOS/TopBar.cfg", MODE_OLDFILE); char line[64];
    if (!f) f = Open((CONST_STRPTR)"ENVARC:SanpOS/TopBar.cfg", MODE_OLDFILE);
    if (!f) return;
    while (FGets(f, (STRPTR)line, sizeof line)) if (!strncmp(line, "HOUR24=", 7)) D.hour24 = atoi(line + 7) != 0;
    Close(f);
}
static void RefreshTime(void)
{
    struct DateStamp ds; DateStamp(&ds);
    Civil((long)ds.ds_Days + 2922, &D.year, &D.mon, &D.day);
    D.hh = ds.ds_Minute / 60; D.mm = ds.ds_Minute % 60;
    D.dow = Wg_Dow(D.year, D.mon, D.day);
}
static long DaysOfStamp(const struct DateStamp *ds) { return (long)ds->ds_Days * 1440L + ds->ds_Minute; }
static void RefreshSys(void)
{
    ULONG tot = (ULONG)(AvailMem(MEMF_ANY | MEMF_TOTAL) / 1024), fre = (ULONG)(AvailMem(MEMF_ANY) / 1024);
    D.ramTotalKB = (long)tot; D.ramUsedKB = tot > fre ? (long)(tot - fre) : 0;
    {   /* "uptime": the RAM disk is created at boot */
        struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); BPTR l;
        D.uptimeMin = 0;
        if (fib && (l = Lock((CONST_STRPTR)"RAM:", ACCESS_READ)))
        {
            struct DateStamp now; DateStamp(&now);
            if (Examine(l, fib)) { long d = DaysOfStamp(&now) - DaysOfStamp(&fib->fib_Date); if (d > 0 && d < 60L * 1440L) D.uptimeMin = d; }
            UnLock(l);
        }
        if (fib) FreeDosObject(DOS_FIB, fib);
    }
}
static void AddVol(const char *name)
{
    struct InfoData *id; BPTR l; char path[40];
    if (D.nvol >= 4) return;
    snprintf(path, sizeof path, "%s:", name);
    id = (struct InfoData *)AllocVec(sizeof(struct InfoData), MEMF_CLEAR | MEMF_PUBLIC);
    if (!id) return;
    if ((l = Lock((CONST_STRPTR)path, ACCESS_READ)))
    {
        if (Info(l, id) && id->id_NumBlocks > 0 && id->id_DiskState != ID_WRITE_PROTECTED)
        {
            double bpb = (double)id->id_BytesPerBlock, gb = 1024.0 * 1024.0 * 1024.0;
            snprintf(D.vol[D.nvol].name, sizeof D.vol[D.nvol].name, "%s", path);
            D.vol[D.nvol].totGB = (double)id->id_NumBlocks * bpb / gb;
            D.vol[D.nvol].usedGB = (double)id->id_NumBlocksUsed * bpb / gb;
            D.nvol++;
        }
        UnLock(l);
    }
    FreeVec(id);
}
static void RefreshDisk(void)
{
    struct DosList *dl; char names[8][32]; int n = 0, i;
    D.nvol = 0;
    dl = LockDosList(LDF_VOLUMES | LDF_READ);
    while ((dl = NextDosEntry(dl, LDF_VOLUMES)) != NULL && n < 8)
    {
        const char *nm = (const char *)AROS_BSTR_ADDR(dl->dol_Name); int len = (int)AROS_BSTR_strlen(dl->dol_Name);
        if (nm && len > 0 && len < 30) { snprintf(names[n], sizeof names[n], "%.*s", len, nm); n++; }
    }
    UnLockDosList(LDF_VOLUMES | LDF_READ);
    for (i = 0; i < n; i++) if (!strcmp(names[i], "SYS")) AddVol(names[i]);                  /* SYS first, then the rest (CD-ROMs are write-protected and skipped) */
    for (i = 0; i < n; i++) if (strcmp(names[i], "SYS")) AddVol(names[i]);
}

/* weather: read what SanpOS Weather / the fetch process stored */
static int GetField(const char *from, const char *key, int viaValue, char *out, int max)
{
    char k[48]; const char *p, *q; int n = 0;
    snprintf(k, sizeof k, "\"%s\"", key);
    p = strstr(from, k); if (!p) return 0;
    p += strlen(k);
    if (viaValue) { p = strstr(p, "\"value\""); if (!p) return 0; p += 7; }
    p = strchr(p, ':'); if (!p) return 0;
    q = strchr(p, '"'); if (!q) return 0; q++;
    while (*q && *q != '"' && n < max - 1) out[n++] = *q++;
    out[n] = 0; return n > 0;
}
static ULONG WxStampNow(void)
{
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); BPTR l; ULONG key = 0;
    if (fib && (l = Lock((CONST_STRPTR)WX_CACHE, ACCESS_READ))) { if (Examine(l, fib)) key = (ULONG)(fib->fib_Date.ds_Days * 1440L + fib->fib_Date.ds_Minute) + 1; UnLock(l); }
    if (fib) FreeDosObject(DOS_FIB, fib);
    return key;
}
static void RefreshWeather(void)
{
    BPTR f; char *buf; LONG got; char useF = 0, t[16], fl[16], desc[56], city[56], line[160];
    D.wxValid = 0; D.wxAge[0] = 0;
    f = Open((CONST_STRPTR)WX_PREFS, MODE_OLDFILE);
    if (f) { while (FGets(f, (STRPTR)line, sizeof line)) if (!strncmp(line, "UNIT=", 5) && line[5] == 'F') useF = 1; Close(f); }
    f = Open((CONST_STRPTR)WX_CACHE, MODE_OLDFILE); if (!f) return;
    buf = (char *)AllocVec(160 * 1024, MEMF_ANY); if (!buf) { Close(f); return; }
    got = Read(f, buf, 160 * 1024 - 1); Close(f);
    if (got > 2)
    {
        const char *cc, *na;
        buf[got] = 0;
        cc = strstr(buf, "current_condition");
        if (cc && GetField(cc, useF ? "temp_F" : "temp_C", 0, t, sizeof t))
        {
            snprintf(D.wxTemp, sizeof D.wxTemp, "%s\xc2\xb0", t);
            D.wxFeel[0] = 0;
            if (GetField(cc, useF ? "FeelsLikeF" : "FeelsLikeC", 0, fl, sizeof fl)) snprintf(D.wxFeel, sizeof D.wxFeel, "Feels like %s\xc2\xb0", fl);
            D.wxDesc[0] = 0;
            if (GetField(cc, "weatherDesc", 1, desc, sizeof desc)) snprintf(D.wxDesc, sizeof D.wxDesc, "%s", desc);
            D.wxCity[0] = 0;
            na = strstr(buf, "nearest_area");
            if (na && GetField(na, "areaName", 1, city, sizeof city)) snprintf(D.wxCity, sizeof D.wxCity, "%s", city);
            D.wxValid = 1;
        }
    }
    FreeVec(buf);
}
static void WxFetchProc(void)
{
    char loc[96] = ""; BPTR f = Open((CONST_STRPTR)WX_PREFS, MODE_OLDFILE); char line[160];
    if (f) { while (FGets(f, (STRPTR)line, sizeof line)) if (!strncmp(line, "LOC=", 4)) { int n; snprintf(loc, sizeof loc, "%s", line + 4); n = (int)strlen(loc); while (n && (loc[n - 1] == '\n' || loc[n - 1] == '\r')) loc[--n] = 0; } Close(f); }
    Wg_FetchWeather(loc);
    wxFetching = 0;
}
static void StartWxFetch(void)
{
    if (wxFetching) return;
    wxFetching = 1;
    if (!CreateNewProcTags(NP_Entry, (IPTR)WxFetchProc, NP_Name, (IPTR)"SanpOS Widgets Weather", NP_StackSize, 65536, NP_Cli, FALSE, NP_Priority, 0, TAG_DONE)) wxFetching = 0;
}

/* ---------------------------------------------------------------- the screen snapshot and the windows */
static BOOL TakeSnap(void)
{
    LONG w = scr->Width, h = scr->Height;
    if (snap && (w != sw || h != sh)) { FreeVec(snap); snap = NULL; }
    if (!snap) snap = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    if (!snap) return FALSE;
    sw = w; sh = h;
    if (!Wall_Read(snap, scr, 0, 0, w, h))
        ReadPixelArray(snap, 0, 0, (ULONG)(w * 3), &scr->RastPort, 0, 0, w, h, RECTFMT_RGB);
    return TRUE;
}
static void Paint(int k)
{
    struct Wd *w = &W[k]; UBYTE *img; int y, lum, fg, bg; WgImg im;
    if (!w->win || !snap) return;
    img = (UBYTE *)AllocVec((ULONG)(w->w * w->h * 3), MEMF_ANY);
    if (!img) return;
    for (y = 0; y < w->h; y++)
    {
        LONG sy = w->win->TopEdge + y;
        if (sy < 0) sy = 0; if (sy >= sh) sy = sh - 1;
        if (w->win->LeftEdge >= 0 && w->win->LeftEdge + w->w <= sw) memcpy(img + (size_t)y * w->w * 3, snap + ((size_t)sy * sw + w->win->LeftEdge) * 3, (size_t)w->w * 3);
        else memset(img + (size_t)y * w->w * 3, 128, (size_t)w->w * 3);
    }
    lum = Wg_Lum(img, w->w, 0, 0, w->w, w->h);
    if (w->fg == 0 && lum < 128) w->fg = 1;                         /* hysteresis: stay with the old colour in the grey zone */
    else if (w->fg == 1 && lum > 160) w->fg = 0;
    else if (w->fg < 0) w->fg = lum > 144 ? 0 : 1;
    fg = w->fg ? 0xFFFFFF : 0x000000; bg = w->fg ? 0x000000 : 0xFFFFFF;
    im.p = img; im.w = (int)w->w; im.h = (int)w->h;
    if (w->a < 255)                                                 /* fading in: blend the finished widget over the bare wallpaper */
    {
        UBYTE *bgc = (UBYTE *)AllocVec((ULONG)(w->w * w->h * 3), MEMF_ANY);
        if (bgc)
        {
            LONG i, n = (LONG)w->w * w->h * 3;
            memcpy(bgc, img, (size_t)n);
            Wg_Draw(&im, k, &D, fg, bg);
            for (i = 0; i < n; i++) img[i] = (UBYTE)(bgc[i] + (((int)img[i] - (int)bgc[i]) * w->a) / 255);
            FreeVec(bgc);
        }
        else Wg_Draw(&im, k, &D, fg, bg);
    }
    else Wg_Draw(&im, k, &D, fg, bg);
    WritePixelArray(img, 0, 0, (ULONG)(w->w * 3), w->win->RPort, 0, 0, w->w, w->h, RECTFMT_RGB);
    FreeVec(img);
}
static void CloseSafely(struct Window *win)
{
    struct IntuiMessage *m, *nx;
    if (!win) return;
    Forbid();
    for (m = (struct IntuiMessage *)win->UserPort->mp_MsgList.lh_Head; m->ExecMessage.mn_Node.ln_Succ; m = nx)
    {
        nx = (struct IntuiMessage *)m->ExecMessage.mn_Node.ln_Succ;
        if (m->IDCMPWindow == win) { Remove((struct Node *)m); ReplyMsg((struct Message *)m); }
    }
    win->UserPort = NULL;
    ModifyIDCMP(win, 0);
    Permit();
    CloseWindow(win);
}
static void Place(void)                                             /* default positions: a column on the right side */
{
    LONG x = sw, y = 70, colw = 0; int k;
    for (k = 0; k < WK__N; k++)
    {
        if (!W[k].on || W[k].x >= 0) continue;
        if (y + W[k].h > sh - 40) { x -= colw + 24; y = 70; colw = 0; }
        if (x == sw) x = sw - 40;
        W[k].x = x - W[k].w; W[k].y = y;
        if (W[k].w > colw) colw = W[k].w;
        y += W[k].h + 24;
    }
}
static void OpenWidget(int k)
{
    struct Wd *w = &W[k]; int ww, hh;
    Wg_Size(k, &D, &ww, &hh); w->w = ww; w->h = hh;
    if (w->x < 0 || w->y < 0) Place();
    if (w->x + w->w > sw) w->x = sw - w->w;
    if (w->y + w->h > sh) w->y = sh - w->h;
    if (w->x < 0) w->x = 0; if (w->y < 0) w->y = 0;
    w->fg = -1; w->nvol = D.nvol;
    w->win = OpenWindowTags(NULL, WA_Left, w->x, WA_Top, w->y, WA_Width, w->w, WA_Height, w->h,
        WA_Borderless, TRUE, WA_Backdrop, TRUE, WA_Activate, FALSE, WA_RMBTrap, TRUE, WA_ReportMouse, TRUE,
        WA_CustomScreen, (IPTR)scr, WA_BackFill, (IPTR)LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, WA_IDCMP, 0, TAG_DONE);
    if (!w->win) return;
    w->win->UserPort = wport; w->a = doFade ? 0 : 255;
    ModifyIDCMP(w->win, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE);
    Paint(k);
}
static void ApplyAll(BOOL retake)
{
    int k;
    for (k = 0; k < WK__N; k++) if (W[k].win) { W[k].x = W[k].win->LeftEdge; W[k].y = W[k].win->TopEdge; CloseSafely(W[k].win); W[k].win = NULL; }
    if (retake)
    {
        Delay(10);                                                  /* let Workbench repaint what the widgets covered */
        TakeSnap();
    }
    for (k = 0; k < WK__N; k++) if (W[k].on) { Wg_Size(k, &D, (int *)&W[k].w, (int *)&W[k].h); }
    for (k = 0; k < WK__N; k++) if (W[k].on) OpenWidget(k);
    if (doFade)                                                     /* fade in, ~0.4 s */
    {
        int f, N = 16;
        for (f = 1; f <= N; f++)
        {
            int a = (int)(255.0f * (1.0f - (1.0f - (float)f / N) * (1.0f - (float)f / N)));   /* ease-out */
            for (k = 0; k < WK__N; k++) if (W[k].win) { W[k].a = a; Paint(k); }
            WaitTOF(); WaitTOF();
        }
        for (k = 0; k < WK__N; k++) if (W[k].win) { W[k].a = 255; Paint(k); }
        doFade = FALSE;
    }
}

/* ---------------------------------------------------------------- the picker card */
static void Picker(void)
{
    const LONG CW = 480, ROW = 58, TOPH = 96, BOTH = 74;
    LONG ch = TOPH + WK__N * ROW + BOTH, cx, cy, k;
    struct Window *pw; UBYTE *base, *work; BOOL dark = DarkMode(), done = FALSE; int fg, bg, hover = -1;
    struct RastPort *rp; WgImg im; BOOL changed = FALSE;
    if (!scr) return;
    cx = (scr->Width - CW) / 2; cy = (scr->Height - ch) / 3;
    base = (UBYTE *)AllocVec((ULONG)(CW * ch * 3), MEMF_ANY); work = (UBYTE *)AllocVec((ULONG)(CW * ch * 3), MEMF_ANY);
    if (!base || !work) { if (base) FreeVec(base); if (work) FreeVec(work); return; }
    ReadPixelArray(base, 0, 0, (ULONG)(CW * 3), &scr->RastPort, cx, cy, CW, ch, RECTFMT_RGB);
    if (dark) glass_set_tint(22, 24, 32, 46); else glass_set_tint(255, 255, 255, 40);
    glass_set_edges(0, 0); glass_set_noblur(0); glass_set_full(1);
    blur_bar_rgb_ex(base, (int)CW, (int)ch, 0, 0, (int)CW, (int)ch, 21, 15, 0);
    glass_set_full(0);
    fg = dark ? 0xFFFFFF : 0x000000; bg = dark ? 0x000000 : 0xFFFFFF;

    pw = OpenWindowTags(NULL, WA_Left, cx, WA_Top, cy, WA_Width, CW, WA_Height, ch, WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE,
        WA_CustomScreen, (IPTR)scr, WA_BackFill, (IPTR)LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW | IDCMP_RAWKEY, WA_ReportMouse, TRUE, TAG_DONE);
    if (!pw) { FreeVec(base); FreeVec(work); return; }
    rp = pw->RPort;

#define PK_DRAW() do { \
        int kk; memcpy(work, base, (size_t)CW * ch * 3); im.p = work; im.w = (int)CW; im.h = (int)ch; \
        Wg_Text(&im, 1, 32, 54, "Widgets", fg, 1.0f, 0); \
        Wg_Text(&im, 3, 33, 80, "Drag to move. Right-click a widget to reopen this.", fg, 0.55f, 0); \
        for (kk = 0; kk < WK__N; kk++) { \
            int ry = (int)(TOPH + kk * ROW); \
            if (kk == hover) Wg_RRect(&im, 16, (float)ry + 2, (float)CW - 32, (float)ROW - 4, 14, fg, dark ? 0.10f : 0.07f); \
            Wg_Text(&im, 2, 36, ry + 36, TITLES[kk], fg, 1.0f, 0); \
            Wg_RRect(&im, (float)CW - 36 - 52, (float)ry + 14, 52, 30, 15, W[kk].on ? 0x3B8CFF : fg, W[kk].on ? 1.0f : 0.25f); \
            Wg_RRect(&im, (float)CW - 36 - 52 + (W[kk].on ? 24 : 4), (float)ry + 18, 22, 22, 11, 0xFFFFFF, 1.0f); \
        } \
        Wg_RRect(&im, (float)CW - 32 - 120, (float)ch - BOTH + 12, 120, 40, 20, fg, 1.0f); \
        Wg_Text(&im, 2, (int)CW - 32 - 60, (int)ch - BOTH + 12 + 28, "Done", bg, 1.0f, 1); \
        WritePixelArray(work, 0, 0, (ULONG)(CW * 3), rp, 0, 0, CW, ch, RECTFMT_RGB); \
    } while (0)

    PK_DRAW();
    while (!done)
    {
        struct IntuiMessage *m;
        ULONG sig = Wait((1UL << pw->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (sig & SIGBREAKF_CTRL_C) break;
        while ((m = (struct IntuiMessage *)GetMsg(pw->UserPort)))
        {
            ULONG cls = m->Class; UWORD code = m->Code; WORD mx = m->MouseX, my = m->MouseY;
            ReplyMsg((struct Message *)m);
            if (cls == IDCMP_MOUSEMOVE || cls == IDCMP_MOUSEBUTTONS)
            {
                int hv = -1;
                if (my >= TOPH && my < TOPH + WK__N * ROW && mx >= 16 && mx < CW - 16) hv = (int)((my - TOPH) / ROW);
                if (cls == IDCMP_MOUSEMOVE && hv != hover) { hover = hv; PK_DRAW(); }
                if (cls == IDCMP_MOUSEBUTTONS && code == SELECTUP)
                {
                    if (hv >= 0) { W[hv].on = !W[hv].on; changed = TRUE; hover = hv; PK_DRAW(); }
                    else if (mx >= CW - 32 - 120 && mx < CW - 32 && my >= ch - BOTH + 12 && my < ch - BOTH + 52) done = TRUE;
                }
                else if (cls == IDCMP_MOUSEBUTTONS && code == MENUUP) done = TRUE;
            }
            else if (cls == IDCMP_INACTIVEWINDOW) done = TRUE;
            else if (cls == IDCMP_RAWKEY && code == 0x45) done = TRUE;
        }
    }
    (void)k;
    CloseWindow(pw);
    FreeVec(base); FreeVec(work);
    if (changed) SaveCfg();
    doFade = TRUE; ApplyAll(TRUE);                                  /* the widgets are re-opened on a fresh background */
}

/* ---------------------------------------------------------------- main */
static BOOL OtherWindows(void)
{
    struct Window *w; int n = 0, k;
    for (w = scr->FirstWindow; w; w = w->NextWindow)
    {
        BOOL ours = FALSE;
        for (k = 0; k < WK__N; k++) if (W[k].win == w) ours = TRUE;
        if (!ours && !(w->Flags & WFLG_BACKDROP)) n++;
    }
    return n > 0;
}

int widgets_main(void)
{
    struct WbTimer tm; ULONG tick = 0, tsig = 0, wsig; int k, lastMin = -1, lastDay = -1;
    struct Window *dragWin = NULL; int dragK = -1; LONG dragMx = 0, dragMy = 0; BOOL moved = FALSE;
    BOOL boot = bootStart;

    LoadCfg();
    if (!AnyOn() && !wantPicker) return 0;
    wport = CreateMsgPort(); if (!wport) return 0;
    if (boot && boot_stage != BOOT_DONE) { Boot_Wait(BOOT_WIDGETS); if (wb_quit) { DeleteMsgPort(wport); return 0; } }              /* start-up sequence: widgets come last */
    else if (boot) { LONG i; for (i = 0; i < 30; i++) { Delay(10); if (wb_quit) { DeleteMsgPort(wport); return 0; } } }   /* let Workbench finish drawing the wallpaper first */
    scr = LockPubScreen(NULL);
    if (!scr || scr->RastPort.BitMap == NULL || GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH) < 15) { if (scr) UnlockPubScreen(NULL, scr); DeleteMsgPort(wport); return 0; }
    memset(&D, 0, sizeof D); LoadCfg(); ReadHour24();
    RefreshTime(); RefreshSys(); RefreshDisk(); RefreshWeather(); wxStampKey = WxStampNow();
    wallKey = Wall_Stamp(); TakeSnap();
    if (OtherWindows() && boot) { /* windows are open over the desktop: the picture would contain them; use it anyway */ }
    for (k = 0; k < WK__N; k++) if (W[k].on) Wg_Size(k, &D, (int *)&W[k].w, (int *)&W[k].h);
    doFade = TRUE; ApplyAll(FALSE);
    StartWxFetch();
    WbTimer_Open(&tm, 1); tsig = tm.mask;

    for (;;)
    {
        ULONG sig;
        if (wantPicker) { wantPicker = FALSE; Delay(25); Picker(); continue; }
        wsig = 1UL << wport->mp_SigBit;
        sig = Wait(wsig | tsig | SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_E);
        if ((sig & SIGBREAKF_CTRL_C) || wb_quit) break;
        if (sig & SIGBREAKF_CTRL_E) { wantPicker = TRUE; continue; }

        if (sig & wsig)
        {
            struct IntuiMessage *m;
            while ((m = (struct IntuiMessage *)GetMsg(wport)))
            {
                struct Window *win = m->IDCMPWindow; ULONG cls = m->Class; UWORD code = m->Code;
                ReplyMsg((struct Message *)m);
                for (k = 0; k < WK__N && W[k].win != win; k++) ;
                if (k >= WK__N) continue;
                if (cls == IDCMP_MOUSEBUTTONS)
                {
                    if (code == SELECTDOWN) { dragWin = win; dragK = k; dragMx = scr->MouseX; dragMy = scr->MouseY; moved = FALSE; }
                    else if (code == SELECTUP) { if (dragWin == win && moved) { W[k].x = win->LeftEdge; W[k].y = win->TopEdge; SaveCfg(); Paint(k); } dragWin = NULL; dragK = -1; }
                    else if (code == MENUUP) wantPicker = TRUE;
                }
                else if (cls == IDCMP_MOUSEMOVE && dragWin == win && dragK == k)
                {
                    LONG mx = scr->MouseX, my = scr->MouseY, dx = mx - dragMx, dy = my - dragMy, nx = win->LeftEdge + dx, ny = win->TopEdge + dy;
                    if (nx < 0) nx = 0; if (ny < 0) ny = 0; if (nx + W[k].w > sw) nx = sw - W[k].w; if (ny + W[k].h > sh) ny = sh - W[k].h;
                    dx = nx - win->LeftEdge; dy = ny - win->TopEdge;
                    dragMx = mx; dragMy = my;
                    if (dx || dy) { MoveWindow(win, dx, dy); moved = TRUE; Paint(k); }
                }
            }
        }
        if (tm.port && WbTimer_Fired(&tm, 1))
        {
            tick++;
            { LONG ws = Wall_Stamp(); if (ws != wallKey) { wallKey = ws; if (AnyOn()) { doFade = TRUE; ApplyAll(TRUE); } } }   /* wallpaper changed: new backgrounds */
            if (tick % 2 == 0 && W[WK_SYS].win) { RefreshSys(); Paint(WK_SYS); }
            if (tick % 30 == 0 && W[WK_DISK].win) { RefreshDisk(); if (D.nvol != W[WK_DISK].nvol) ApplyAll(FALSE); else Paint(WK_DISK); }
            RefreshTime();
            if (D.mm != lastMin || D.day != lastDay)
            {
                BOOL newDay = D.day != lastDay;
                lastMin = D.mm; lastDay = D.day;
                if (W[WK_CLOCK].win) Paint(WK_CLOCK);
                if (newDay && W[WK_CAL].win) Paint(WK_CAL);
                ReadHour24();
            }
            if (tick % 20 == 0)
            {
                ULONG key = WxStampNow();
                if (key != wxStampKey) { wxStampKey = key; RefreshWeather(); if (W[WK_WX].win) Paint(WK_WX); }
            }
            if (tick % 1800 == 0 && W[WK_WX].on) StartWxFetch();
        }
    }
    WbTimer_Close(&tm);
    for (k = 0; k < WK__N; k++) if (W[k].win) { CloseSafely(W[k].win); W[k].win = NULL; }
    if (snap) { FreeVec(snap); snap = NULL; }
    UnlockPubScreen(NULL, scr); scr = NULL;
    DeleteMsgPort(wport); wport = NULL;
    return 0;
}

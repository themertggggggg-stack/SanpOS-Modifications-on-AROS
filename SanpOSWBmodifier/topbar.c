/*
 * SanpOSTopBar 2.0 - frosted-glass screen bar + slide-in menu for SanpOS.
 *
 * Hides the plain screen bar and draws its own: blurred wallpaper, the screen title, a clock and,
 * at the far right end, a glass button with the SanpOS rings that slides in the menu panel (panel.c).
 * Opens with an animation when you log in.  Settings: ENV:SanpOS/TopBar.cfg (SanpOSTopBarPrefs).
 *
 * Start:  Run >NIL: SanpOSTopBar        Quit: Break <task>  or  Ctrl-C in its shell
 */
#include "topbar.h"
#include "wbmod.h"
#include "logo.h"
#include <proto/workbench.h>
#include <workbench/workbench.h>

const char topbar_version[] = "$VER: SanpOSTopBar 2.2 (29.10.2026) - part of SanpOSWBmodifier";

#define CFG_ENV         "ENV:SanpOS/TopBar.cfg"
#define CFG_ENVARC      "ENVARC:SanpOS/TopBar.cfg"
#define CFG_DIR_ENV     "ENV:SanpOS"
#define CFG_DIR_ENVARC  "ENVARC:SanpOS"
#define MENU_CFG        "ENVARC:SanpOS/TopMenu.cfg"
#define WALL_PREFS      "ENV:SYS/Wanderer/global.prefs"

/* ---------------------------------------------------------------- settings */
struct Cfg C;

LONG Clamp(LONG v, LONG lo, LONG hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void DefaultCfg(void)
{
    C.blur = 22; C.tint = 10; C.corner = 14; C.height = 0;     /* height 0 = same as the screen bar */
    C.anim = 2; C.speed = 3; C.clock = 1; C.hour24 = 0; C.light = 0; C.menu = 1; C.noblur = 0;
    C.color = 0xFFFFFF;
    cfgNet = cfgBt = cfgAir = cfgBat = cfgDepth = TRUE;
}

static void trimnl(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ')) s[--n] = 0;
}

static void ParseCfgLine(char *s)
{
    char *v = strchr(s, '=');
    LONG n;
    if (!v) return;
    *v++ = 0;
    n = atoi(v);
    if      (!strcmp(s, "BLUR"))   C.blur   = Clamp(n, 15, 60);
    else if (!strcmp(s, "TINT"))   C.tint   = Clamp(n, 0, 100);
    else if (!strcmp(s, "CORNER")) C.corner = Clamp(n, 0, 30);
    else if (!strcmp(s, "HEIGHT")) C.height = Clamp(n, 0, 80);
    else if (!strcmp(s, "ANIM"))   C.anim   = Clamp(n, 0, 4);
    else if (!strcmp(s, "SPEED"))  C.speed  = Clamp(n, 1, 5);
    else if (!strcmp(s, "CLOCK"))  C.clock  = Clamp(n, 0, 2);
    else if (!strcmp(s, "HOUR24")) C.hour24 = (n != 0);
    else if (!strcmp(s, "LIGHT"))  C.light  = Clamp(n, 0, 2);
    else if (!strcmp(s, "MENU"))   C.menu   = (n != 0);
    else if (!strcmp(s, "NOBLUR")) C.noblur = (n != 0);
    else if (!strcmp(s, "COLOR"))  C.color  = (ULONG)strtoul(v, NULL, 16);
    else if (!strcmp(s, "TRAYNET")) cfgNet = (n != 0);
    else if (!strcmp(s, "TRAYBT"))  cfgBt  = (n != 0);
    else if (!strcmp(s, "TRAYAIR")) cfgAir = (n != 0);
    else if (!strcmp(s, "TRAYDEPTH")) cfgDepth = (n != 0);
    else if (!strcmp(s, "TRAYBAT")) cfgBat = (n != 0);
}

static BOOL LoadCfg(void)
{
    BPTR f;
    char line[96];
    DefaultCfg();
    f = Open(CFG_ENV, MODE_OLDFILE);
    if (!f) f = Open(CFG_ENVARC, MODE_OLDFILE);
    if (!f) return FALSE;
    while (FGets(f, line, sizeof(line)))
    {
        trimnl(line);
        if (line[0]) ParseCfgLine(line);
    }
    Close(f);
    return TRUE;
}

static void EnsureDir(const char *d)
{
    BPTR l = Lock((STRPTR)d, SHARED_LOCK);
    if (l) UnLock(l); else { l = CreateDir((STRPTR)d); if (l) UnLock(l); }
}

static void WriteCfgFile(const char *name)
{
    BPTR f = Open((STRPTR)name, MODE_NEWFILE);
    char b[160];
    if (!f) return;
    snprintf(b, sizeof(b), "BLUR=%ld\nTINT=%ld\nCORNER=%ld\nHEIGHT=%ld\nANIM=%ld\nSPEED=%ld\n", (long)C.blur, (long)C.tint, (long)C.corner, (long)C.height, (long)C.anim, (long)C.speed);
    FPuts(f, b);
    snprintf(b, sizeof(b), "CLOCK=%ld\nHOUR24=%ld\nLIGHT=%ld\nMENU=%ld\nCOLOR=%06lX\nNOBLUR=%ld\n", (long)C.clock, (long)C.hour24, (long)C.light, (long)C.menu, (unsigned long)C.color, (long)C.noblur);
    FPuts(f, b);
    snprintf(b, sizeof(b), "TRAYNET=%ld\nTRAYBT=%ld\nTRAYAIR=%ld\nTRAYBAT=%ld\nTRAYDEPTH=%ld\n", (long)cfgNet, (long)cfgBt, (long)cfgAir, (long)cfgBat, (long)cfgDepth);
    FPuts(f, b);
    Close(f);
}

/* ---------------------------------------------------------------- program list (the menu) */
struct Item items[MAXITEMS];
int nitems = 0;
LONG btnsize = 1;

void LoadItems(void)
{
    BPTR fh; char line[LBL + CMDL + 4];
    nitems = 0; btnsize = 1;
    fh = Open(MENU_CFG, MODE_OLDFILE);
    if (!fh) return;
    while (FGets(fh, line, sizeof(line)))
    {
        char *bar; trimnl(line);
        if (!line[0]) continue;
        if (!strncmp(line, "@SIZE=", 6)) { btnsize = Clamp(atoi(line + 6), 0, 2); continue; }
        if (nitems >= MAXITEMS) continue;
        bar = strchr(line, '|');
        if (!bar) continue;
        *bar = 0;
        strncpy(items[nitems].label, line, LBL - 1); items[nitems].label[LBL - 1] = 0;
        strncpy(items[nitems].cmd, bar + 1, CMDL - 1); items[nitems].cmd[CMDL - 1] = 0;
        nitems++;
    }
    Close(fh);
}

void SaveItems(void)
{
    BPTR fh; int i; char b[24];
    EnsureDir(CFG_DIR_ENVARC);
    fh = Open(MENU_CFG, MODE_NEWFILE);
    if (!fh) return;
    snprintf(b, sizeof(b), "@SIZE=%ld\n", (long)btnsize);
    FPuts(fh, b);
    for (i = 0; i < nitems; i++) { FPuts(fh, items[i].label); FPuts(fh, "|"); FPuts(fh, items[i].cmd); FPuts(fh, "\n"); }
    Close(fh);
}

void RunCmd(const char *cmd)
{
    char buf[CMDL + 24];
    snprintf(buf, sizeof(buf), "Run >NIL: <NIL: %s", cmd);
    SystemTags(buf, NP_StackSize, 262144, TAG_DONE);
}

BOOL AddProgram(void)
{
    struct FileRequester *fr;
    BOOL added = FALSE;
    fr = AllocAslRequestTags(ASL_FileRequest, ASLFR_Screen, (IPTR)scr,
            ASLFR_TitleText, (IPTR)"Choose a program to add to the Programs menu",
            ASLFR_InitialDrawer, (IPTR)"SYS:", ASLFR_DoPatterns, FALSE, TAG_DONE);
    if (!fr) return FALSE;
    if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0] && nitems < MAXITEMS)
    {
        char path[CMDL]; char label[LBL]; char *dot;
        strncpy(path, (char *)fr->fr_Drawer, CMDL - 1); path[CMDL - 1] = 0;
        AddPart((STRPTR)path, fr->fr_File, CMDL);
        strncpy(label, (char *)fr->fr_File, LBL - 1); label[LBL - 1] = 0;
        dot = strrchr(label, '.');
        if (dot && dot != label && (dot[1]=='i'||dot[1]=='I') && (dot[2]=='n'||dot[2]=='N') && (dot[3]=='f'||dot[3]=='F') && (dot[4]=='o'||dot[4]=='O') && !dot[5]) *dot = 0;
        snprintf(items[nitems].cmd, CMDL, "\"%s\"", path);
        strncpy(items[nitems].label, label, LBL - 1); items[nitems].label[LBL - 1] = 0;
        nitems++;
        SaveItems();
        added = TRUE;
    }
    FreeAslRequest(fr);
    return added;
}

/* ---------------------------------------------------------------- state */
struct Screen *scr;
struct ColorMap *cm;
LONG BW, BH, FH;                                      /* bar size, and the window height incl. the corner pieces */
static struct Window *bar;
static struct BitMap *bmWall, *bmBar, *bmHot;         /* wallpaper strip, finished glass bar (no text), hovered button */
static struct RastPort rpWall, rpBar, rpHot;
static LONG effLight = 0, lum = 255;
static LONG pText, pDim;
static BOOL pensOK = FALSE;
static BOOL BtnHot = FALSE;
static char lastClock[48], lastTitle[96];
static LONG BtnX, BtnY, BtnW, BtnH, ClockX, ClockW = 0;

/* ---------------------------------------------------------------- pens */
LONG GetPen(UBYTE r, UBYTE g, UBYTE b)
{
    return ObtainBestPen(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL, OBP_Precision, PRECISION_EXACT, TAG_DONE);
}

static void FreePens(void)
{
    if (!pensOK) return;
    if (pText >= 0) ReleasePen(cm, pText);
    if (pDim >= 0)  ReleasePen(cm, pDim);
    pensOK = FALSE;
}

static void MakePens(void)
{
    FreePens();
    if (effLight) { pText = GetPen(246, 248, 252); pDim = GetPen(190, 196, 210); }
    else          { pText = GetPen(24, 30, 46);    pDim = GetPen(100, 108, 126); }
    pensOK = TRUE;
}

static void TextAt(struct RastPort *rp, int x, int cy, const char *s, LONG pen, int maxw)
{
    int len = (int)strlen(s);
    SetAPen(rp, pen);
    SetDrMd(rp, JAM1);
    while (len > 1 && TextLength(rp, (STRPTR)s, len) > maxw) len--;
    Move(rp, x, cy + rp->TxBaseline - rp->TxHeight / 2 + 1);
    Text(rp, (STRPTR)s, len);
}

/* ---------------------------------------------------------------- glass drawing helpers (RGB buffers) */
float SdfRR(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - r;
}

/* the two fine edge lines (outer slightly darker, inner slightly lighter) used by the Launcher bar */
void ShadeRings(UBYTE *px, LONG w, LONG h, const UBYTE *in, const UBYTE *r1)
{
    LONG x, y, c;
    UBYTE *r2 = AllocVec((ULONG)(w * h), MEMF_CLEAR);
    if (!r2) return;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            size_t i = (size_t)y * w + x;
            if (!in[i] || r1[i]) continue;
            if ((x > 0 && r1[i - 1]) || (x < w - 1 && r1[i + 1]) || (y > 0 && r1[i - w]) || (y < h - 1 && r1[i + w])) r2[i] = 1;
        }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
        {
            size_t i = (size_t)y * w + x;
            UBYTE *p = px + i * 3;
            if (r1[i])      for (c = 0; c < 3; c++) p[c] = (UBYTE)(p[c] * 0.80f + 0.20f * p[c] * 0.55f);
            else if (r2[i]) for (c = 0; c < 3; c++) p[c] = (UBYTE)(p[c] * 0.68f + 0.32f * (p[c] + (255 - p[c]) * 0.55f));
        }
    FreeVec(r2);
}

/* scaled, alpha-blended SanpOS rings; shade 0 = as is, 1 = lighter (for dark glass) */
void DrawLogo(UBYTE *buf, LONG stride, LONG x, LONG y, LONG w, LONG h, int shade)
{
    LONG dx, dy;
    for (dy = 0; dy < h; dy++)
        for (dx = 0; dx < w; dx++)
        {
            float fx = (dx + 0.5f) * LOGO_W / w - 0.5f, fy = (dy + 0.5f) * LOGO_H / h - 0.5f;
            LONG x0 = (LONG)fx, y0 = (LONG)fy;
            float tx = fx - x0, ty = fy - y0, a = 0, col[3] = { 0, 0, 0 };
            int k, c;
            if (fx < 0) { x0 = 0; tx = 0; }
            if (fy < 0) { y0 = 0; ty = 0; }
            for (k = 0; k < 4; k++)
            {
                LONG sx = x0 + (k & 1), sy = y0 + (k >> 1);
                float wgt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                const unsigned char *s;
                if (sx >= LOGO_W) sx = LOGO_W - 1;
                if (sy >= LOGO_H) sy = LOGO_H - 1;
                s = logo_rgba + ((size_t)sy * LOGO_W + sx) * 4;
                a += wgt * s[3] / 255.0f;
                for (c = 0; c < 3; c++) col[c] += wgt * s[c] * s[3] / 255.0f;
            }
            if (a > 0.003f)
            {
                UBYTE *p = buf + ((size_t)(y + dy) * stride + (x + dx)) * 3;
                for (c = 0; c < 3; c++)
                {
                    static const float lt[3] = { 246, 248, 252 }, dk[3] = { 24, 30, 46 };
                    float v = shade ? lt[c] : dk[c];       /* ring takes the text colour */
                    p[c] = (UBYTE)(p[c] * (1 - a) + v * a + 0.5f);
                }
            }
        }
}

/* a frosted pill: white veil + the two edge lines, inside the box (x1,y1,w,h) of buffer buf */
static void GlassPill(UBYTE *buf, LONG stride, LONG x1, LONG y1, LONG w, LONG h, int hot)
{
    LONG x, y, c;
    float cx = x1 + w / 2.0f, cy = y1 + h / 2.0f, r = h / 2.0f;
    float veil = effLight ? (hot ? 0.30f : 0.16f) : (hot ? 0.66f : 0.44f);
    for (y = y1; y < y1 + h; y++)
        for (x = x1; x < x1 + w; x++)
        {
            float d = SdfRR(x + 0.5f, y + 0.5f, cx, cy, w / 2.0f, h / 2.0f, r);
            float cov = 0.5f - d, t = -d, a, w1, w2, hi, lo;
            UBYTE *p = buf + ((size_t)y * stride + x) * 3;
            if (cov <= 0) continue;
            if (cov > 1) cov = 1;
            a = veil * cov;
            hi = t + 0.5f; lo = t - 0.5f; if (lo < 0) lo = 0;
            w1 = (hi < 1 ? hi : 1) - lo; if (w1 < 0) w1 = 0;
            lo = t - 0.5f; if (lo < 1) lo = 1;
            w2 = (hi < 2 ? hi : 2) - lo; if (w2 < 0) w2 = 0;
            for (c = 0; c < 3; c++)
            {
                float v = p[c] + (255 - p[c]) * a;
                v = v * (1 - 0.20f * w1) + 0.20f * w1 * (v * 0.55f);
                v = v * (1 - 0.32f * w2) + 0.32f * w2 * (v + (255 - v) * 0.55f);
                p[c] = (UBYTE)(v + 0.5f);
            }
        }
}

/* ---------------------------------------------------------------- clock and title */
static void ClockString(char *out, int n)
{
    static const char *days[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    struct DateStamp ds;
    struct DateTime dt;
    char dstr[16] = "", dday[16] = "";
    LONG hh, mm;
    out[0] = 0;
    if (C.clock == 0) return;
    DateStamp(&ds);
    hh = ds.ds_Minute / 60; mm = ds.ds_Minute % 60;
    if (C.clock == 2)
    {
        dt.dat_Stamp = ds; dt.dat_Format = FORMAT_DOS; dt.dat_Flags = 0;
        dt.dat_StrDay = (STRPTR)dday; dt.dat_StrDate = (STRPTR)dstr; dt.dat_StrTime = NULL;
        DateToStr(&dt);
    }
    {
        char t[24];
        if (C.hour24) snprintf(t, sizeof(t), "%02ld:%02ld", (long)hh, (long)mm);
        else          snprintf(t, sizeof(t), "%ld:%02ld %s", (long)(hh % 12 == 0 ? 12 : hh % 12), (long)mm, hh < 12 ? "AM" : "PM");
        if (C.clock == 2) snprintf(out, n, "%s %s   %s", days[ds.ds_Days % 7], dstr, t);
        else              snprintf(out, n, "%s", t);
    }
}

static void CalcButton(void)
{
    if (!C.menu) { BtnW = BtnH = 0; BtnX = BW; BtnY = 0; return; }
    BtnH = BH - 10; if (BtnH < 18) BtnH = 18;
    BtnW = (BtnH * 7) / 4;
    BtnX = BW - 14 - BtnW;
    BtnY = (BH - BtnH) / 2;
}

static void Layout(void)
{
    char cs[48];
    LONG x = C.menu ? BtnX - 8 : BW - 14;
    x = Tray_Layout(&rpBar, BH, x);                       /* network / bluetooth / airplane / battery, left of the SanpOS button */
    ClockString(cs, sizeof(cs));
    if (cs[0]) { LONG w = TextLength(&rpBar, (STRPTR)cs, (LONG)strlen(cs)); ClockX = x - 18 - w; ClockW = w; } else { ClockX = BW; ClockW = 0; }
}

static void DrawContent(struct RastPort *rp)
{
    char cs[48];
    LONG cy = BH / 2;
    LONG right = (ClockX < BW) ? ClockX : (C.menu ? BtnX : BW);
    const char *title = (scr && scr->Title) ? (const char *)scr->Title : "SanpOS";
    SetFont(rp, scr->RastPort.Font);
    TextAt(rp, 16, cy, title, pText, (int)(right - 40));
    ClockString(cs, sizeof(cs));
    if (cs[0]) TextAt(rp, ClockX, cy, cs, pText, (int)(BW - ClockX - 8));
    Tray_Draw(rp, &rpBar, BH);
    { char bt[12]; LONG bx; if (Tray_BattText(bt, sizeof(bt), &bx)) TextAt(rp, bx, cy, bt, pText, 60); }
}

int Bar_Light(void) { return (int)effLight; }

static void Redraw(void)
{
    if (!bar || !bmBar) return;
    SetFont(bar->RPort, scr->RastPort.Font);
    Layout();
    BltBitMapRastPort(bmBar, 0, 0, bar->RPort, 0, 0, BW, FH, 0xC0);
    if (BtnHot && bmHot && C.menu) BltBitMapRastPort(bmHot, 0, 0, bar->RPort, BtnX, BtnY, BtnW, BtnH, 0xC0);
    DrawContent(bar->RPort);
    strncpy(lastTitle, scr->Title ? (char *)scr->Title : "", sizeof(lastTitle) - 1);
    ClockString(lastClock, sizeof(lastClock));
}

static void Tick(void)                      /* once a second: refresh clock / title if they changed */
{
    char cs[48];
    BOOL trayChanged = Tray_Poll(FALSE);
    ClockString(cs, sizeof(cs));
    if (trayChanged || strcmp(cs, lastClock) != 0 || strcmp(scr->Title ? (char *)scr->Title : "", lastTitle) != 0)
        Redraw();
}

/* ---------------------------------------------------------------- the glass */
static void FlipRows(UBYTE *p, LONG w, LONG h)
{
    LONG y, rowb = w * 3;
    UBYTE *tmp = AllocVec((ULONG)rowb, MEMF_ANY);
    if (!tmp) return;
    for (y = 0; y < h / 2; y++)
    {
        UBYTE *a = p + (size_t)y * rowb, *b = p + (size_t)(h - 1 - y) * rowb;
        CopyMem(a, tmp, (ULONG)rowb); CopyMem(b, a, (ULONG)rowb); CopyMem(tmp, b, (ULONG)rowb);
    }
    FreeVec(tmp);
}

static void FreeBitmaps(void)
{
    if (bmWall) { FreeBitMap(bmWall); bmWall = NULL; }
    if (bmBar)  { FreeBitMap(bmBar);  bmBar = NULL; }
    if (bmHot)  { FreeBitMap(bmHot);  bmHot = NULL; }
}

static BOOL AllocBitmaps(void)
{
    LONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    FreeBitmaps();
    bmWall = AllocBitMap(BW, FH, depth, BMF_MINPLANES | BMF_CLEAR, scr->RastPort.BitMap);
    bmBar  = AllocBitMap(BW, FH, depth, BMF_MINPLANES | BMF_CLEAR, scr->RastPort.BitMap);
    if (!bmWall || !bmBar) { FreeBitmaps(); return FALSE; }
    InitRastPort(&rpWall); rpWall.BitMap = bmWall; rpWall.Layer = NULL;
    InitRastPort(&rpBar);  rpBar.BitMap = bmBar;   rpBar.Layer = NULL;
    SetFont(&rpBar, scr->RastPort.Font);
    return TRUE;
}

/* The strip under the real bar has no wallpaper (the desktop starts below it), so the glass is built
   from the wallpaper just BELOW the bar, mirrored so it joins up with the desktop edge. */
static void CaptureWallpaper(void)
{
    LONG y;
    if (bar) { CloseWindow(bar); bar = NULL; }
    ShowTitle(scr, FALSE);
    Delay(10);
    for (y = 0; y < FH; y++)
    {
        LONG sy = (y < BH) ? (2 * BH - 1 - y) : y;         /* bar rows come mirrored from below, corner rows are real */
        BltBitMapRastPort(scr->RastPort.BitMap, 0, sy, &rpWall, 0, y, BW, 1, 0xC0);
    }
    {   /* the real wallpaper from Wanderer's settings replaces the copy, so icons and windows never get into the glass */
        UBYTE *wp = (UBYTE *)AllocVec((ULONG)(BW * FH * 3), MEMF_ANY);
        if (wp) { if (Wall_Read(wp, scr, 0, 0, BW, FH)) WritePixelArray(wp, 0, 0, (ULONG)(BW * 3), &rpWall, 0, 0, BW, FH, RECTFMT_RGB); FreeVec(wp); }
    }
}

/* the window shape: the bar plus a small concave corner piece at each lower end, so the desktop looks rounded */
static LONG NotchW(LONG y)             /* width of the corner piece on row BH+y */
{
    LONG R = C.corner, dy = (R - y) * 2 - 1, x = 0;
    while (x < R && ((2 * x + 1 - 2 * R) * (2 * x + 1 - 2 * R) + dy * dy) > 4 * R * R) x++;
    return x;
}

static BOOL Inside(LONG x, LONG y)
{
    LONG w;
    (void)w;
    if (x < 0 || x >= BW || y >= FH) return FALSE;
    return y < BH;                        /* square ends: the bar's ends are the monitor's ends, no curved pieces there */
}

static struct Region *MakeShape(void)
{
    struct Region *rg = NewRegion();
    struct Rectangle r;
    LONG y, x, R = 0;
    if (!rg) return NULL;
    r.MinX = 0; r.MinY = 0; r.MaxX = BW - 1; r.MaxY = BH - 1;
    OrRectRegion(rg, &r);
    for (y = 0; y < R; y++)
    {
        x = NotchW(y);
        if (x > 0)
        {
            r.MinX = 0; r.MaxX = x - 1; r.MinY = BH + y; r.MaxY = BH + y;
            OrRectRegion(rg, &r);
            r.MinX = BW - x; r.MaxX = BW - 1;
            OrRectRegion(rg, &r);
        }
    }
    return rg;
}

/* edge lines only along the bottom edge and the curved corner pieces - not on the sides or the top */
static void BarRings(UBYTE *px)
{
    UBYTE *in = AllocVec((ULONG)(BW * FH), MEMF_CLEAR), *rg = AllocVec((ULONG)(BW * FH), MEMF_CLEAR);
    LONG x, y;
    if (!in || !rg) { FreeVec(in); FreeVec(rg); return; }
    for (y = 0; y < FH; y++) for (x = 0; x < BW; x++) in[(size_t)y * BW + x] = Inside(x, y);
    for (y = 0; y < FH; y++)
        for (x = 0; x < BW; x++)
        {
            BOOL e;
            if (!in[(size_t)y * BW + x]) continue;
            e = !Inside(x, y + 1);
            if (y >= BH)
            {
                if (x + 1 < BW && !Inside(x + 1, y)) e = TRUE;
                if (x > 0 && !Inside(x - 1, y)) e = TRUE;
            }
            if (e) rg[(size_t)y * BW + x] = 1;
        }
    ShadeRings(px, BW, FH, in, rg);
    FreeVec(in); FreeVec(rg);
}

static void BuildGlass(void)
{
    UBYTE *px;
    LONG yy, xx;
    ULONG sum = 0, cnt = 0;
    lum = 255; effLight = (C.light == 2);
    BltBitMapRastPort(bmWall, 0, 0, &rpBar, 0, 0, BW, FH, 0xC0);
    if (GetBitMapAttr(bmBar, BMA_DEPTH) < 15) return;       /* needs hi/true colour */
    px = AllocVec((ULONG)(BW * FH * 3), MEMF_ANY);
    if (!px) return;
    ReadPixelArray(px, 0, 0, BW * 3, &rpBar, 0, 0, BW, FH, RECTFMT_RGB);
    FlipRows(px, BW, FH);                                    /* the bar hangs from the top: flip, blur, flip back */
    glass_set_tint((int)((C.color >> 16) & 0xFF), (int)((C.color >> 8) & 0xFF), (int)(C.color & 0xFF), (int)C.tint);
    glass_set_skip_bottom(1);                                /* screen-top side (flipped bottom) touches the monitor edge too */
    glass_set_edges(1, 1);                                   /* both ends touch the monitor edge: no side texture */
    glass_set_noblur((int)C.noblur);                         /* "No blur" setting: only the edge lines stay */
    blur_bar_rgb(px, (int)BW, (int)FH, 0, 0, (int)BW, (int)FH, 0, (int)(C.blur < 15 ? 15 : C.blur));
    glass_set_edges(0, 0); glass_set_noblur(0); glass_set_skip_bottom(0);
    FlipRows(px, BW, FH);
    for (yy = 0; yy < BH; yy++) for (xx = 0; xx < BW; xx += 4) { UBYTE *q = px + ((size_t)yy * BW + xx) * 3; sum += (q[0] * 30 + q[1] * 59 + q[2] * 11) / 100; cnt++; }
    lum = cnt ? (LONG)(sum / cnt) : 255;
    effLight = (C.light == 0) ? (lum < 135) : (C.light == 2);
    BarRings(px);

    if (C.menu)                                              /* the glass button with the rings, baked into the bar */
    {
        UBYTE *hot = AllocVec((ULONG)(BtnW * BtnH * 3), MEMF_ANY);
        LONG lw = (BtnH * 56) / 100 * LOGO_W / LOGO_H, lh = (BtnH * 56) / 100, y;
        if (hot)
        {
            for (y = 0; y < BtnH; y++) CopyMem(px + ((size_t)(BtnY + y) * BW + BtnX) * 3, hot + (size_t)y * BtnW * 3, (ULONG)(BtnW * 3));
            GlassPill(hot, BtnW, 0, 0, BtnW, BtnH, 1);
            DrawLogo(hot, BtnW, (BtnW - lw) / 2, (BtnH - lh) / 2, lw, lh, effLight);
            bmHot = AllocBitMap(BtnW, BtnH, GetBitMapAttr(bmBar, BMA_DEPTH), BMF_MINPLANES | BMF_CLEAR, bmBar);
            if (bmHot) { InitRastPort(&rpHot); rpHot.BitMap = bmHot; rpHot.Layer = NULL; WritePixelArray(hot, 0, 0, BtnW * 3, &rpHot, 0, 0, BtnW, BtnH, RECTFMT_RGB); }
            FreeVec(hot);
        }
        GlassPill(px, BW, BtnX, BtnY, BtnW, BtnH, 0);
        DrawLogo(px, BW, BtnX + (BtnW - lw) / 2, BtnY + (BtnH - lh) / 2, lw, lh, effLight);
    }
    WritePixelArray(px, 0, 0, BW * 3, &rpBar, 0, 0, BW, FH, RECTFMT_RGB);
    FreeVec(px);
}

/* ---------------------------------------------------------------- opening animation */
static LONG BounceOut(LONG t)
{
    LONG u;
    if (t < 364)  return (LONG)((7563L * t * t) / 1000000L);
    if (t < 727)  { u = t - 545; return (LONG)(((7563L * u * u) / 1000000L) + 750); }
    if (t < 909)  { u = t - 818; return (LONG)(((7563L * u * u) / 1000000L) + 937); }
    u = t - 955; return (LONG)(((7563L * u * u) / 1000000L) + 984);
}

static void PlayAnim(void)
{
    LONG n, i, t, e, vis, k, depth;
    struct BitMap *bmF;
    struct RastPort rpF;
    UBYTE *pa = NULL, *pb = NULL, *pf = NULL;

    if (C.anim == 0 || !bar) return;
    depth = GetBitMapAttr(bmBar, BMA_DEPTH);
    n = 24 / Clamp(C.speed, 1, 5);
    if (n < 4) n = 4;

    bmF = AllocBitMap(BW, FH, depth, BMF_MINPLANES, bmBar);        /* finished bar incl. text */
    if (!bmF) return;
    InitRastPort(&rpF); rpF.BitMap = bmF; rpF.Layer = NULL;
    SetFont(&rpF, scr->RastPort.Font);
    Layout();
    BltBitMapRastPort(bmBar, 0, 0, &rpF, 0, 0, BW, FH, 0xC0);
    DrawContent(&rpF);

    BltBitMapRastPort(bmWall, 0, 0, bar->RPort, 0, 0, BW, FH, 0xC0);   /* start from the bare wallpaper */

    if (C.anim == 3 && depth >= 15)                                    /* fade in */
    {
        pa = AllocVec((ULONG)(BW * FH * 3), MEMF_ANY);
        pb = AllocVec((ULONG)(BW * FH * 3), MEMF_ANY);
        pf = AllocVec((ULONG)(BW * FH * 3), MEMF_ANY);
        if (pa && pb && pf)
        {
            ReadPixelArray(pa, 0, 0, BW * 3, &rpWall, 0, 0, BW, FH, RECTFMT_RGB);
            ReadPixelArray(pb, 0, 0, BW * 3, &rpF, 0, 0, BW, FH, RECTFMT_RGB);
            for (i = 1; i <= n; i++)
            {
                t = (i * 256) / n;
                for (k = 0; k < BW * FH * 3; k++) pf[k] = (UBYTE)((pa[k] * (256 - t) + pb[k] * t) >> 8);
                WritePixelArray(pf, 0, 0, BW * 3, bar->RPort, 0, 0, BW, FH, RECTFMT_RGB);
                Delay(1);
            }
        }
    }
    else if (C.anim == 4)                                              /* wipe from the left */
    {
        for (i = 1; i <= n; i++)
        {
            t = (i * 1000) / n;
            e = 1000 - ((1000 - t) * (1000 - t) / 1000) * (1000 - t) / 1000;
            vis = Clamp((BW * e) / 1000, 0, BW);
            if (vis > 0) BltBitMapRastPort(bmF, 0, 0, bar->RPort, 0, 0, vis, FH, 0xC0);
            Delay(1);
        }
    }
    else                                                               /* slide down (1) or slide down + bounce (2) */
    {
        for (i = 1; i <= n; i++)
        {
            t = (i * 1000) / n;
            e = (C.anim == 2) ? BounceOut(t) : 1000 - ((1000 - t) * (1000 - t) / 1000) * (1000 - t) / 1000;
            vis = Clamp((FH * Clamp(e, 0, 1000)) / 1000, 0, FH);
            if (vis < FH) BltBitMapRastPort(bmWall, 0, vis, bar->RPort, 0, vis, BW, FH - vis, 0xC0);
            if (vis > 0)  BltBitMapRastPort(bmF, 0, FH - vis, bar->RPort, 0, 0, BW, vis, 0xC0);
            Delay(1);
        }
    }
    FreeVec(pa); FreeVec(pb); FreeVec(pf);
    FreeBitMap(bmF);
}

/* dragging the bar pulls the whole screen down (like the Amiga screen title bar), to look at the screens behind the Workbench */
static BOOL Dragging = FALSE;
static LONG DragTop = 0, DragDisp = 0;
static ULONG LastEmptyClick = 0;
static void DragTo(WORD my)
{
    LONG disp, target;
    if (!scr) return;
    disp = scr->TopEdge + my;
    target = DragTop + (disp - DragDisp);
    if (target < 0) target = 0;
    if (target > scr->Height - 6) target = scr->Height - 6;
    if (target != scr->TopEdge) ScreenPosition(scr, SPOS_ABSOLUTE, 0, target, 0, 0);
}

/* ---------------------------------------------------------------- open / close the bar window */
static BOOL OpenBar(BOOL animate)
{
    Dragging = FALSE;
    if (bar) { CloseWindow(bar); bar = NULL; }
    BW = scr->Width;
    BH = (C.height > 0) ? C.height : scr->BarHeight + 1;
    if (BH < 20) BH = 20;
    FH = BH;
    if (!AllocBitmaps()) return FALSE;
    CalcButton();
    CaptureWallpaper();
    BuildGlass();
    Tray_SetLight((int)effLight);
    MakePens();

    bar = OpenWindowTags(NULL,
        WA_Left, 0, WA_Top, 0, WA_Width, BW, WA_Height, FH,
        WA_Borderless, TRUE, WA_Activate, FALSE, WA_RMBTrap, TRUE,
        WA_ShapeRegion, (IPTR)MakeShape(),
        WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE,
        WA_ReportMouse, TRUE,
        TAG_DONE);
    if (!bar) return FALSE;
    { char v[12]; int k = (int)FH, d = 0, p = 0; char t[12]; if (k <= 0) k = 1; while (k) { t[d++] = (char)('0' + k % 10); k /= 10; } while (d) v[p++] = t[--d]; v[p] = 0;
      SetVar((CONST_STRPTR)"SanpOS/ReserveTop", (CONST_STRPTR)v, -1, GVF_GLOBAL_ONLY); }     /* WinMax keeps maximized windows below the bar */

    Layout();
    if (animate) PlayAnim();
    Redraw();
    return TRUE;
}

/* ---------------------------------------------------------------- notifications and timer */
struct Watch { struct MsgPort *port; struct NotifyRequest *req; ULONG mask; };

static void StartWatch(struct Watch *w, const char *name)
{
    w->port = CreateMsgPort();
    w->req = NULL; w->mask = 0;
    if (!w->port) return;
    w->req = AllocVec(sizeof(struct NotifyRequest), MEMF_CLEAR);
    if (!w->req) return;
    w->req->nr_Name = (STRPTR)name;
    w->req->nr_Flags = NRF_SEND_MESSAGE;
    w->req->nr_stuff.nr_Msg.nr_Port = w->port;
    if (StartNotify(w->req) != DOSFALSE) w->mask = 1UL << w->port->mp_SigBit;
    else { FreeVec(w->req); w->req = NULL; }
}

static BOOL DrainWatch(struct Watch *w)
{
    struct Message *m; BOOL any = FALSE;
    if (!w->port) return FALSE;
    while ((m = GetMsg(w->port))) { ReplyMsg(m); any = TRUE; }
    return any;
}

static void StopWatch(struct Watch *w)
{
    if (w->req) { EndNotify(w->req); FreeVec(w->req); w->req = NULL; }
    if (w->port) { struct Message *m; while ((m = GetMsg(w->port))) ReplyMsg(m); DeleteMsgPort(w->port); w->port = NULL; }
}

static ULONG NowMs(void)
{
    ULONG s, m;
    CurrentTime(&s, &m);
    return (s % 1000000UL) * 1000UL + m / 1000UL;
}

static BOOL OpenBar(BOOL animate);
static void Redraw(void);

static void Action(int pm)
{
    switch (pm)
    {
        case PM_CFG:    App_Open(APP_CFG); break;
        case PM_LPREFS: App_Open(APP_LPREFS); break;
        case PM_SIDE:   Side_SetEnabled(!Side_GetEnabled()); break;
        case PM_SPREFS: App_Open(APP_SPREFS); break;
        case PM_QUICK:  App_Open(APP_QUICK); break;
        case PM_NET:    App_Open(APP_NET); break;
        case PM_BT:     App_Open(APP_BT); break;
        case PM_BATT:   App_Open(APP_BATT); break;
        case PM_CAL:    App_Open(APP_CAL); break;
        case PM_AIR:    Air_Set(!Air_Get()); Tray_Poll(TRUE); Redraw(); break;
        case PM_RELOAD: LoadCfg(); LoadItems(); Tray_Poll(TRUE); OpenBar(TRUE); break;
        case PM_QUIT:   wb_quit = TRUE; break;
    }
}

int topbar_main(void)
{
    struct Watch wCfg = { 0 }, wWall = { 0 };
    struct MsgPort *tport = NULL;
    struct timerequest *treq = NULL;
    ULONG tmask = 0, sigs, closedAt = 0, snMask = 0;
    BOOL first = TRUE;
    struct MsgPort *snPort = NULL;
    APTR snHandle = NULL;
    int pendingOpen = 0;

    EnsureDir(CFG_DIR_ENV);
    EnsureDir(CFG_DIR_ENVARC);
    if (!LoadCfg()) { DefaultCfg(); WriteCfgFile(CFG_ENV); WriteCfgFile(CFG_ENVARC); }
    LoadItems();

    if (boot_stage == BOOT_DONE) Delay(150);      /* started later: give Wanderer time to draw the wallpaper first */
    else Boot_Wait(BOOT_BARS);                    /* start-up sequence: the bars come in after the wallpaper fade */

    scr = LockPubScreen(NULL);
    if (!scr) { puts("SanpOSTopBar: cannot lock the public screen"); return RETURN_FAIL; }
    cm = scr->ViewPort.ColorMap;

    Panel_InitVolume();
    StartWatch(&wCfg, CFG_ENV);
    StartWatch(&wWall, WALL_PREFS);

    tport = CreateMsgPort();
    if (tport) treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest));
    if (treq && OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)treq, 0) == 0)
    {
        treq->tr_node.io_Command = TR_ADDREQUEST;
        treq->tr_time.tv_secs = 1; treq->tr_time.tv_micro = 0;
        SendIO((struct IORequest *)treq);
        tmask = 1UL << tport->mp_SigBit;
    }
    else if (treq) { DeleteIORequest((struct IORequest *)treq); treq = NULL; }

    Tray_Poll(TRUE);
    if (!OpenBar(first))
    {
        puts("SanpOSTopBar: could not open the bar");
        ShowTitle(scr, TRUE);
        goto bail;
    }
    first = FALSE;
    boot_top_up = TRUE;

    /* Workbench screen reset (resolution change): close the bar before the screen closes, bring it back after */
    snPort = CreateMsgPort();
    if (snPort)
    {
        snHandle = StartScreenNotifyTags(SNA_Notify, SNOTIFY_WAIT_REPLY | SNOTIFY_BEFORE_CLOSEWB | SNOTIFY_AFTER_OPENWB,
                                         SNA_MsgPort, (IPTR)snPort, SNA_Priority, 0, TAG_END);
        if (snHandle) snMask = 1UL << snPort->mp_SigBit;
    }

    for (;;)
    {
        if (wb_quit) break;
        sigs = Wait((bar ? (1UL << bar->UserPort->mp_SigBit) : 0) | tmask | snMask | wCfg.mask | wWall.mask | SIGBREAKF_CTRL_C);

        if (snMask && (sigs & snMask))
        {
            struct ScreenNotifyMessage *nm;
            while ((nm = (struct ScreenNotifyMessage *)GetMsg(snPort)))
            {
                if (nm->snm_Class == SNOTIFY_BEFORE_CLOSEWB)
                {
                    if (bar) { CloseWindow(bar); bar = NULL; }
                    FreeBitmaps(); FreePens();
                    if (scr) { UnlockPubScreen(NULL, scr); scr = NULL; }
                    pendingOpen = 0;
                }
                else if (nm->snm_Class == SNOTIFY_AFTER_OPENWB)
                {
                    scr = LockPubScreen(NULL);
                    if (scr) { cm = scr->ViewPort.ColorMap; pendingOpen = 2; }   /* reopen in ~2 s, after the desktop has drawn its wallpaper */
                }
                ReplyMsg((struct Message *)nm);
            }
        }

        if ((sigs & SIGBREAKF_CTRL_C) || wb_quit) break;

        if (bar && (sigs & (1UL << bar->UserPort->mp_SigBit)))
        {
            struct IntuiMessage *msg;
            while ((msg = (struct IntuiMessage *)GetMsg(bar->UserPort)))
            {
                ULONG cl = msg->Class; UWORD code = msg->Code; WORD mx = msg->MouseX, my = msg->MouseY;
                ReplyMsg((struct Message *)msg);
                if (cl == IDCMP_MOUSEMOVE && Dragging) DragTo(my);
                else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP && Dragging)
                {
                    Dragging = FALSE;
                    if (scr && scr->TopEdge > 0 && scr->TopEdge < 24) ScreenPosition(scr, SPOS_ABSOLUTE, 0, 0, 0, 0);     /* nearly back: snap to the top */
                }
                else if (cl == IDCMP_MOUSEMOVE && C.menu)
                {
                    BOOL in = (mx >= BtnX && mx < BtnX + BtnW && my >= BtnY && my < BtnY + BtnH);
                    if (in != BtnHot) { BtnHot = in; Redraw(); }
                }
                else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTDOWN)
                {
                    int ti;
                    if (C.menu && mx >= BtnX && mx < BtnX + BtnW && my >= BtnY && my < BtnY + BtnH)
                    {
                        if (NowMs() - closedAt > 450)
                        {
                            BtnHot = TRUE; Redraw();
                            Panel_Run();
                            closedAt = NowMs();
                            BtnHot = FALSE; Redraw();
                        }
                    }
                    else if ((ti = Tray_Hit(mx, my)) != 0)
                    {
                        if (ti == TI_NET || ti == TI_BT)
                        {
                            if (NowMs() - closedAt > 450) { QP_Run(ti == TI_NET ? QP_NET : QP_BT, mx); closedAt = NowMs(); }
                        }
                        else if (ti == TI_BAT) App_Open(APP_BATT);
                        else if (ti == TI_AIR) Action(PM_AIR);
                        else if (ti == TI_INP) RunCmd("SYS:Prefs/Input");
                        else if (ti == TI_SCR) RunCmd("SYS:Prefs/ScreenMode");
                        else if (ti == TI_DEPTH) { if (scr) ScreenToBack(scr); }                      /* the screen depth gadget: send the Workbench screen to the back */
                    }
                    else if (ClockW > 0 && mx >= ClockX - 6 && mx < ClockX + ClockW + 6) { if (NowMs() - closedAt > 450) { QP_Run(QP_CAL, ClockX + ClockW / 2); closedAt = NowMs(); } }   /* click the date / time */
                    else if (scr)                                                                  /* empty part of the bar: drag the screen (double click = back to the top) */
                    {
                        ULONG now = NowMs();
                        if (now - LastEmptyClick < 400 && scr->TopEdge > 0) { ScreenPosition(scr, SPOS_ABSOLUTE, 0, 0, 0, 0); LastEmptyClick = 0; }
                        else { Dragging = TRUE; DragTop = scr->TopEdge; DragDisp = scr->TopEdge + my; LastEmptyClick = now; }
                    }
                }
                else if (cl == IDCMP_MOUSEBUTTONS && code == MENUDOWN)                                           /* right click: the bar's own menu */
                {
                    int r = Popup_Run(mx, BH + 2, (int)effLight);
                    closedAt = NowMs();
                    if (r) Action(r);
                }
                if (wb_quit) break;
            }
        }

        if (tmask && (sigs & tmask))
        {
            while (GetMsg(tport)) { }
            treq->tr_time.tv_secs = 1; treq->tr_time.tv_micro = 0;
            SendIO((struct IORequest *)treq);
            if (bar) Tick();
            else if (pendingOpen && scr && --pendingOpen == 0) { Tray_Poll(TRUE); OpenBar(FALSE); }
        }

        if (wCfg.mask && DrainWatch(&wCfg))
        {
            Delay(5);
            LoadCfg();
            OpenBar(TRUE);                         /* settings changed: rebuild and replay the animation */
        }

        if (wWall.mask && DrainWatch(&wWall))
        {
            Delay(25);
            OpenBar(FALSE);                        /* new wallpaper: recapture */
        }
    }

    if (bar) { CloseWindow(bar); bar = NULL; }
    if (scr) ShowTitle(scr, TRUE);

bail:
    if (snHandle) EndScreenNotify(snHandle);
    if (snPort) { struct Message *m; while ((m = GetMsg(snPort))) ReplyMsg(m); DeleteMsgPort(snPort); }
    if (treq) { AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq); CloseDevice((struct IORequest *)treq); DeleteIORequest((struct IORequest *)treq); }
    if (tport) DeleteMsgPort(tport);
    StopWatch(&wCfg);
    StopWatch(&wWall);
    Panel_Cleanup();
    FreeBitmaps();
    FreePens();
    if (scr) UnlockPubScreen(NULL, scr);
    return RETURN_OK;
}

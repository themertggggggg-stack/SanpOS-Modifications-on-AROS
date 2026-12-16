/*
 * panel.c - the SanpOS slide-in glass menu (opened by the ring button at the right end of the top bar).
 *
 * The panel is ONE borderless window the size of the strip it covers.  Its picture is built in memory:
 * the desktop behind it is captured, blurred and tinted with the TopBar settings, the card (rounded, with
 * the Launcher's two edge lines) is composed on top, then widgets are drawn as glass.  The slide-in is done
 * by blitting that picture, not by moving the window.
 *
 * Pages:  0 main (Customise / Settings / Power, volume, program tiles)
 *         1 manage programs (button size, reorder, remove, add)       2 power (shut down / restart)
 */
#include "topbar.h"
#include "wbmod.h"
#include "logo.h"
#include <proto/workbench.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <proto/icon.h>

#ifdef USE_AHI
#include <devices/ahi.h>
#include <proto/ahi.h>
#include <math.h>
struct Library *AHIBase = NULL;
static struct MsgPort *ahiPort = NULL;
static struct AHIRequest *ahiReq = NULL;
static ULONG volLast = 0;
static void VolLog(const char *fmt, long a, long b, long c)
{
    static int n = 0; char line[160]; BPTR f;
    if (n++ > 60) return;
    snprintf(line, sizeof line, fmt, a, b, c); strcat(line, "\n");
    f = Open("RAM:SanpVol.log", MODE_READWRITE);
    if (f) { Seek(f, 0, OFFSET_END); Write(f, line, strlen(line)); Close(f); }
}
#endif

#define VOL_ENV    "ENV:SanpOS/Volume"
#define VOL_ENVARC "ENVARC:SanpOS/Volume"
#define MAXHIT 160
#define MAXTXT 200

static int powerPending = 0;                   /* 1 = shut down, 2 = restart: asked in the panel, carried out after it closed */
enum { H_CUSTOM = 1, H_SETTINGS, H_POWER, H_SLIDER, H_PROG, H_EDIT, H_BACK, H_SIZE, H_UP, H_DOWN, H_DEL, H_ADD, H_SHUT, H_REBOOT, H_WIDGETS };
enum { G_GEAR, G_POWER, G_SLIDERS, G_BACK, G_UP, G_DOWN, G_X, G_PLUS, G_RESTART };

struct Hit { LONG x, y, w, h; int id, arg; };
struct Txt { LONG x, cy; char s[64]; LONG pen; LONG maxw; int align; };

static struct Window *pw;
static LONG MAXWH, WX, WY, WW, WH, CARD, MG = 10, RAD = 18, PAD = 16;
static UBYTE *baseBuf, *workBuf, *deskBuf, *gBuf;
static struct BitMap *bmDesk, *bmPanel;
static struct RastPort rpDesk, rpPanel;
static LONG pText = -1, pDim = -1;
static BOOL pensOK, effLight, busy, wantClose;
static int page, hoverId, hoverArg, dragging;
static LONG scroll, scrollMax, clipY0, clipY1, sliderX0, sliderX1;
static LONG volume = 70;
static struct Hit hits[MAXHIT]; static int nh;
static struct Txt txts[MAXTXT]; static int nt;

/* ------------------------------------------------------------------ volume */
/* Sets the sound card's master output volume through AHI. A short-lived control is allocated for each change, so
   programs can still use the card; the mode is named explicitly (AHI resets the volume when the *default* id is allocated). */
#ifdef USE_AHI
static void DoApplyVolume(void)
{
    struct TagItem t[3]; struct AHIAudioCtrl *ctrl; ULONG id = AHI_INVALID_ID, mn = 0, mx = 0;
    if (!AHIBase) return;
    { struct TagItem q[2]; q[0].ti_Tag = AHIDB_AudioID; q[0].ti_Data = (IPTR)&id; q[1].ti_Tag = TAG_DONE; q[1].ti_Data = 0; AHI_GetAudioAttrsA(AHI_DEFAULT_ID, NULL, q); }
    if (id == AHI_INVALID_ID || id == AHI_DEFAULT_ID) { VolLog("volume: no audio mode (id=%lx)", (long)id, 0, 0); return; }
    t[0].ti_Tag = AHIA_AudioID; t[0].ti_Data = id; t[1].ti_Tag = TAG_DONE; t[1].ti_Data = 0;
    ctrl = AHI_AllocAudioA(t);
    if (!ctrl) { VolLog("volume: could not open the audio hardware (mode %lx)", (long)id, 0, 0); return; }
    { struct TagItem q[3]; q[0].ti_Tag = AHIDB_MinOutputVolume; q[0].ti_Data = (IPTR)&mn; q[1].ti_Tag = AHIDB_MaxOutputVolume; q[1].ti_Data = (IPTR)&mx; q[2].ti_Tag = TAG_DONE; q[2].ti_Data = 0; AHI_GetAudioAttrsA(AHI_INVALID_ID, ctrl, q); }
    if (mx > mn)
    {
        double dmx = 20.0 * log10((double)mx / 65536.0), dmn = mn ? 20.0 * log10((double)mn / 65536.0) : dmx - 60.0, v;
        ULONG fx;
        if (dmn < dmx - 60.0) dmn = dmx - 60.0;
        v = volume <= 0 ? 0.0 : pow(10.0, (dmn + (dmx - dmn) * (double)volume / 100.0) / 20.0) * 65536.0;
        fx = volume <= 0 ? mn : (ULONG)v;
        if (fx < mn) fx = mn; if (fx > mx) fx = mx;
        { struct TagItem q[2]; q[0].ti_Tag = AHIC_OutputVolume; q[0].ti_Data = fx; q[1].ti_Tag = TAG_DONE; q[1].ti_Data = 0; AHI_ControlAudioA(ctrl, q); }
        VolLog("volume %ld%% -> %lx (range %lx..%lx)", (long)volume, (long)fx, (long)mn);
    }
    else VolLog("volume: this sound card has no master volume (range %lx..%lx)", (long)mn, (long)mx, 0);
    AHI_FreeAudio(ctrl);
}
#endif

static void ApplyVolume(void)
{
#ifdef USE_AHI
    ULONG s, m, now; CurrentTime(&s, &m); now = (s % 1000000UL) * 1000UL + m / 1000UL;
    if (now - volLast < 90) return;                 /* dragging: not more often than ~11 times a second; the last value is set on release */
    volLast = now;
    DoApplyVolume();
#endif
}

static void SaveVolume(void)
{
    BPTR f; char b[16];
    snprintf(b, sizeof(b), "%ld\n", (long)volume);
#ifdef USE_AHI
    DoApplyVolume();
#endif
    f = Open(VOL_ENV, MODE_NEWFILE);    if (f) { FPuts(f, b); Close(f); }
    f = Open(VOL_ENVARC, MODE_NEWFILE); if (f) { FPuts(f, b); Close(f); }
}

void Panel_InitVolume(void)
{
    BPTR f = Open(VOL_ENVARC, MODE_OLDFILE);
    if (f) { char b[16]; if (FGets(f, b, sizeof(b))) volume = Clamp(atoi(b), 0, 100); Close(f); }
#ifdef USE_AHI
    ahiPort = CreateMsgPort();
    if (ahiPort) ahiReq = (struct AHIRequest *)CreateIORequest(ahiPort, sizeof(struct AHIRequest));
    if (ahiReq)
    {
        ahiReq->ahir_Version = 4;
        if (OpenDevice((STRPTR)AHINAME, AHI_NO_UNIT, (struct IORequest *)ahiReq, 0) == 0)
            AHIBase = (struct Library *)ahiReq->ahir_Std.io_Device;
        else VolLog("volume: ahi.device would not open", 0, 0, 0);
    }
    volLast = 0;
    DoApplyVolume();                                /* the saved level, at every start */
#endif
}

void Panel_Cleanup(void)
{
#ifdef USE_AHI
    if (ahiReq) { if (AHIBase) CloseDevice((struct IORequest *)ahiReq); DeleteIORequest((struct IORequest *)ahiReq); ahiReq = NULL; AHIBase = NULL; }
    if (ahiPort) { DeleteMsgPort(ahiPort); ahiPort = NULL; }
#endif
}

/* ------------------------------------------------------------------ small drawing kit (RGB work buffer) */
static float Fclamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* frosted box: white veil + the two edge lines, clipped to [clipY0, clipY1) */
static void Box(LONG x, LONG y, LONG w, LONG h, LONG r, float veil, float edge)
{
    LONG xx, yy, c, ya = y > clipY0 ? y : clipY0, yb = (y + h < clipY1) ? y + h : clipY1;
    float cx = x + w / 2.0f, cy = y + h / 2.0f;
    if (r > h / 2) r = h / 2;
    if (r > w / 2) r = w / 2;
    if (!effLight) { /* veil as given */ } else veil *= 0.55f;
    for (yy = ya; yy < yb; yy++)
        for (xx = (x < 0 ? 0 : x); xx < x + w && xx < WW; xx++)
        {
            float d = SdfRR(xx + 0.5f, yy + 0.5f, cx, cy, w / 2.0f, h / 2.0f, (float)r);
            float cov = Fclamp(0.5f - d, 0, 1), t = -d, a, w1, w2, hi, lo;
            UBYTE *p = workBuf + ((size_t)yy * WW + xx) * 3;
            if (cov <= 0) continue;
            a = veil * cov;
            hi = t + 0.5f; lo = t - 0.5f; if (lo < 0) lo = 0;
            w1 = (hi < 1 ? hi : 1) - lo; if (w1 < 0) w1 = 0;
            lo = t - 0.5f; if (lo < 1) lo = 1;
            w2 = (hi < 2 ? hi : 2) - lo; if (w2 < 0) w2 = 0;
            for (c = 0; c < 3; c++)
            {
                float v = p[c] + (255 - p[c]) * a;
                v = v * (1 - 0.20f * edge * w1) + 0.20f * edge * w1 * (v * 0.55f);
                v = v * (1 - 0.32f * edge * w2) + 0.32f * edge * w2 * (v + (255 - v) * 0.55f);
                p[c] = (UBYTE)Fclamp(v + 0.5f, 0, 255);
            }
        }
}

static int GMask(int k, float u, float v)
{
    float rho = sqrtf(u * u + v * v), ang = atan2f(v, u), vc, uc, a;
    switch (k)
    {
    case G_GEAR:
        if (rho < 0.42f) return 0;
        if (rho <= 0.68f) return 1;
        if (rho > 0.95f) return 0;
        a = fmodf(ang + 6.2831853f, 0.7853982f);
        return a < 0.40f;
    case G_POWER:
        if (rho >= 0.62f && rho <= 0.84f && !(fabsf(u) < 0.24f && v < 0)) return 1;
        return (fabsf(u) <= 0.11f && v >= -0.95f && v <= -0.10f);
    case G_SLIDERS:
    {
        static const float ly[3] = { -0.55f, 0.0f, 0.55f }, kx[3] = { -0.35f, 0.40f, -0.10f };
        int i;
        for (i = 0; i < 3; i++)
        {
            float dx = u - kx[i], dy = v - ly[i];
            if (dx * dx + dy * dy <= 0.07f) return 1;
            if (fabsf(dy) <= 0.07f && fabsf(u) <= 0.9f) return 1;
        }
        return 0;
    }
    case G_RESTART:
        if (rho >= 0.58f && rho <= 0.82f && !(ang > -1.6f && ang < -0.15f)) return 1;
        return (u >= 0.05f && u <= 0.62f && fabsf(v + 0.70f) <= (0.62f - u) * 0.62f);
    case G_BACK:
        if (fabsf(v) > 0.7f) return 0;
        uc = -0.45f + 0.8f * fabsf(v);
        return fabsf(u - uc) <= 0.16f;
    case G_UP:
        if (fabsf(u) > 0.7f) return 0;
        vc = -0.30f + 0.8f * fabsf(u);
        return fabsf(v - vc) <= 0.16f;
    case G_DOWN:
        if (fabsf(u) > 0.7f) return 0;
        vc = 0.30f - 0.8f * fabsf(u);
        return fabsf(v - vc) <= 0.16f;
    case G_X:
        return fabsf(u) <= 0.7f && fabsf(v) <= 0.7f && (fabsf(u - v) <= 0.15f || fabsf(u + v) <= 0.15f);
    case G_PLUS:
        return (fabsf(u) <= 0.13f && fabsf(v) <= 0.75f) || (fabsf(v) <= 0.13f && fabsf(u) <= 0.75f);
    }
    return 0;
}

static void Glyph(int k, float cx, float cy, float sz, float alpha)
{
    LONG x0 = (LONG)(cx - sz) - 1, x1 = (LONG)(cx + sz) + 2, y0 = (LONG)(cy - sz) - 1, y1 = (LONG)(cy + sz) + 2, x, y, c;
    float tc = effLight ? 246.0f : 28.0f;
    for (y = y0; y < y1; y++)
    {
        if (y < clipY0 || y >= clipY1 || y < 0 || y >= WH) continue;
        for (x = x0; x < x1; x++)
        {
            int sx, sy, n = 0;
            float cov;
            UBYTE *p;
            if (x < 0 || x >= WW) continue;
            for (sy = 0; sy < 2; sy++) for (sx = 0; sx < 2; sx++)
                n += GMask(k, (x + 0.25f + 0.5f * sx - cx) / sz, (y + 0.25f + 0.5f * sy - cy) / sz);
            if (!n) continue;
            cov = (n / 4.0f) * alpha;
            p = workBuf + ((size_t)y * WW + x) * 3;
            for (c = 0; c < 3; c++) p[c] = (UBYTE)(p[c] * (1 - cov) + tc * cov + 0.5f);
        }
    }
}

static void T(LONG x, LONG cy, const char *s, LONG pen, LONG maxw, int align)
{
    if (nt >= MAXTXT || cy - 9 < clipY0 || cy + 9 > clipY1) return;
    txts[nt].x = x; txts[nt].cy = cy; txts[nt].pen = pen; txts[nt].maxw = maxw; txts[nt].align = align;
    strncpy(txts[nt].s, s, sizeof(txts[nt].s) - 1); txts[nt].s[sizeof(txts[nt].s) - 1] = 0;
    nt++;
}

static BOOL IsHot(int id, int arg) { return hoverId == id && hoverArg == arg; }

/* glass button + hit area */
static void Btn(int id, int arg, LONG x, LONG y, LONG w, LONG h, LONG r, float veil)
{
    LONG ya = y > clipY0 ? y : clipY0, yb = (y + h < clipY1) ? y + h : clipY1;
    Box(x, y, w, h, r, IsHot(id, arg) ? veil + 0.28f : veil, 1.0f);
    if (yb > ya && nh < MAXHIT)
    {
        hits[nh].x = x; hits[nh].y = ya; hits[nh].w = w; hits[nh].h = yb - ya; hits[nh].id = id; hits[nh].arg = arg; nh++;
    }
}


/* ------------------------------------------------------------------ program icons */
struct Icn { UBYTE *px; int w, h; UBYTE *sp; int sw, sh, sS; BOOL tried; };
static struct Icn ic[MAXITEMS];

static void FreeIcn(int i)
{
    FreeVec(ic[i].px); FreeVec(ic[i].sp);
    ic[i].px = ic[i].sp = NULL; ic[i].w = ic[i].h = ic[i].sw = ic[i].sh = ic[i].sS = 0; ic[i].tried = FALSE;
}

static void FreeIcons(void) { int i; for (i = 0; i < MAXITEMS; i++) FreeIcn(i); }

static void CmdPath(const char *cmd, char *out, int n)
{
    int k = 0;
    if (*cmd == '"') { cmd++; while (*cmd && *cmd != '"' && k < n - 1) out[k++] = *cmd++; }
    else             { while (*cmd && *cmd != ' ' && k < n - 1) out[k++] = *cmd++; }
    out[k] = 0;
}

/* draw the program's icon twice (on black, on white) to recover its alpha, keep RGBA at natural size */
static void LoadIcon(int i)
{
    struct DiskObject *d;
    struct TagItem gt[2];
    char path[CMDL];
    LONG w = 0, h = 0, depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH), pass, k;
    struct TagItem ct[3], dt[3];
    struct BitMap *bm;
    struct RastPort rp;
    UBYTE *b0, *b1;

    ic[i].tried = TRUE;
    if (depth < 15) return;
    CmdPath(items[i].cmd, path, sizeof(path));
    if (!path[0]) return;
    gt[0].ti_Tag = ICONGETA_FailIfUnavailable; gt[0].ti_Data = FALSE;
    gt[1].ti_Tag = TAG_DONE; gt[1].ti_Data = 0;
    d = GetIconTagList((CONST_STRPTR)path, gt);
    if (!d) return;
    LayoutIconA(d, scr, NULL);
    ct[0].ti_Tag = ICONCTRLA_GetWidth;  ct[0].ti_Data = (IPTR)&w;
    ct[1].ti_Tag = ICONCTRLA_GetHeight; ct[1].ti_Data = (IPTR)&h;
    ct[2].ti_Tag = TAG_DONE;            ct[2].ti_Data = 0;
    IconControlA(d, ct);
    if (w < 8 || h < 8 || w > 128 || h > 128) { FreeDiskObject(d); return; }

    bm = AllocBitMap(w, h, depth, BMF_MINPLANES, scr->RastPort.BitMap);
    b0 = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    b1 = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    ic[i].px = AllocVec((ULONG)(w * h * 4), MEMF_ANY);
    if (!bm || !b0 || !b1 || !ic[i].px) { if (bm) FreeBitMap(bm); FreeVec(b0); FreeVec(b1); FreeVec(ic[i].px); ic[i].px = NULL; FreeDiskObject(d); return; }
    InitRastPort(&rp); rp.BitMap = bm; rp.Layer = NULL;
    dt[0].ti_Tag = ICONDRAWA_EraseBackground; dt[0].ti_Data = FALSE;
    dt[1].ti_Tag = ICONDRAWA_Borderless;      dt[1].ti_Data = TRUE;
    dt[2].ti_Tag = TAG_DONE;                  dt[2].ti_Data = 0;
    for (pass = 0; pass < 2; pass++)
    {
        UBYTE *b = pass ? b1 : b0;
        memset(b, pass ? 255 : 0, (size_t)(w * h * 3));
        WritePixelArray(b, 0, 0, w * 3, &rp, 0, 0, w, h, RECTFMT_RGB);
        DrawIconStateA(&rp, d, NULL, 0, 0, IDS_NORMAL, dt);
        ReadPixelArray(b, 0, 0, w * 3, &rp, 0, 0, w, h, RECTFMT_RGB);
    }
    for (k = 0; k < w * h; k++)
    {
        int c; float diff = 0, a, v;
        for (c = 0; c < 3; c++) diff += (float)(b1[k * 3 + c] - b0[k * 3 + c]);
        a = 1.0f - diff / (3 * 255.0f);
        a = Fclamp(a, 0, 1);
        for (c = 0; c < 3; c++) { v = a > 0.02f ? b0[k * 3 + c] / a : 0; ic[i].px[k * 4 + c] = (UBYTE)Fclamp(v, 0, 255); }
        ic[i].px[k * 4 + 3] = (UBYTE)(a * 255 + 0.5f);
    }
    ic[i].w = (int)w; ic[i].h = (int)h;
    FreeBitMap(bm); FreeVec(b0); FreeVec(b1); FreeDiskObject(d);
}

static void ScaleIcon(int i, int S)
{
    struct Icn *n = &ic[i];
    float sc = (float)S / (n->w > n->h ? n->w : n->h);
    int dw = (int)(n->w * sc + 0.5f), dh = (int)(n->h * sc + 0.5f), x, y, c;
    if (dw < 1) dw = 1;
    if (dh < 1) dh = 1;
    FreeVec(n->sp);
    n->sp = AllocVec((ULONG)(dw * dh * 4), MEMF_ANY);
    n->sw = dw; n->sh = dh; n->sS = S;
    if (!n->sp) return;
    for (y = 0; y < dh; y++)
        for (x = 0; x < dw; x++)
        {
            float fx0 = x / sc, fx1 = (x + 1) / sc, fy0 = y / sc, fy1 = (y + 1) / sc, acc[4] = { 0, 0, 0, 0 }, wsum = 0;
            int sx, sy;
            if (fx1 - fx0 < 1) { float m = (fx0 + fx1) / 2; fx0 = m - 0.5f; fx1 = m + 0.5f; }
            if (fy1 - fy0 < 1) { float m = (fy0 + fy1) / 2; fy0 = m - 0.5f; fy1 = m + 0.5f; }
            for (sy = (int)floorf(fy0); sy < (int)ceilf(fy1); sy++)
                for (sx = (int)floorf(fx0); sx < (int)ceilf(fx1); sx++)
                {
                    float wx = (sx + 1 < fx1 ? sx + 1 : fx1) - (sx > fx0 ? sx : fx0), wy = (sy + 1 < fy1 ? sy + 1 : fy1) - (sy > fy0 ? sy : fy0), wt, a;
                    int cx = sx < 0 ? 0 : (sx >= n->w ? n->w - 1 : sx), cy = sy < 0 ? 0 : (sy >= n->h ? n->h - 1 : sy);
                    const UBYTE *p = n->px + ((size_t)cy * n->w + cx) * 4;
                    if (wx <= 0 || wy <= 0) continue;
                    wt = wx * wy; a = p[3] / 255.0f;
                    for (c = 0; c < 3; c++) acc[c] += wt * a * p[c];
                    acc[3] += wt * a; wsum += wt;
                }
            {
                UBYTE *o = n->sp + ((size_t)y * dw + x) * 4;
                float a = wsum > 0 ? acc[3] / wsum : 0;
                for (c = 0; c < 3; c++) o[c] = (UBYTE)Fclamp(acc[3] > 0 ? acc[c] / acc[3] : 0, 0, 255);
                o[3] = (UBYTE)(a * 255 + 0.5f);
            }
        }
}

/* returns TRUE if an icon was drawn (centred on cx,cy, fitted into an SxS box) */
static BOOL DrawIcon(int i, LONG cx, LONG cy, int S)
{
    struct Icn *n = &ic[i];
    LONG x0, y0, x, y;
    int c;
    if (!n->tried) LoadIcon(i);
    if (!n->px) return FALSE;
    if (!n->sp || n->sS != S) ScaleIcon(i, S);
    if (!n->sp) return FALSE;
    x0 = cx - n->sw / 2; y0 = cy - n->sh / 2;
    for (y = 0; y < n->sh; y++)
    {
        LONG yy = y0 + y;
        if (yy < clipY0 || yy >= clipY1 || yy < 0 || yy >= WH) continue;
        for (x = 0; x < n->sw; x++)
        {
            LONG xx = x0 + x;
            const UBYTE *s = n->sp + ((size_t)y * n->sw + x) * 4;
            UBYTE *p;
            float a = s[3] / 255.0f;
            if (xx < 0 || xx >= WW || a <= 0) continue;
            p = workBuf + ((size_t)yy * WW + xx) * 3;
            for (c = 0; c < 3; c++) p[c] = (UBYTE)(p[c] * (1 - a) + s[c] * a + 0.5f);
        }
    }
    return TRUE;
}

static LONG TileH(void)   { return btnsize == 0 ? 74 : (btnsize == 1 ? 92 : 110); }
static LONG TileIcon(void){ return btnsize == 0 ? 34 : (btnsize == 1 ? 48 : 64); }
static LONG TileCols(void){ return btnsize == 0 ? 4 : (btnsize == 1 ? 3 : 2); }

/* the window height the current page needs (so the menu grows and shrinks with its content) */
static LONG NeedH(void)
{
    LONG h;
    if (page == 0)
    {
        LONG rows = (nitems + TileCols() - 1) / TileCols(), g = rows ? rows * (TileH() + 8) - 8 : 44;
        h = MG + 321 + g + PAD + MG;
    }
    else if (page == 1)
    {
        LONG g = nitems ? nitems * 50 - 6 : 30;
        h = MG + 168 + g + 12 + 44 + PAD + MG;
    }
    else h = MG + 14 + 34 + 28 + 68 + 12 + 68 + PAD + MG;
    return Clamp(h, 200, MAXWH);
}

static void Launch(int i)
{
    char path[CMDL];
    if (i < 0 || i >= nitems) return;
    CmdPath(items[i].cmd, path, sizeof(path));
    /* a plain program path: start it the way a double-click does (right stack, icon tool types, current dir) */
    if (path[0] && (items[i].cmd[0] == '"' ? items[i].cmd[strlen(path) + 2] == 0 : strchr(items[i].cmd, ' ') == NULL))
        if (OpenWorkbenchObjectA((CONST_STRPTR)path, NULL)) return;
    RunCmd(items[i].cmd);
}

/* ------------------------------------------------------------------ the pages */
static void Header(const char *title)
{
    LONG y = MG + 14;
    Btn(H_BACK, 0, PAD, y, 34, 34, 17, 0.40f);
    Glyph(G_BACK, PAD + 17 - 1, y + 17, 7.5f, 0.95f);
    T(PAD + 48, y + 17, title, pText, CARD - PAD - 60, 0);
}

static void PageMain(void)
{
    LONG cw = CARD - 2 * PAD, y = MG + 16, gap = 10, tw = (cw - 2 * gap) / 3, th = 84, i;
    static const char *names[3] = { "Customise", "Settings", "Power" };
    static const int ids[3] = { H_CUSTOM, H_SETTINGS, H_POWER };
    static const int gl[3] = { G_SLIDERS, G_GEAR, G_POWER };
    LONG gy0, gy1, cols, tgap = 8, tilew, tileh, rows, r;
    char pc[16];

    DrawLogo(workBuf, WW, PAD, y, 44, 25, effLight ? 1 : 0);
    T(PAD + 54, y + 13, "SanpOS", pText, 160, 0);
    y += 25 + 18;
    for (i = 0; i < 3; i++)
    {
        LONG x = PAD + i * (tw + gap);
        Btn(ids[i], 0, x, y, tw, th, 16, 0.34f);
        Glyph(gl[i], x + tw / 2.0f, y + 32, 13.0f, 0.95f);
        T(x + tw / 2, y + th - 17, names[i], pText, tw - 6, 1);
    }
    y += th + 20;

    /* volume */
    T(PAD, y + 8, "Volume", pText, 120, 0);
    snprintf(pc, sizeof(pc), "%ld%%", (long)volume);
    T(CARD - PAD, y + 8, pc, pDim, 60, 2);
    {
        LONG tx0 = PAD + 6, tx1 = CARD - PAD - 6, ty = y + 36, fw, kx;
        sliderX0 = tx0; sliderX1 = tx1;
        Box(tx0, ty - 3, tx1 - tx0, 7, 3, 0.30f, 1.0f);
        fw = (tx1 - tx0) * volume / 100;
        if (fw > 4) Box(tx0, ty - 3, fw, 7, 3, 0.80f, 1.0f);
        kx = tx0 + fw;
        Box(kx - 9, ty - 9, 18, 18, 9, effLight ? 1.6f : 0.95f, 1.0f);
        if (nh < MAXHIT) { hits[nh].x = PAD; hits[nh].y = ty - 14; hits[nh].w = cw; hits[nh].h = 28; hits[nh].id = H_SLIDER; hits[nh].arg = 0; nh++; }
    }
    y += 62;

    /* programs */
    T(PAD, y + 15, "Programs", pText, 140, 0);
    Btn(H_EDIT, 0, CARD - PAD - 32, y, 32, 32, 16, 0.34f);
    Glyph(G_GEAR, CARD - PAD - 16, y + 16, 8.5f, 0.95f);
    y += 44;

    gy0 = y; gy1 = WH - MG - PAD - 52;                 /* the last 52 px hold the widgets button */
    cols = TileCols();
    tileh = TileH();
    tilew = (cw - (cols - 1) * tgap) / cols;
    rows = (nitems + cols - 1) / cols;
    scrollMax = rows * (tileh + tgap) - tgap - (gy1 - gy0);
    if (scrollMax < 0) scrollMax = 0;
    scroll = Clamp(scroll, 0, scrollMax);
    clipY0 = gy0; clipY1 = gy1;
    if (nitems == 0) { T(PAD, gy0 + 16, "No programs yet.", pDim, cw, 0); T(PAD, gy0 + 38, "Press the gear above to add some.", pDim, cw, 0); }
    for (i = 0; i < nitems; i++)
    {
        LONG col = i % cols, x, ty, d;
        char ch[2] = { 0, 0 };
        r = i / cols;
        x = PAD + col * (tilew + tgap);
        ty = gy0 + r * (tileh + tgap) - scroll;
        if (ty + tileh < gy0 || ty > gy1) continue;
        Btn(H_PROG, (int)i, x, ty, tilew, tileh, 14, 0.30f);
        d = TileIcon();
        if (!DrawIcon((int)i, x + tilew / 2, ty + 10 + d / 2, (int)d))
        {
            LONG bd = d * 80 / 100;
            Box(x + tilew / 2 - bd / 2, ty + 10 + (d - bd) / 2, bd, bd, bd / 2, 0.70f, 1.0f);
            ch[0] = items[i].label[0]; if (ch[0] >= 'a' && ch[0] <= 'z') ch[0] -= 32; ch[1] = 0;
            if (ch[0] && ty >= gy0 && ty + tileh <= gy1) T(x + tilew / 2, ty + 10 + d / 2, ch, pText, bd, 1);
        }
        if (ty >= gy0 && ty + tileh <= gy1) T(x + tilew / 2, ty + tileh - 13, items[i].label, pText, tilew - 8, 1);
    }
    clipY0 = 0; clipY1 = WH;
    {   /* last item of the menu */
        LONG by = WH - MG - PAD - 40;
        Btn(H_WIDGETS, 0, PAD, by, cw, 40, 20, 0.34f);
        T(PAD + cw / 2, by + 20, "Add widgets to the Workbench", pText, cw - 24, 1);
    }
}

static void PageManage(void)
{
    LONG cw = CARD - 2 * PAD, y, ly0, ly1, rh = 44, rg = 6, i, sw;
    static const char *sz[3] = { "Small", "Medium", "Large" };

    Header("Programs");
    y = MG + 14 + 34 + 18;
    T(PAD, y + 8, "Button size", pDim, 160, 0);
    y += 24;
    sw = (cw - 12) / 3;
    for (i = 0; i < 3; i++)
    {
        LONG x = PAD + i * (sw + 6);
        Btn(H_SIZE, (int)i, x, y, sw, 36, 18, btnsize == i ? 0.85f : 0.28f);
        T(x + sw / 2, y + 18, sz[i], pText, sw - 6, 1);
    }
    y += 36 + 18;
    T(PAD, y + 8, "Order and removal", pDim, 200, 0);
    y += 24;

    ly0 = y; ly1 = WH - MG - PAD - 44 - 12;
    scrollMax = nitems * (rh + rg) - rg - (ly1 - ly0);
    if (scrollMax < 0) scrollMax = 0;
    scroll = Clamp(scroll, 0, scrollMax);
    clipY0 = ly0; clipY1 = ly1;
    if (nitems == 0) T(PAD, ly0 + 18, "Nothing here yet - add a program below.", pDim, cw, 0);
    for (i = 0; i < nitems; i++)
    {
        LONG ry = ly0 + i * (rh + rg) - scroll, bx = CARD - PAD - 8 - 30;
        if (ry + rh < ly0 || ry > ly1) continue;
        Box(PAD, ry, cw, rh, 14, 0.26f, 1.0f);
        if (!DrawIcon((int)i, PAD + 14 + 14, ry + rh / 2, 28)) Box(PAD + 14, ry + rh / 2 - 14, 28, 28, 14, 0.6f, 1.0f);
        T(PAD + 14 + 38, ry + rh / 2, items[i].label, pText, cw - 14 - 38 - 3 * 36 - 16, 0);
        Btn(H_DEL, (int)i, bx, ry + 7, 30, 30, 15, 0.30f);          Glyph(G_X, bx + 15.0f, ry + 22.0f, 7.0f, 0.95f);
        bx -= 36;
        if (i < nitems - 1) { Btn(H_DOWN, (int)i, bx, ry + 7, 30, 30, 15, 0.30f); Glyph(G_DOWN, bx + 15.0f, ry + 22.0f, 7.0f, 0.95f); }
        bx -= 36;
        if (i > 0)          { Btn(H_UP, (int)i, bx, ry + 7, 30, 30, 15, 0.30f);   Glyph(G_UP, bx + 15.0f, ry + 22.0f, 7.0f, 0.95f); }
    }
    clipY0 = 0; clipY1 = WH;
    {
        LONG ay = WH - MG - PAD - 44;
        Btn(H_ADD, 0, PAD, ay, cw, 44, 22, 0.55f);
        Glyph(G_PLUS, PAD + cw / 2.0f - 62, ay + 22.0f, 8.0f, 0.95f);
        T(PAD + cw / 2 - 44, ay + 22, "Add program", pText, 140, 0);
    }
}

static void PagePower(void)
{
    LONG cw = CARD - 2 * PAD, y = MG + 14 + 34 + 28;
    Header("Power");
    Btn(H_SHUT, 0, PAD, y, cw, 68, 20, 0.40f);
    Glyph(G_POWER, PAD + 38.0f, y + 34.0f, 15.0f, 0.95f);
    T(PAD + 74, y + 34, "Shut down", pText, cw - 90, 0);
    y += 68 + 12;
    Btn(H_REBOOT, 0, PAD, y, cw, 68, 20, 0.40f);
    Glyph(G_RESTART, PAD + 38.0f, y + 34.0f, 15.0f, 0.95f);
    T(PAD + 74, y + 34, "Restart", pText, cw - 90, 0);
}

static void Render(void)
{
    nh = 0; nt = 0; clipY0 = 0; clipY1 = WH;
    CopyMem(baseBuf, workBuf, (ULONG)(WW * WH * 3));
    if (page == 0) PageMain(); else if (page == 1) PageManage(); else PagePower();

    WritePixelArray(workBuf, 0, 0, WW * 3, &rpPanel, 0, 0, WW, WH, RECTFMT_RGB);
    {
        int i;
        SetFont(&rpPanel, scr->RastPort.Font);
        SetDrMd(&rpPanel, JAM1);
        for (i = 0; i < nt; i++)
        {
            struct Txt *t = &txts[i];
            int len = (int)strlen(t->s);
            LONG x, w;
            while (len > 1 && TextLength(&rpPanel, (STRPTR)t->s, len) > t->maxw) len--;
            w = TextLength(&rpPanel, (STRPTR)t->s, len);
            x = (t->align == 1) ? t->x - w / 2 : (t->align == 2 ? t->x - w : t->x);
            SetAPen(&rpPanel, t->pen);
            Move(&rpPanel, x, t->cy + rpPanel.TxBaseline - rpPanel.TxHeight / 2 + 1);
            Text(&rpPanel, (STRPTR)t->s, len);
        }
    }
}

static void Present(void)
{
    if (pw) BltBitMapRastPort(bmPanel, 0, 0, pw->RPort, 0, 0, WW, WH, 0xC0);
}

/* ------------------------------------------------------------------ building the glass picture */
static BOOL PrepGlass(void)                    /* once: capture the strip behind the panel, blur + tint it */
{
    LONG x, y;
    ULONG sum = 0, cnt = 0;
    LONG lum;
    ReadPixelArray(deskBuf, 0, 0, WW * 3, &scr->RastPort, WX, WY, WW, MAXWH, RECTFMT_RGB);
    CopyMem(deskBuf, gBuf, (ULONG)(WW * MAXWH * 3));
    glass_set_tint((int)((C.color >> 16) & 0xFF), (int)((C.color >> 8) & 0xFF), (int)(C.color & 0xFF), (int)Clamp(C.tint + 8, 0, 100));
    glass_blur_tint_rgb(gBuf, (int)WW, (int)MAXWH, (int)(C.blur < 15 ? 15 : C.blur));
    for (y = MG; y < MAXWH / 2; y += 3) for (x = 0; x < CARD; x += 5) { UBYTE *q = gBuf + ((size_t)y * WW + x) * 3; sum += (q[0] * 30 + q[1] * 59 + q[2] * 11) / 100; cnt++; }
    lum = cnt ? (LONG)(sum / cnt) : 255;
    effLight = (C.light == 0) ? (lum < 135) : (C.light == 2);
    return TRUE;
}

static void Compose(void)                      /* for the current height WH: rounded card, edge lines, shadow */
{
    LONG x, y, c;
    float cx = CARD / 2.0f, cy = WH / 2.0f, hw = CARD / 2.0f, hh = (WH - 2 * MG) / 2.0f;
    for (y = 0; y < WH; y++)
        for (x = 0; x < WW; x++)
        {
            float d = SdfRR(x + 0.5f, y + 0.5f, cx, cy, hw, hh, (float)RAD);
            float cov = Fclamp(0.5f - d, 0, 1), t = -d, w1, w2, hi, lo, sh = 0;
            UBYTE *o = baseBuf + ((size_t)y * WW + x) * 3, *dd = deskBuf + ((size_t)y * WW + x) * 3, *gg = gBuf + ((size_t)y * WW + x) * 3;
            /* no drop shadow */
            hi = t + 0.5f; lo = t - 0.5f; if (lo < 0) lo = 0;
            w1 = (hi < 1 ? hi : 1) - lo; if (w1 < 0) w1 = 0;
            lo = t - 0.5f; if (lo < 1) lo = 1;
            w2 = (hi < 2 ? hi : 2) - lo; if (w2 < 0) w2 = 0;
            for (c = 0; c < 3; c++)
            {
                float gv = gg[c], dv = dd[c] * (1 - sh);
                gv = gv * (1 - 0.22f * w1) + 0.22f * w1 * (gv * 0.55f);
                gv = gv * (1 - 0.34f * w2) + 0.34f * w2 * (gv + (255 - gv) * 0.55f);
                o[c] = (UBYTE)Fclamp(dv * (1 - cov) + gv * cov + 0.5f, 0, 255);
            }
        }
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
    if (effLight) { pText = GetPen(246, 248, 252); pDim = GetPen(196, 202, 216); }
    else          { pText = GetPen(24, 30, 46);    pDim = GetPen(92, 100, 120); }
    pensOK = TRUE;
}

static void Cleanup(void)
{
    if (pw) { CloseWindow(pw); pw = NULL; }
    if (bmDesk)  { FreeBitMap(bmDesk);  bmDesk = NULL; }
    if (bmPanel) { FreeBitMap(bmPanel); bmPanel = NULL; }
    FreeVec(baseBuf); FreeVec(workBuf); FreeVec(deskBuf); FreeVec(gBuf);
    baseBuf = workBuf = deskBuf = gBuf = NULL;
    FreeIcons();
    FreePens();
}

/* ------------------------------------------------------------------ animation */
static LONG Ease(LONG t)                       /* ease-out cubic, 0..1000 */
{
    LONG u = 1000 - t;
    return 1000 - (u * u / 1000) * u / 1000;
}

/* paint the card (not the margins) of the panel picture with its left edge at x=off, honouring the rounded corners */
static void BlitCard(LONG off)
{
    struct RastPort *rp = pw->RPort;
    LONG y, top = MG, bot = WH - MG, r;
    for (y = top; y < bot; y++)
    {
        LONG inset = 0, dx, w;
        if (y < top + RAD) { r = y - top; inset = RAD - (LONG)sqrtf((float)(RAD * RAD) - (RAD - r - 0.5f) * (RAD - r - 0.5f)) + 1; }
        else if (y >= bot - RAD) { r = bot - 1 - y; inset = RAD - (LONG)sqrtf((float)(RAD * RAD) - (RAD - r - 0.5f) * (RAD - r - 0.5f)) + 1; }
        if (inset > RAD) inset = RAD;
        dx = off + inset; w = CARD - 2 * inset;
        if (dx < 0) { w += dx; dx = 0; }
        if (dx + w > WW) w = WW - dx;
        if (w > 0) BltBitMapRastPort(bmPanel, dx - off, y, rp, dx, y, w, 1, 0xC0);
        if (inset == 0 && y + 1 < bot - RAD && y >= top + RAD)       /* straight middle: one blit for the rest */
        {
            LONG h = (bot - RAD) - y;
            if (w > 0) BltBitMapRastPort(bmPanel, dx - off, y, rp, dx, y, w, h, 0xC0);
            y += h - 1;
        }
    }
}

static void Slide(BOOL in)
{
    LONG n, i, off, prev;
    struct RastPort *rp = pw->RPort;
    if (C.anim == 0) { if (in) Present(); return; }
    n = 20 / Clamp(C.speed, 1, 5);
    if (n < 3) n = 3;

    if (C.anim == 3)                                          /* fade */
    {
        UBYTE *tmp = AllocVec((ULONG)(WW * WH * 3), MEMF_ANY), *pan = AllocVec((ULONG)(WW * WH * 3), MEMF_ANY);
        if (tmp && pan)
        {
            LONG k;
            ReadPixelArray(pan, 0, 0, WW * 3, &rpPanel, 0, 0, WW, WH, RECTFMT_RGB);
            for (i = 1; i <= n; i++)
            {
                LONG a = in ? (i * 256) / n : 256 - (i * 256) / n;
                for (k = 0; k < WW * WH * 3; k++) tmp[k] = (UBYTE)((deskBuf[k] * (256 - a) + pan[k] * a) >> 8);
                WritePixelArray(tmp, 0, 0, WW * 3, rp, 0, 0, WW, WH, RECTFMT_RGB);
                Delay(1);
            }
            FreeVec(tmp); FreeVec(pan);
            if (in) Present(); else BltBitMapRastPort(bmDesk, 0, 0, rp, 0, 0, WW, WH, 0xC0);
            return;
        }
        FreeVec(tmp); FreeVec(pan);
    }
    prev = in ? WW : 0;
    if (in) BltBitMapRastPort(bmDesk, 0, 0, rp, 0, 0, WW, WH, 0xC0);
    for (i = 1; i <= n; i++)
    {
        LONG e = Ease((i * 1000) / n), t0 = MG, hgt = WH - 2 * MG;
        off = in ? WW - (WW * e) / 1000 : (WW * e) / 1000;
        if (in)
        {
            LONG lo = off + CARD - RAD - 1, hi = prev + CARD; if (hi > WW) hi = WW; if (lo < 0) lo = 0;
            if (hi > lo) BltBitMapRastPort(bmDesk, lo, t0, rp, lo, t0, hi - lo, hgt, 0xC0);
        }
        else
        {
            LONG lo = prev, hi = off + RAD + 1; if (hi > WW) hi = WW;
            if (hi > lo) BltBitMapRastPort(bmDesk, lo, t0, rp, lo, t0, hi - lo, hgt, 0xC0);
        }
        if (off < WW) BlitCard(off);
        prev = off;
        Delay(1);
    }
    if (in) Present();
    else BltBitMapRastPort(bmDesk, 0, MG, rp, 0, MG, WW, WH - 2 * MG, 0xC0);
}

/* ------------------------------------------------------------------ events */
static void SetVolFromX(LONG mx)
{
    LONG v = (sliderX1 > sliderX0) ? ((mx - sliderX0) * 100) / (sliderX1 - sliderX0) : 0;
    v = Clamp(v, 0, 100);
    if (v != volume) { volume = v; ApplyVolume(); Render(); Present(); }
}

static void UpdateHover(LONG mx, LONG my)
{
    int i, id = 0, arg = 0;
    for (i = nh - 1; i >= 0; i--)
        if (mx >= hits[i].x && mx < hits[i].x + hits[i].w && my >= hits[i].y && my < hits[i].y + hits[i].h) { id = hits[i].id; arg = hits[i].arg; break; }
    if (id != hoverId || arg != hoverArg) { hoverId = id; hoverArg = arg; Render(); Present(); }
}

static void Relayout(void)
{
    LONG nh2 = NeedH();
    if (nh2 != WH)
    {
        LONG old = WH;
        WH = nh2;
        Compose();
        Render();
        Present();
        SizeWindow(pw, 0, WH - old);
    }
    else Render();
    Present();
}

static void Click(LONG mx, LONG my)
{
    int i, id = 0, arg = 0;
    for (i = nh - 1; i >= 0; i--)
        if (mx >= hits[i].x && mx < hits[i].x + hits[i].w && my >= hits[i].y && my < hits[i].y + hits[i].h) { id = hits[i].id; arg = hits[i].arg; break; }
    switch (id)
    {
    case H_CUSTOM:   App_Open(APP_CFG); wantClose = TRUE; break;
    case H_SETTINGS:                                   /* the SanpOS Settings app; the old Prefs drawer only if it is missing */
    {
        BPTR l = Lock((STRPTR)"SYS:Prefs/SanpOS_Settings", SHARED_LOCK);
        if (l) { UnLock(l); OpenWorkbenchObjectA((CONST_STRPTR)"SYS:Prefs/SanpOS_Settings", NULL); }
        else OpenWorkbenchObjectA((CONST_STRPTR)"SYS:Prefs", NULL);
        wantClose = TRUE;
        break;
    }
    case H_POWER:    page = 2; scroll = 0; break;
    case H_WIDGETS:  Widgets_Show(); wantClose = TRUE; break;
    case H_SLIDER:   dragging = 1; SetVolFromX(mx); return;
    case H_PROG:     Launch(arg); wantClose = TRUE; break;
    case H_EDIT:     page = 1; scroll = 0; break;
    case H_BACK:     page = 0; scroll = 0; break;
    case H_SIZE:     btnsize = arg; SaveItems(); break;
    case H_UP:       if (arg > 0 && arg < nitems) { struct Item t = items[arg]; struct Icn ti = ic[arg]; items[arg] = items[arg - 1]; items[arg - 1] = t; ic[arg] = ic[arg - 1]; ic[arg - 1] = ti; SaveItems(); } break;
    case H_DOWN:     if (arg >= 0 && arg < nitems - 1) { struct Item t = items[arg]; struct Icn ti = ic[arg]; items[arg] = items[arg + 1]; items[arg + 1] = t; ic[arg] = ic[arg + 1]; ic[arg + 1] = ti; SaveItems(); } break;
    case H_DEL:      if (arg >= 0 && arg < nitems) { int k; FreeIcn(arg); for (k = arg; k < nitems - 1; k++) { items[k] = items[k + 1]; ic[k] = ic[k + 1]; } memset(&ic[nitems - 1], 0, sizeof(ic[0])); nitems--; SaveItems(); } break;
    case H_ADD:      busy = TRUE; if (AddProgram()) FreeIcn(nitems - 1); busy = FALSE; ActivateWindow(pw); break;
    case H_SHUT:     powerPending = 1; wantClose = TRUE; break;      /* done after the panel has slid away (see Panel_Run) */
    case H_REBOOT:   powerPending = 2; wantClose = TRUE; break;
    default: return;
    }
    hoverId = 0; hoverArg = 0;
    if (!wantClose) Relayout();
}

void Panel_Run(void)
{
    LONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    LONG SW = scr->Width, SH = scr->Height;
    BOOL done = FALSE;

    if (depth < 15 || SH < BH + 240) return;
    LoadItems();
    FreeIcons();
    page = 0; scroll = 0; hoverId = hoverArg = 0; dragging = 0; wantClose = FALSE; busy = FALSE;
    CARD = Clamp(SW * 26 / 100, 300, 400);
    WW = CARD + MG; MAXWH = SH - BH;
    WX = SW - WW; WY = BH;
    RAD = Clamp(C.corner + 6, 10, 28);

    baseBuf = AllocVec((ULONG)(WW * MAXWH * 3), MEMF_ANY);
    workBuf = AllocVec((ULONG)(WW * MAXWH * 3), MEMF_ANY);
    deskBuf = AllocVec((ULONG)(WW * MAXWH * 3), MEMF_ANY);
    gBuf    = AllocVec((ULONG)(WW * MAXWH * 3), MEMF_ANY);
    bmDesk  = AllocBitMap(WW, MAXWH, depth, BMF_MINPLANES, scr->RastPort.BitMap);
    bmPanel = AllocBitMap(WW, MAXWH, depth, BMF_MINPLANES | BMF_CLEAR, scr->RastPort.BitMap);
    if (!baseBuf || !workBuf || !deskBuf || !gBuf || !bmDesk || !bmPanel || !PrepGlass()) { Cleanup(); return; }
    InitRastPort(&rpDesk);  rpDesk.BitMap = bmDesk;   rpDesk.Layer = NULL;
    InitRastPort(&rpPanel); rpPanel.BitMap = bmPanel; rpPanel.Layer = NULL;
    WritePixelArray(deskBuf, 0, 0, WW * 3, &rpDesk, 0, 0, WW, MAXWH, RECTFMT_RGB);
    MakePens();
    WH = NeedH();
    Compose();
    Render();

    pw = OpenWindowTags(NULL,
        WA_Left, WX, WA_Top, WY, WA_Width, WW, WA_Height, WH,
        WA_MinWidth, WW, WA_MaxWidth, WW, WA_MinHeight, 100, WA_MaxHeight, MAXWH,
        WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE,
        WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY | IDCMP_INACTIVEWINDOW | IDCMP_NEWSIZE,
        WA_ReportMouse, TRUE,
        TAG_DONE);
    if (!pw) { Cleanup(); return; }

    Slide(TRUE);

    while (!done)
    {
        struct IntuiMessage *msg;
        Wait((1UL << pw->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        while ((msg = (struct IntuiMessage *)GetMsg(pw->UserPort)))
        {
            ULONG cl = msg->Class; UWORD code = msg->Code; WORD mx = msg->MouseX, my = msg->MouseY;
            ReplyMsg((struct Message *)msg);
            if (cl == IDCMP_MOUSEMOVE)
            {
                if (dragging) SetVolFromX(mx); else UpdateHover(mx, my);
            }
            else if (cl == IDCMP_MOUSEBUTTONS)
            {
                if (code == SELECTDOWN) Click(mx, my);
                else if (code == SELECTUP && dragging) { dragging = 0; SaveVolume(); }
            }
            else if (cl == IDCMP_RAWKEY)
            {
                if (code == 0x45) wantClose = TRUE;                                   /* Esc */
                else if (code == 0x7A || code == 0x7B)                                /* wheel */
                {
                    LONG ns = Clamp(scroll + (code == 0x7B ? 40 : -40), 0, scrollMax);
                    if (ns != scroll) { scroll = ns; Render(); Present(); }
                }
            }
            else if (cl == IDCMP_NEWSIZE) Present();
            else if (cl == IDCMP_INACTIVEWINDOW)
            {
                if (!busy) wantClose = TRUE;
            }
            if (wantClose) break;
        }
        if (wantClose) done = TRUE;
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) done = TRUE;
    }
    if (dragging) SaveVolume();
    Slide(FALSE);
    Cleanup();
    if (powerPending)
    {
        int p = powerPending;
        powerPending = 0;
        Delay(15);                                /* the panel is gone: now the screen picture does not contain it */
        if (Confirm_Apps(p == 2)) { Fade_Out(); RunCmd(p == 2 ? "C:Reboot" : "C:Shutdown"); }
    }
}

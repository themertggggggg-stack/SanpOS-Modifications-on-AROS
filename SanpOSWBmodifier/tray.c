/* Tray icons on the right of the top bar (left of the SanpOS button):
   network, bluetooth, airplane mode, battery %.  Plain minimalist glyphs drawn in the text colour
   (white or black like the clock), anti-aliased from distance functions - no bitmaps, no button frames. */
#include "topbar.h"
#include "wbmod.h"

BOOL cfgNet = TRUE, cfgBt = TRUE, cfgAir = TRUE, cfgBat = TRUE, cfgDepth = TRUE;

#define GAP 10
static int  light = 1;
static BOOL stNet, stBt, stAir, stBatOn;
static LONG stPct = 0, stChg = 0;
static struct { int id; LONG x, w; } it[10];
static int  nit = 0;
static LONG S = 20, iy = 0, battTextW = 0;
static LONG pollTick = 0;

void Tray_SetLight(int l) { light = l; }

static void BattText(char *b, int n) { snprintf(b, n, "%ld%%", (long)stPct); }

LONG Tray_Layout(struct RastPort *rp, LONG bh, LONG right)
{
    LONG x = right;
    char t[12];
    S = bh - 14; if (S < 16) S = 16;
    iy = (bh - S) / 2;
    nit = 0;
    BattText(t, sizeof(t));
    battTextW = TextLength(rp, (STRPTR)"100%", 4);
    if (cfgDepth) { x -= S; it[nit].id = TI_DEPTH; it[nit].x = x; it[nit].w = S; nit++; x -= GAP; }          /* screen depth gadget: right next to the SanpOS button */
    if (cfgNet) { x -= S;  it[nit].id = TI_NET; it[nit].x = x; it[nit].w = S; nit++; x -= GAP; }
    if (cfgBt)  { x -= S;  it[nit].id = TI_BT;  it[nit].x = x; it[nit].w = S; nit++; x -= GAP; }
    if (cfgAir) { x -= S;  it[nit].id = TI_AIR; it[nit].x = x; it[nit].w = S; nit++; x -= GAP; }
    if (cfgBat && stBatOn) { LONG w = S + 4 + battTextW; x -= w; it[nit].id = TI_BAT; it[nit].x = x; it[nit].w = w; nit++; x -= GAP; }
    x -= S; it[nit].id = TI_INP; it[nit].x = x; it[nit].w = S; nit++; x -= GAP;          /* Input preferences  */
    x -= S; it[nit].id = TI_SCR; it[nit].x = x; it[nit].w = S; nit++; x -= GAP;          /* Screen mode preferences */
    return nit ? x + GAP : right;            /* left edge of the tray */
}

int Tray_Hit(LONG mx, LONG my)
{
    int i;
    if (my < iy - 4 || my > iy + S + 4) return 0;
    for (i = 0; i < nit; i++) if (mx >= it[i].x - GAP / 2 && mx < it[i].x + it[i].w + GAP / 2) return it[i].id;
    return 0;
}

/* ---------------------------------------------------------------- shapes (unit square, y down) */
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static float dseg(float px, float py, float ax, float ay, float bx, float by)
{
    float vx = bx - ax, vy = by - ay, wx = px - ax, wy = py - ay;
    float t = (vx * wx + vy * wy) / (vx * vx + vy * vy);
    float cx, cy;
    t = clampf(t, 0, 1);
    cx = ax + t * vx - px; cy = ay + t * vy - py;
    return sqrtf(cx * cx + cy * cy);
}

static float darc(float px, float py, float cx, float cy, float r, float a0, float a1)
{
    float dx = px - cx, dy = py - cy, a = atan2f(dy, dx), d = sqrtf(dx * dx + dy * dy);
    float ex, ey, d0, d1;
    if (a >= a0 && a <= a1) return fabsf(d - r);
    ex = cx + r * cosf(a0) - px; ey = cy + r * sinf(a0) - py; d0 = sqrtf(ex * ex + ey * ey);
    ex = cx + r * cosf(a1) - px; ey = cy + r * sinf(a1) - py; d1 = sqrtf(ex * ex + ey * ey);
    return d0 < d1 ? d0 : d1;
}

static float cvg(float d, float hw) { return clampf((hw * 0.62f - d) * S + 0.5f, 0, 1); } /* stroke coverage (thin strokes) */
static float fillc(float sd) { return clampf(0.5f - sd * S, 0, 1); }                /* filled-shape coverage */

static float GWifi(float u, float v)
{
    static const float r[3] = { 0.26f, 0.46f, 0.66f };
    float c = 0, d;
    int i;
    for (i = 0; i < 3; i++) { float k = cvg(darc(u, v, 0.5f, 0.82f, r[i], -2.356f, -0.785f), 0.065f); if (k > c) c = k; }
    d = sqrtf((u - 0.5f) * (u - 0.5f) + (v - 0.82f) * (v - 0.82f)) - 0.085f;
    if (fillc(d) > c) c = fillc(d);
    return c;
}

static float GBlue(float u, float v)
{
    static const float p[6][2] = { { 0.28f, 0.30f }, { 0.72f, 0.70f }, { 0.50f, 0.90f }, { 0.50f, 0.10f }, { 0.72f, 0.30f }, { 0.28f, 0.70f } };
    float c = 0; int i;
    for (i = 0; i < 5; i++) { float k = cvg(dseg(u, v, p[i][0], p[i][1], p[i + 1][0], p[i + 1][1]), 0.065f); if (k > c) c = k; }
    return c;
}

static float GAir(float u, float v)       /* airplane seen from above, nose up */
{
    float c = 0, k;
    k = cvg(dseg(u, v, 0.5f, 0.06f, 0.5f, 0.94f), 0.085f); if (k > c) c = k;           /* fuselage */
    k = cvg(dseg(u, v, 0.5f, 0.34f, 0.95f, 0.62f), 0.07f); if (k > c) c = k;           /* wings */
    k = cvg(dseg(u, v, 0.5f, 0.34f, 0.05f, 0.62f), 0.07f); if (k > c) c = k;
    k = cvg(dseg(u, v, 0.5f, 0.80f, 0.74f, 0.93f), 0.06f); if (k > c) c = k;           /* tail */
    k = cvg(dseg(u, v, 0.5f, 0.80f, 0.26f, 0.93f), 0.06f); if (k > c) c = k;
    return c;
}

static float GBatt(float u, float v)
{
    float c, d, k, fx;
    d = fabsf(SdfRR(u, v, 0.44f, 0.5f, 0.40f, 0.26f, 0.08f)) ;
    c = cvg(d, 0.05f);                                                      /* body outline */
    k = fillc(SdfRR(u, v, 0.90f, 0.5f, 0.045f, 0.12f, 0.02f)); if (k > c) c = k;   /* nub */
    fx = 0.10f + 0.68f * (float)stPct / 100.0f;                             /* charge */
    if (stPct > 0) { k = fillc(SdfRR(u, v, (0.10f + fx) / 2, 0.5f, (fx - 0.10f) / 2, 0.15f, 0.02f)); if (k > c) c = k; }
    return c;
}

static float GKeys(float u, float v)        /* input: keyboard with a square flag on a pole (not a country flag) */
{
    float c = cvg(fabsf(SdfRR(u, v, 0.5f, 0.73f, 0.43f, 0.19f, 0.05f)), 0.06f), k;
    int i;
    for (i = 0; i < 3; i++)                                                            /* key row */
    { float dx = u - (0.28f + 0.22f * i), dy = v - 0.66f; k = fillc(sqrtf(dx * dx + dy * dy) - 0.035f); if (k > c) c = k; }
    k = cvg(dseg(u, v, 0.30f, 0.80f, 0.70f, 0.80f), 0.045f); if (k > c) c = k;         /* space bar */
    k = cvg(dseg(u, v, 0.30f, 0.06f, 0.30f, 0.54f), 0.05f);  if (k > c) c = k;         /* flag pole */
    k = fillc(SdfRR(u, v, 0.46f, 0.19f, 0.16f, 0.12f, 0.0f)); if (k > c) c = k;        /* square flag */
    return c;
}

static float GScreen(float u, float v)      /* monitor: screen, stand, base */
{
    float c = cvg(fabsf(SdfRR(u, v, 0.5f, 0.40f, 0.42f, 0.28f, 0.06f)), 0.06f), k;
    k = cvg(dseg(u, v, 0.5f, 0.68f, 0.5f, 0.84f), 0.06f);   if (k > c) c = k;
    k = cvg(dseg(u, v, 0.30f, 0.88f, 0.70f, 0.88f), 0.06f); if (k > c) c = k;
    return c;
}

static float GDepth(float u, float v)       /* the depth gadget: two overlapping squares, the front one hides the back one's corner */
{
    float back = SdfRR(u, v, 0.38f, 0.38f, 0.27f, 0.27f, 0.05f), front = SdfRR(u, v, 0.62f, 0.62f, 0.27f, 0.27f, 0.05f);
    float c = cvg(fabsf(back), 0.06f) * clampf(front * S + 0.5f, 0, 1);        /* the back outline stops where the front square starts */
    float k = cvg(fabsf(front), 0.06f); if (k > c) c = k;
    k = fillc(front + 0.09f) * 0.28f; if (k > c) c = k;                          /* a light fill inside the front square */
    return c;
}
static float GSlash(float u, float v) { return cvg(dseg(u, v, 0.12f, 0.90f, 0.88f, 0.10f), 0.06f); }
static float GKnock(float u, float v) { return cvg(dseg(u, v, 0.12f, 0.90f, 0.88f, 0.10f), 0.15f); }

static void DrawTile(struct RastPort *dst, struct RastPort *src, LONG x, LONG y, int id, float alpha, BOOL slash)
{
    UBYTE *px = AllocVec((ULONG)(S * S * 3), MEMF_ANY);
    static const UBYTE lt[3] = { 246, 248, 252 }, dk[3] = { 24, 30, 46 };
    const UBYTE *col = light ? lt : dk;
    LONG tx, ty, c;
    if (!px) return;
    ReadPixelArray(px, 0, 0, S * 3, src, x, y, S, S, RECTFMT_RGB);
    for (ty = 0; ty < S; ty++)
        for (tx = 0; tx < S; tx++)
        {
            float u = (tx + 0.5f) / S, v = (ty + 0.5f) / S, g, a;
            UBYTE *p = px + ((size_t)ty * S + tx) * 3;
            switch (id)
            {
                case TI_NET: g = GWifi(u, v); break;
                case TI_BT:  g = GBlue(u, v); break;
                case TI_AIR: g = GAir(u, v);  break;
                case TI_INP: g = GKeys(u, v);   break;
                case TI_SCR: g = GScreen(u, v); break;
                case TI_DEPTH: g = GDepth(u, v); break;
                default:     g = GBatt(u, v); break;
            }
            if (slash) { float s = GSlash(u, v), kn = GKnock(u, v); g *= (1.0f - kn); if (s > g) g = s; }
            a = g * alpha;
            if (a > 0.004f) for (c = 0; c < 3; c++) p[c] = (UBYTE)(p[c] * (1 - a) + col[c] * a + 0.5f);
        }
    WritePixelArray(px, 0, 0, S * 3, dst, x, y, S, S, RECTFMT_RGB);
    FreeVec(px);
}

void Tray_Draw(struct RastPort *dst, struct RastPort *src, LONG bh)
{
    int i;
    for (i = 0; i < nit; i++)
    {
        switch (it[i].id)
        {
            case TI_NET: DrawTile(dst, src, it[i].x, iy, TI_NET, 1.0f, !stNet || stAir); break;
            case TI_BT:  DrawTile(dst, src, it[i].x, iy, TI_BT,  1.0f, !stBt || stAir);  break;
            case TI_AIR: DrawTile(dst, src, it[i].x, iy, TI_AIR, stAir ? 1.0f : 0.55f, FALSE); break;
            case TI_INP: DrawTile(dst, src, it[i].x, iy, TI_INP, 1.0f, FALSE); break;
            case TI_SCR: DrawTile(dst, src, it[i].x, iy, TI_SCR, 1.0f, FALSE); break;
            case TI_DEPTH: DrawTile(dst, src, it[i].x, iy, TI_DEPTH, 1.0f, FALSE); break;
            case TI_BAT: DrawTile(dst, src, it[i].x, iy, TI_BAT, 1.0f, FALSE); break;     /* the % text is drawn by topbar.c */
        }
    }
    (void)bh;
}

/* the battery percentage is real text, so topbar.c draws it with its text pen */
BOOL Tray_BattText(char *out, int n, LONG *x)
{
    int i;
    for (i = 0; i < nit; i++) if (it[i].id == TI_BAT) { snprintf(out, n, "%ld%%", (long)stPct); *x = it[i].x + S + 4; return TRUE; }
    return FALSE;
}

BOOL Tray_Poll(BOOL force)
{
    BOOL n = Net_Running(), b = BT_StackLoaded(), a = Air_Get(), ch = force;
    if (n != stNet || b != stBt || a != stAir) { stNet = n; stBt = b; stAir = a; ch = TRUE; }
    if (force || (pollTick++ % 15) == 0)
    {
        struct BattInfo bi;
        BOOL on = Batt_Read(&bi);
        if (on != stBatOn || (on && (bi.pct != stPct || bi.charging != stChg))) ch = TRUE;
        stBatOn = on;
        if (on) { stPct = bi.pct; stChg = bi.charging; }
    }
    return ch;
}

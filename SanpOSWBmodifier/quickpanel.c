/*
 * quickpanel.c - the Wi-Fi / Bluetooth drop-down glass cards (opened from the tray icons in the top bar).
 *
 * Same glass pipeline as panel.c (captured + blurred + tinted desktop strip, rounded card, two edge lines,
 * glass buttons), but the card hangs under the bar at the icon's position and slides DOWN out of it.
 *
 *   QP_Run(QP_NET, x)   network card:   on/off, airplane mode, restart, "Network settings..."
 *   QP_Run(QP_CAL, x)   calendar card:  month view, < > months, Today
 *   QP_Run(QP_BT,  x)   bluetooth card: on/off, device list (connect / disconnect), scan, visibility, "Bluetooth settings..."
 */
#include <math.h>
#include "topbar.h"
#include "wbmod.h"

#define MAXHIT 32
#define MAXTXT 48
#define MAXDEV 5

enum { Q_TOG = 1, Q_AIR, Q_RESTART, Q_SET, Q_SCAN, Q_VIS, Q_DEV, Q_PREV, Q_NEXT, Q_TODAY };

struct Hit { LONG x, y, w, h; int id, arg; };
struct Txt { LONG x, cy; char s[72]; LONG pen; LONG maxw; int align; };
struct Dev { char addr[20]; char name[44]; BOOL conn; };

static struct Window *pw;
static LONG MAXWH, WX, WY, WW, WH, CARD, MG = 10, MT = 4, RAD = 18, PAD = 16;
static UBYTE *baseBuf, *workBuf, *deskBuf, *gBuf;
static struct BitMap *bmDesk, *bmPanel;
static struct RastPort rpDesk, rpPanel;
static LONG pText = -1, pDim = -1;
static BOOL pensOK, effLight, wantClose, visible;
static int kind, hoverId, hoverArg;
static char note[64];
static struct Hit hits[MAXHIT]; static int nh;
static struct Txt txts[MAXTXT]; static int nt;
static struct Dev devs[MAXDEV]; static int ndev;
static int ty, tm, td, vy, vm;

/* ------------------------------------------------------------------ calendar maths */
static const char *monN[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static const char *dowN[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *dowF[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

static void Civil(long z, int *y, int *m, int *d)
{
    long era, doe, yoe, doy, mp;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = (int)(yoe + era * 400);
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    if (*m <= 2) (*y)++;
}

static long DaysFrom(int y, int m, int d)
{
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int DaysIn(int y, int m)
{
    static const int dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

static void TodayYMD(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    Civil((long)ds.ds_Days + 2922, &ty, &tm, &td);
}


static float Fclamp(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* ------------------------------------------------------------------ drawing kit (same look as panel.c) */
static void Box(LONG x, LONG y, LONG w, LONG h, LONG r, float veil, float edge)
{
    LONG xx, yy, c, yb = (y + h < WH) ? y + h : WH;
    float cx = x + w / 2.0f, cy = y + h / 2.0f;
    if (r > h / 2) r = h / 2;
    if (r > w / 2) r = w / 2;
    if (effLight) veil *= 0.55f;
    for (yy = (y < 0 ? 0 : y); yy < yb; yy++)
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

static void T(LONG x, LONG cy, const char *s, LONG pen, LONG maxw, int align)
{
    if (nt >= MAXTXT) return;
    txts[nt].x = x; txts[nt].cy = cy; txts[nt].pen = pen; txts[nt].maxw = maxw; txts[nt].align = align;
    strncpy(txts[nt].s, s, sizeof(txts[nt].s) - 1); txts[nt].s[sizeof(txts[nt].s) - 1] = 0;
    nt++;
}

static void AddHit(LONG x, LONG y, LONG w, LONG h, int id, int arg)
{
    if (nh >= MAXHIT) return;
    hits[nh].x = x; hits[nh].y = y; hits[nh].w = w; hits[nh].h = h; hits[nh].id = id; hits[nh].arg = arg; nh++;
}

static void Btn(int id, int arg, LONG x, LONG y, LONG w, LONG h, LONG r, float veil)
{
    Box(x, y, w, h, r, (hoverId == id && hoverArg == arg) ? veil + 0.28f : veil, 1.0f);
    AddHit(x, y, w, h, id, arg);
}

static void Toggle(int id, LONG x, LONG y, BOOL on, BOOL enabled)
{
    LONG w = 48, h = 26;
    Box(x, y, w, h, 13, on ? 0.85f : 0.26f, 1.0f);
    Box(on ? x + w - 23 : x + 3, y + 3, 20, 20, 10, effLight ? 1.6f : 0.95f, 1.0f);
    if (enabled) AddHit(x - 6, y - 6, w + 12, h + 12, id, 0);
}


/* ------------------------------------------------------------------ glyphs for the buttons */
enum { G_GEAR = 1, G_RESTART, G_BACK, G_FWD, G_X, G_PLUS, G_AIR, G_SCAN, G_EYE, G_TODAY };

static int GMask(int k, float u, float v)
{
    float rho = sqrtf(u * u + v * v), ang = atan2f(v, u), uc, a;
    switch (k)
    {
    case G_GEAR:
        if (rho < 0.42f) return 0;
        if (rho <= 0.68f) return 1;
        if (rho > 0.95f) return 0;
        a = fmodf(ang + 6.2831853f, 0.7853982f);
        return a < 0.40f;
    case G_RESTART:
        if (rho >= 0.58f && rho <= 0.82f && !(ang > -1.6f && ang < -0.15f)) return 1;
        return (u >= 0.05f && u <= 0.62f && fabsf(v + 0.70f) <= (0.62f - u) * 0.62f);
    case G_BACK:
    case G_FWD:
        if (k == G_FWD) u = -u;
        if (fabsf(v) > 0.7f) return 0;
        uc = -0.45f + 0.8f * fabsf(v);
        return fabsf(u - uc) <= 0.16f;
    case G_X:
        return fabsf(u) <= 0.7f && fabsf(v) <= 0.7f && (fabsf(u - v) <= 0.15f || fabsf(u + v) <= 0.15f);
    case G_PLUS:
        return (fabsf(u) <= 0.13f && fabsf(v) <= 0.75f) || (fabsf(v) <= 0.13f && fabsf(u) <= 0.75f);
    case G_AIR:                                                   /* airplane, nose up, swept wings */
    {
        float x = fabsf(u);
        if (x <= 0.11f && v >= -0.92f && v <= 0.80f) return 1;
        if (x <= 0.92f && v >= -0.22f + 0.78f * x && v <= 0.12f + 0.78f * x) return 1;      /* wings */
        if (x <= 0.42f && v >= 0.52f + 0.55f * x && v <= 0.78f + 0.55f * x) return 1;       /* tail */
        return 0;
    }
    case G_SCAN:                                                  /* magnifier */
    {
        float dx = u + 0.15f, dy = v + 0.15f, r = sqrtf(dx * dx + dy * dy);
        if (r >= 0.36f && r <= 0.56f) return 1;
        return (u > 0.22f && u < 0.88f && fabsf(u - v) <= 0.17f);
    }
    case G_EYE:
    {
        float e = (u / 0.95f) * (u / 0.95f) + (v / 0.55f) * (v / 0.55f);
        if (e <= 1.0f && e >= 0.55f) return 1;
        return rho <= 0.26f;
    }
    case G_TODAY:                                                 /* calendar page */
    {
        float x = fabsf(u), y = v + 0.05f;
        if (x <= 0.82f && fabsf(y) <= 0.74f && !(x < 0.64f && fabsf(y) < 0.56f)) return 1;
        if (x <= 0.82f && y >= -0.50f && y <= -0.30f) return 1;
        return (x <= 0.14f && y >= 0.05f && y <= 0.30f) || (fabsf(u - 0.35f) <= 0.14f && y >= 0.05f && y <= 0.30f) || (fabsf(u + 0.35f) <= 0.14f && y >= 0.05f && y <= 0.30f);
    }
    }
    return 0;
}

static void Glyph(int k, float cx, float cy, float sz, float alpha)
{
    LONG x0 = (LONG)(cx - sz) - 1, x1 = (LONG)(cx + sz) + 2, y0 = (LONG)(cy - sz) - 1, y1 = (LONG)(cy + sz) + 2, x, y, c;
    float tc = effLight ? 246.0f : 28.0f;
    for (y = y0; y < y1; y++)
    {
        if (y < 0 || y >= WH) continue;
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

/* wide glass button: icon on the left, label centred in the rest */
static void BtnIcon(int id, int arg, LONG x, LONG y, LONG w, LONG h, int glyph, const char *label)
{
    Btn(id, arg, x, y, w, h, 16, 0.30f);
    Glyph(glyph, x + 28, y + h / 2.0f, 9.5f, 0.95f);
    T(x + 28 + (w - 28) / 2, y + h / 2, label, pText, w - 56, 1);
}

/* ------------------------------------------------------------------ bluetooth helpers */
static BOOL IsAddr(const char *p)
{
    int i;
    for (i = 0; i < 17; i++)
    {
        if (i % 3 == 2) { if (p[i] != ':') return FALSE; }
        else if (!isxdigit((unsigned char)p[i])) return FALSE;
    }
    return TRUE;
}

static void LoadDevs(void)
{
    static char t[8192];
    BPTR f;
    LONG n;
    char *p, *e;
    ndev = 0;
    if (!BT_StackLoaded()) return;
    WbRun("BTDevLister DEVICES", "T:wb_btdev.txt");
    f = Open((STRPTR)"T:wb_btdev.txt", MODE_OLDFILE);
    if (!f) return;
    n = Read(f, t, sizeof(t) - 1); Close(f);
    if (n <= 0) return;
    t[n] = 0;
    for (p = t; *p && ndev < MAXDEV; p = e + 1)
    {
        char *a = p;
        e = strchr(p, '\n');
        if (e) *e = 0;
        while (*a == ' ') a++;
        if (IsAddr(a))
        {
            char *r = a + 17;
            memset(&devs[ndev], 0, sizeof(devs[0]));
            strncpy(devs[ndev].addr, a, 17);
            while (*r == ' ' || *r == '\t' || *r == '-' || *r == ':') r++;
            { int l = (int)strlen(r); while (l > 0 && (r[l - 1] == '\r' || r[l - 1] == ' ')) r[--l] = 0; }
            strncpy(devs[ndev].name, *r ? r : a, sizeof(devs[0].name) - 1);
            ndev++;
        }
        if (!e) break;
    }
}

/* ------------------------------------------------------------------ layout / pages */
static LONG NeedH(void)
{
    LONG h = 16 + 30 + 10 + 20 + 16;                       /* header, status */
    if (kind == QP_CAL) return MT + 16 + 36 + 6 + 22 + 14 + 6 * 36 + 12 + 40 + 16 + MG;
    if (kind == QP_NET) h += 44 + 8 + 44 + 8 + 44;
    else
    {
        h += 22 + (ndev ? ndev * 46 : 30) + 8 + 44 + 8 + 44 + 8 + 44;
    }
    return MT + h + 16 + MG;
}

static void PageCal(void)
{
    LONG x0 = MG + PAD, cw = CARD - 2 * PAD, y = MT + 16, i, cell = cw / 7, gx = x0 + (cw - cell * 7) / 2;
    char t[48];
    int first, nd, day;
    Btn(Q_PREV, 0, x0, y, 36, 36, 18, 0.34f);
    Glyph(G_BACK, x0 + 17, y + 18, 8.0f, 0.95f);
    Btn(Q_NEXT, 0, x0 + cw - 36, y, 36, 36, 18, 0.34f);
    Glyph(G_FWD, x0 + cw - 17, y + 18, 8.0f, 0.95f);
    snprintf(t, sizeof(t), "%s %d", monN[vm - 1], vy);
    T(x0 + cw / 2, y + 18, t, pText, cw - 90, 1);
    y += 36 + 6;
    { int wd = (int)((DaysFrom(ty, tm, td) + 4) % 7); if (wd < 0) wd += 7;
      snprintf(t, sizeof(t), "Today is %s, %d %s", dowF[wd], td, monN[tm - 1]);
      T(x0 + cw / 2, y + 10, t, pDim, cw, 1); }
    y += 22 + 14;
    for (i = 0; i < 7; i++) T(gx + i * cell + cell / 2, y - 4, dowN[i], pDim, cell, 1);
    first = (int)((DaysFrom(vy, vm, 1) + 4) % 7); if (first < 0) first += 7;
    nd = DaysIn(vy, vm);
    for (day = 1; day <= nd; day++)
    {
        int c = first + day - 1, col = c % 7, row = c / 7;
        LONG cx = gx + col * cell, cy = y + 6 + row * 36;
        if (vy == ty && vm == tm && day == td) Box(cx + 3, cy + 1, cell - 6, 32, 16, effLight ? 1.7f : 1.0f, 1.0f);
        snprintf(t, sizeof(t), "%d", day);
        T(cx + cell / 2, cy + 17, t, (col == 0 || col == 6) ? pDim : pText, cell, 1);
    }
    y += 6 + 6 * 36 + 12;
    Btn(Q_TODAY, 0, x0, y, cw, 40, 16, 0.30f);
    Glyph(G_TODAY, x0 + 28, y + 20, 9.5f, 0.95f);
    T(x0 + 28 + (cw - 28) / 2, y + 20, "Today", pText, cw - 56, 1);
}

static void Page(void)
{
    LONG x0 = MG + PAD, cw = CARD - 2 * PAD, y = MT + 16, i;
    BOOL air = Air_Get();
    if (kind == QP_CAL) { PageCal(); return; }
    BOOL on = (kind == QP_NET) ? Net_Running() : BT_StackLoaded();
    const char *st;

    T(x0, y + 15, kind == QP_NET ? "Network" : "Bluetooth", pText, 160, 0);
    Toggle(Q_TOG, MG + CARD - PAD - 48, y + 2, on && !air, !air);
    y += 30 + 10;
    if (note[0]) st = note;
    else if (air) st = "Airplane mode is on";
    else if (kind == QP_NET) st = on ? "Connected - network is running" : "Network is off";
    else st = on ? "Bluetooth is running" : "Bluetooth is off";
    T(x0, y + 10, st, pDim, cw, 0);
    y += 20 + 16;

    if (kind == QP_NET)
    {
        Btn(Q_AIR, 0, x0, y, cw, 44, 16, 0.30f);
        Glyph(G_AIR, x0 + 28, y + 22, 9.5f, 0.95f);
        T(x0 + 50, y + 22, "Airplane mode", pText, cw - 130, 0);
        Toggle(Q_AIR, x0 + cw - 16 - 48, y + 9, air, FALSE);
        y += 44 + 8;
        BtnIcon(Q_RESTART, 0, x0, y, cw, 44, G_RESTART, "Restart network");
        y += 44 + 8;
        BtnIcon(Q_SET, 0, x0, y, cw, 44, G_GEAR, "Network settings...");
    }
    else
    {
        T(x0, y + 8, "Devices", pDim, 160, 0);
        y += 22;
        if (!ndev) { T(x0, y + 14, on ? "No devices yet - press Scan." : "Turn Bluetooth on to see devices.", pDim, cw, 0); y += 30; }
        for (i = 0; i < ndev; i++)
        {
            LONG bw = 92;
            Box(x0, y, cw, 40, 14, 0.26f, 1.0f);
            T(x0 + 14, y + 20, devs[i].name, pText, cw - bw - 34, 0);
            Btn(Q_DEV, (int)i, x0 + cw - bw - 6, y + 6, bw, 28, 14, 0.40f);
            Glyph(devs[i].conn ? G_X : G_PLUS, x0 + cw - 6 - bw + 16, y + 20, 6.0f, 0.95f);
            T(x0 + cw - 6 - bw / 2 + 8, y + 20, devs[i].conn ? "Disconnect" : "Connect", pText, bw - 30, 1);
            y += 46;
        }
        y += 8;
        BtnIcon(Q_SCAN, 0, x0, y, cw, 44, G_SCAN, "Scan for devices");
        y += 44 + 8;
        BtnIcon(Q_VIS, 0, x0, y, cw, 44, G_EYE, visible ? "Hide this computer" : "Make this computer visible");
        y += 44 + 8;
        BtnIcon(Q_SET, 0, x0, y, cw, 44, G_GEAR, "Bluetooth settings...");
    }
}

static void Render(void)
{
    int i;
    nh = 0; nt = 0;
    CopyMem(baseBuf, workBuf, (ULONG)(WW * WH * 3));
    Page();
    WritePixelArray(workBuf, 0, 0, WW * 3, &rpPanel, 0, 0, WW, WH, RECTFMT_RGB);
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

static void Present(void)
{
    if (pw) BltBitMapRastPort(bmPanel, MG, MT, pw->RPort, 0, 0, CARD, WH - MT - MG, 0xC0);   /* only the card: the window has no margin */
}

/* ------------------------------------------------------------------ glass picture */
static BOOL PrepGlass(void)
{
    LONG x, y;
    ULONG sum = 0, cnt = 0;
    LONG lum;
    if (!Wall_Read(deskBuf, scr, WX, WY, WW, MAXWH)) ReadPixelArray(deskBuf, 0, 0, WW * 3, &scr->RastPort, WX, WY, WW, MAXWH, RECTFMT_RGB);
    CopyMem(deskBuf, gBuf, (ULONG)(WW * MAXWH * 3));
    glass_set_tint((int)((C.color >> 16) & 0xFF), (int)((C.color >> 8) & 0xFF), (int)(C.color & 0xFF), (int)Clamp(C.tint + 8, 0, 100));
    glass_blur_tint_rgb(gBuf, (int)WW, (int)MAXWH, (int)(C.blur < 15 ? 15 : C.blur));
    for (y = MT; y < MAXWH / 2; y += 3) for (x = MG; x < MG + CARD; x += 5) { UBYTE *q = gBuf + ((size_t)y * WW + x) * 3; sum += (q[0] * 30 + q[1] * 59 + q[2] * 11) / 100; cnt++; }
    lum = cnt ? (LONG)(sum / cnt) : 255;
    effLight = (C.light == 0) ? (lum < 135) : (C.light == 2);
    return TRUE;
}

static void Compose(void)
{
    LONG x, y, c, ch = WH - MT - MG;
    float cx = WW / 2.0f, cy = MT + ch / 2.0f, hw = CARD / 2.0f, hh = ch / 2.0f;
    for (y = 0; y < WH; y++)
        for (x = 0; x < WW; x++)
        {
            float d = SdfRR(x + 0.5f, y + 0.5f, cx, cy, hw, hh, (float)RAD);
            float cov = Fclamp(0.5f - d, 0, 1), t = -d, w1, w2, hi, lo;
            UBYTE *o = baseBuf + ((size_t)y * WW + x) * 3, *dd = deskBuf + ((size_t)y * WW + x) * 3, *gg = gBuf + ((size_t)y * WW + x) * 3;
            hi = t + 0.5f; lo = t - 0.5f; if (lo < 0) lo = 0;
            w1 = (hi < 1 ? hi : 1) - lo; if (w1 < 0) w1 = 0;
            lo = t - 0.5f; if (lo < 1) lo = 1;
            w2 = (hi < 2 ? hi : 2) - lo; if (w2 < 0) w2 = 0;
            for (c = 0; c < 3; c++)
            {
                float gv = gg[c], dv = dd[c];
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
    FreePens();
}

/* ------------------------------------------------------------------ slide DOWN out of the bar */
static LONG Ease(LONG t)
{
    LONG u = 1000 - t;
    return 1000 - (u * u / 1000) * u / 1000;
}

static void Slide(BOOL in)
{
    LONG n, i, prev, CH = WH - MT - MG;
    struct RastPort *rp = pw->RPort;
    if (C.anim == 0) { if (in) Present(); return; }
    n = 20 / Clamp(C.speed, 1, 5);
    if (n < 3) n = 3;
    prev = in ? 0 : CH;
    for (i = 1; i <= n; i++)
    {
        LONG e = Ease((i * 1000) / n), vh = in ? (CH * e) / 1000 : CH - (CH * e) / 1000;
        if (vh > 0) BltBitMapRastPort(bmPanel, MG, MT + CH - vh, rp, 0, 0, CARD, vh, 0xC0);       /* the card, bottom edge leading */
        if (!in && prev > vh) BltBitMapRastPort(bmDesk, MG, MT + vh, rp, 0, vh, CARD, prev - vh, 0xC0);
        prev = vh;
        Delay(1);
    }
    if (in) Present();
    else BltBitMapRastPort(bmDesk, MG, MT, rp, 0, 0, CARD, CH, 0xC0);
}

/* ------------------------------------------------------------------ actions */
static void Relayout(void)
{
    LONG nh2 = NeedH();
    if (nh2 != WH)
    {
        LONG old = WH;
        WH = nh2;
        Compose();
        Render();
        if (nh2 < old) BltBitMapRastPort(bmDesk, MG, nh2 - MG, pw->RPort, 0, nh2 - MG - MT, CARD, old - nh2, 0xC0);
        SizeWindow(pw, 0, nh2 - old);
        Present();
    }
    else { Render(); Present(); }
}

static void Working(const char *s)
{
    snprintf(note, sizeof(note), "%s", s);
    Render(); Present();
}

static void Click(LONG mx, LONG my)
{
    int i, id = 0, arg = 0;
    for (i = nh - 1; i >= 0; i--)
        if (mx >= hits[i].x && mx < hits[i].x + hits[i].w && my >= hits[i].y && my < hits[i].y + hits[i].h) { id = hits[i].id; arg = hits[i].arg; break; }
    if (!id)
    {
        if (mx < MG || mx >= MG + CARD || my >= WH - MG) wantClose = TRUE;       /* click outside the card */
        return;
    }
    switch (id)
    {
    case Q_TOG:
        if (kind == QP_NET)
        {
            if (Net_Running()) { Working("Stopping network..."); Net_Stop(); }
            else               { Working("Starting network..."); Net_Start(); }
        }
        else if (BT_StackLoaded())
        {
            Working("Stopping Bluetooth...");
            WbRun("BTCtrl DISCOVERABLE off CONNECTABLE off STOP", "T:wb_bt.txt");
            ndev = 0; visible = FALSE;
        }
        else
        {
            Working("Starting Bluetooth...");
            WbRun("BTStackLoader", "T:wb_bt.txt");
            LoadDevs();
        }
        break;
    case Q_PREV: if (--vm < 1) { vm = 12; vy--; } break;
    case Q_NEXT: if (++vm > 12) { vm = 1; vy++; } break;
    case Q_TODAY: vy = ty; vm = tm; break;
    case Q_AIR:
        Air_Set(!Air_Get());
        break;
    case Q_RESTART:
        Working("Restarting network...");
        Net_Stop(); Delay(50); Net_Start();
        break;
    case Q_SET:
        App_Open(kind == QP_NET ? APP_NET : APP_BT);
        wantClose = TRUE;
        break;
    case Q_SCAN:
        if (!BT_StackLoaded()) break;
        Working("Scanning for devices...");
        WbRun("BTCtrl SCAN DURATION 8 WAIT", "T:wb_bt.txt");
        LoadDevs();
        break;
    case Q_VIS:
        if (!BT_StackLoaded()) break;
        visible = !visible;
        WbRun(visible ? "BTCtrl DISCOVERABLE on CONNECTABLE on" : "BTCtrl DISCOVERABLE off", "T:wb_bt.txt");
        break;
    case Q_DEV:
        if (arg >= 0 && arg < ndev)
        {
            char c[120];
            Working(devs[arg].conn ? "Disconnecting..." : "Connecting...");
            snprintf(c, sizeof(c), "BTCtrl DEVICE %s %s", devs[arg].addr, devs[arg].conn ? "DISCONNECT" : "CONNECT");
            WbRun(c, "T:wb_bt.txt");
            devs[arg].conn = !devs[arg].conn;
        }
        break;
    }
    note[0] = 0;
    hoverId = 0; hoverArg = 0;
    if (!wantClose) Relayout();
}

static void UpdateHover(LONG mx, LONG my)
{
    int i, id = 0, arg = 0;
    for (i = nh - 1; i >= 0; i--)
        if (mx >= hits[i].x && mx < hits[i].x + hits[i].w && my >= hits[i].y && my < hits[i].y + hits[i].h) { id = hits[i].id; arg = hits[i].arg; break; }
    if (id != hoverId || arg != hoverArg) { hoverId = id; hoverArg = arg; Render(); Present(); }
}

void QP_Run(int which, LONG iconX)
{
    LONG depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    LONG SW = scr->Width, SH = scr->Height;
    BOOL done = FALSE;

    if (depth < 15 || SH < BH + 440) { App_Open(which == QP_NET ? APP_NET : which == QP_BT ? APP_BT : APP_CAL); return; }
    TodayYMD(); vy = ty; vm = tm;   /* tiny screen: old window */
    kind = which; wantClose = FALSE; hoverId = hoverArg = 0; note[0] = 0;
    CARD = Clamp(SW * 22 / 100, 290, 340);
    WW = CARD + 2 * MG; MAXWH = SH - BH;
    WX = Clamp(iconX - WW / 2, 0, SW - WW); WY = BH;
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
    if (kind == QP_BT) { ndev = 0; LoadDevs(); }
    WH = NeedH();
    Compose();
    Render();

    pw = OpenWindowTags(NULL,
        WA_Left, WX + MG, WA_Top, WY + MT, WA_Width, CARD, WA_Height, WH - MT - MG,
        WA_MinWidth, CARD, WA_MaxWidth, CARD, WA_MinHeight, 60, WA_MaxHeight, MAXWH,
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
            if (cl == IDCMP_MOUSEMOVE) UpdateHover(mx + MG, my + MT);
            else if (cl == IDCMP_MOUSEBUTTONS) { if (code == SELECTDOWN) Click(mx + MG, my + MT); }
            else if (cl == IDCMP_RAWKEY)
            {
                if (code == 0x45) wantClose = TRUE;
                else if (kind == QP_CAL && code == 0x4F) { if (--vm < 1) { vm = 12; vy--; } Render(); Present(); }
                else if (kind == QP_CAL && code == 0x4E) { if (++vm > 12) { vm = 1; vy++; } Render(); Present(); }
            }
            else if (cl == IDCMP_NEWSIZE) Present();
            else if (cl == IDCMP_INACTIVEWINDOW) wantClose = TRUE;
            if (wantClose) break;
        }
        if (wantClose) done = TRUE;
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) done = TRUE;
    }
    Slide(FALSE);
    Cleanup();
}

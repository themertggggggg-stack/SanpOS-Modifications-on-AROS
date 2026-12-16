/* widgets_draw.h - drawing code for the Workbench widgets (plain C, no AROS calls: it is also compiled natively to test the look).
   Everything is text: Open Sans Bold, black on light backgrounds, white on dark ones, a few thin lines and one rounded "today" mark. */
#ifndef WIDGETS_DRAW_H
#define WIDGETS_DRAW_H
#include <string.h>
#include <stdio.h>
#include <math.h>
#include "wg_font.h"

enum { WK_CLOCK = 0, WK_CAL, WK_SYS, WK_DISK, WK_WX, WK__N };

typedef struct { unsigned char *p; int w, h; } WgImg;               /* RGB, 3 bytes a pixel */

typedef struct
{
    int hh, mm, day, mon, year, dow;                   /* now (dow 0 = Sunday) */
    int hour24, firstMon;                              /* clock: 24 hour?  calendar: week starts on Monday? */
    long ramUsedKB, ramTotalKB; int tasks; long uptimeMin;
    int nvol; struct { char name[24]; double usedGB, totGB; } vol[4];
    int wxValid; char wxTemp[16], wxDesc[56], wxCity[56], wxFeel[28], wxAge[24];
} WgData;

static const char *WG_MON[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static const char *WG_DOW[7] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };

/* ---------------------------------------------------------------- calendar maths */
static long Wg_DaysFrom(int y, int m, int d)           /* y/m/d -> days since 1970-01-01 */
{
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}
static int Wg_DaysIn(int y, int m)
{
    static const int dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}
static int Wg_Dow(int y, int m, int d) { long z = Wg_DaysFrom(y, m, d); int r = (int)((z + 4) % 7); return r < 0 ? r + 7 : r; }

/* ---------------------------------------------------------------- text */
static int Wg_Idx(const WgFace *f, int c)
{
    int i;
    for (i = 0; i < f->count; i++) if (f->code[i] == c) return i;
    return -1;
}
static int Wg_TextW(int face, const char *s)
{
    const WgFace *f = &WGFACES[face]; int w16 = 0;
    for (; *s; s++)
    {
        int c = (unsigned char)*s, i = Wg_Idx(f, c);
        if (c == 0xC2 && (unsigned char)s[1] == 0xB0) { s++; c = 176; i = Wg_Idx(f, c); }     /* UTF-8 degree sign */
        if (i < 0) i = Wg_Idx(f, '?');
        if (i >= 0) w16 += f->g[i].adv16;
    }
    return (w16 + 8) >> 4;
}
static void Wg_Blend(WgImg *im, int x, int y, int rgb, float a)
{
    unsigned char *p;
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || a <= 0.004f) return;
    if (a > 1.0f) a = 1.0f;
    p = im->p + ((size_t)y * im->w + x) * 3;
    p[0] = (unsigned char)(p[0] + (((rgb >> 16) & 255) - p[0]) * a);
    p[1] = (unsigned char)(p[1] + (((rgb >> 8) & 255) - p[1]) * a);
    p[2] = (unsigned char)(p[2] + ((rgb & 255) - p[2]) * a);
}
/* draws s with its left edge at x and its baseline at by; returns the width. align: 0 left, 1 centre, 2 right (x is then the centre / right edge) */
static int Wg_Text(WgImg *im, int face, int x, int by, const char *s, int rgb, float alpha, int align)
{
    const WgFace *f = &WGFACES[face]; int tw = Wg_TextW(face, s), pen16;
    if (align == 1) x -= tw / 2; else if (align == 2) x -= tw;
    pen16 = x << 4;
    for (; *s; s++)
    {
        int c = (unsigned char)*s, i;
        if (c == 0xC2 && (unsigned char)s[1] == 0xB0) { s++; c = 176; }
        i = Wg_Idx(f, c); if (i < 0) i = Wg_Idx(f, '?');
        if (i < 0) continue;
        {
            const WgGlyph *g = &f->g[i]; const unsigned char *b = f->bits + g->off;
            int gx = ((pen16 + 8) >> 4) + g->bx, gy = by + g->by, xx, yy;
            for (yy = 0; yy < g->h; yy++)
                for (xx = 0; xx < g->w; xx++)
                { unsigned char v = b[yy * g->w + xx]; if (v) Wg_Blend(im, gx + xx, gy + yy, rgb, alpha * (v / 255.0f)); }
            pen16 += g->adv16;
        }
    }
    return tw;
}
static float Wg_Sdf(float px, float py, float cx, float cy, float hx, float hy, float r)
{
    float qx = fabsf(px - cx) - (hx - r), qy = fabsf(py - cy) - (hy - r);
    float ax = qx > 0 ? qx : 0, ay = qy > 0 ? qy : 0, m = qx > qy ? qx : qy;
    return sqrtf(ax * ax + ay * ay) + (m < 0 ? m : 0) - r;
}
static void Wg_RRect(WgImg *im, float x, float y, float w, float h, float r, int rgb, float alpha)
{
    int xx, yy, x0 = (int)x - 1, y0 = (int)y - 1, x1 = (int)(x + w) + 1, y1 = (int)(y + h) + 1;
    for (yy = y0; yy <= y1; yy++)
        for (xx = x0; xx <= x1; xx++)
        {
            float d = Wg_Sdf(xx + 0.5f, yy + 0.5f, x + w / 2, y + h / 2, w / 2, h / 2, r);
            if (d < 0.5f) Wg_Blend(im, xx, yy, rgb, alpha * (d < -0.5f ? 1.0f : 0.5f - d));
        }
}
static void Wg_Bar(WgImg *im, int x, int y, int w, int h, float frac, int rgb)   /* thin track + fill */
{
    if (frac < 0) frac = 0; if (frac > 1) frac = 1;
    Wg_RRect(im, (float)x, (float)y, (float)w, (float)h, h / 2.0f, rgb, 0.22f);
    if (frac > 0.004f) Wg_RRect(im, (float)x, (float)y, w * frac < h ? (float)h : w * frac, (float)h, h / 2.0f, rgb, 0.95f);
}

/* ---------------------------------------------------------------- sizes */
#define WG_PAD 10
static void Wg_Size(int kind, const WgData *d, int *w, int *h)
{
    char s[64];
    switch (kind)
    {
    case WK_CLOCK:
        snprintf(s, sizeof s, "%02d:%02d", d->hh, d->mm);
        { int a = Wg_TextW(0, "00:00") + 6, b = Wg_TextW(2, "Wednesday, September 30") + 4; *w = (a > b ? a : b) + 2 * WG_PAD; }
        *h = WG_PAD + 78 + 24 + 22 + WG_PAD; break;
    case WK_CAL:  *w = 7 * 46 + 2 * WG_PAD; *h = WG_PAD + 34 + 34 + 28 + 6 * 38 + WG_PAD; break;
    case WK_SYS:  *w = 300 + 2 * WG_PAD; *h = WG_PAD + 4 * 62 + WG_PAD; break;
    case WK_DISK: *w = 340 + 2 * WG_PAD; *h = WG_PAD + 38 + (d->nvol ? d->nvol : 1) * 58 + WG_PAD; break;
    default:      *w = 360 + 2 * WG_PAD; *h = WG_PAD + 96 + 70 + WG_PAD; break;
    }
}

static void Wg_Mem(char *out, int n, long kb)
{
    if (kb >= 1024L * 1024L) snprintf(out, n, "%.1f GB", kb / (1024.0 * 1024.0)); else snprintf(out, n, "%ld MB", kb / 1024L);
}

/* ---------------------------------------------------------------- the widgets. fg = text colour (0x000000 or 0xFFFFFF), bg = the opposite one */
static void Wg_Draw(WgImg *im, int kind, const WgData *d, int fg, int bg)
{
    char s[96], t[48]; int i, W = im->w, P = WG_PAD;
    switch (kind)
    {
    case WK_CLOCK:
    {
        int hh = d->hh; const char *ap = "";
        if (!d->hour24) { ap = hh >= 12 ? "PM" : "AM"; hh = hh % 12; if (hh == 0) hh = 12; }
        snprintf(s, sizeof s, d->hour24 ? "%02d:%02d" : "%d:%02d", hh, d->mm);
        { int tw = Wg_Text(im, 0, P, P + 78, s, fg, 1.0f, 0); if (ap[0]) Wg_Text(im, 2, P + tw + 8, P + 78, ap, fg, 0.55f, 0); }
        snprintf(s, sizeof s, "%s, %s %d", WG_DOW[d->dow], WG_MON[d->mon - 1], d->day);
        Wg_Text(im, 2, P + 3, P + 78 + 40, s, fg, 0.70f, 0);
        break;
    }
    case WK_CAL:
    {
        int first = Wg_Dow(d->year, d->mon, 1), dim = Wg_DaysIn(d->year, d->mon), off, cell = 46, x0 = P, gy, k;
        static const char *wl[7] = { "S", "M", "T", "W", "T", "F", "S" };
        snprintf(s, sizeof s, "%s %d", WG_MON[d->mon - 1], d->year);
        Wg_Text(im, 1, P + 2, P + 30, s, fg, 1.0f, 0);
        for (k = 0; k < 7; k++)
            Wg_Text(im, 3, x0 + k * cell + cell / 2, P + 34 + 30, wl[d->firstMon ? (k + 1) % 7 : k], fg, 0.50f, 1);
        off = d->firstMon ? (first + 6) % 7 : first;
        gy = P + 34 + 34 + 28;                                         /* top of the grid */
        for (k = 1; k <= dim; k++)
        {
            int idx = off + k - 1, cx = x0 + (idx % 7) * cell + cell / 2, ry = gy + (idx / 7) * 38;
            snprintf(t, sizeof t, "%d", k);
            if (k == d->day)
            {
                Wg_RRect(im, (float)(cx - 19), (float)(ry - 3), 38.0f, 32.0f, 11.0f, fg, 1.0f);
                Wg_Text(im, 2, cx, ry + 21, t, bg, 1.0f, 1);
            }
            else Wg_Text(im, 2, cx, ry + 21, t, fg, 0.92f, 1);
        }
        break;
    }
    case WK_SYS:
    {
        int y = P, bw = W - 2 * P; float f; char a[24], b[24];
        f = d->ramTotalKB > 0 ? (float)d->ramUsedKB / d->ramTotalKB : 0;
        Wg_Text(im, 3, P + 2, y + 16, "MEMORY", fg, 0.50f, 0);
        snprintf(s, sizeof s, "%d%%", (int)(f * 100 + 0.5f)); Wg_Text(im, 1, P + 2, y + 50, s, fg, 1.0f, 0);
        Wg_Mem(a, sizeof a, d->ramUsedKB); Wg_Mem(b, sizeof b, d->ramTotalKB);
        snprintf(s, sizeof s, "%s of %s", a, b); Wg_Text(im, 3, W - P - 2, y + 50, s, fg, 0.70f, 2);
        Wg_Bar(im, P + 2, y + 58, bw - 4, 5, f, fg);
        y += 80;
        Wg_Text(im, 3, P + 2, y + 16, "FREE", fg, 0.50f, 0);
        Wg_Mem(s, sizeof s, d->ramTotalKB - d->ramUsedKB); Wg_Text(im, 1, P + 2, y + 50, s, fg, 1.0f, 0);
        y += 80;
        Wg_Text(im, 3, P + 2, y + 16, "UPTIME", fg, 0.50f, 0);
        if (d->uptimeMin >= 60) snprintf(s, sizeof s, "%ldh %ldm", d->uptimeMin / 60, d->uptimeMin % 60); else snprintf(s, sizeof s, "%ld min", d->uptimeMin);
        Wg_Text(im, 1, P + 2, y + 50, s, fg, 1.0f, 0);
        break;
    }
    case WK_DISK:
    {
        int y = P + 26, bw = W - 2 * P;
        Wg_Text(im, 3, P + 2, P + 16, "DISKS", fg, 0.50f, 0);
        if (!d->nvol) { Wg_Text(im, 2, P + 2, y + 34, "No disks found", fg, 0.7f, 0); break; }
        for (i = 0; i < d->nvol; i++, y += 58)
        {
            float f = d->vol[i].totGB > 0 ? (float)(d->vol[i].usedGB / d->vol[i].totGB) : 0;
            Wg_Text(im, 2, P + 2, y + 24, d->vol[i].name, fg, 1.0f, 0);
            snprintf(s, sizeof s, "%.1f of %.1f GB", d->vol[i].usedGB, d->vol[i].totGB);
            Wg_Text(im, 3, W - P - 2, y + 24, s, fg, 0.70f, 2);
            Wg_Bar(im, P + 2, y + 34, bw - 4, 5, f, fg);
        }
        break;
    }
    default:
    {
        if (!d->wxValid)
        {
            Wg_Text(im, 2, P + 2, P + 30, "Weather", fg, 1.0f, 0);
            Wg_Text(im, 3, P + 2, P + 60, "Open SanpOS Weather once to choose a place.", fg, 0.60f, 0);
            break;
        }
        Wg_Text(im, 0, P, P + 78, d->wxTemp, fg, 1.0f, 0);
        Wg_Text(im, 2, P + 3, P + 78 + 36, d->wxDesc, fg, 0.90f, 0);
        snprintf(s, sizeof s, "%s%s%s", d->wxCity, d->wxFeel[0] ? "   " : "", d->wxFeel);
        Wg_Text(im, 3, P + 3, P + 78 + 36 + 28, s, fg, 0.55f, 0);
        break;
    }
    }
}

/* average brightness 0..255 of a rectangle of an RGB picture (sampled) */
static int Wg_Lum(const unsigned char *rgb, int pw, int x, int y, int w, int h)
{
    long sum = 0, n = 0; int xx, yy;
    for (yy = y; yy < y + h; yy += 3)
        for (xx = x; xx < x + w; xx += 3)
        { const unsigned char *p = rgb + ((size_t)yy * pw + xx) * 3; sum += (p[0] * 54 + p[1] * 183 + p[2] * 19) >> 8; n++; }
    return n ? (int)(sum / n) : 128;
}
#endif

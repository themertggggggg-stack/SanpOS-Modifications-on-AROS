#include "glass.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>

static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

/* one box-blur pass, horizontal then vertical, on a w*h RGB float-free byte image (3 bytes/pixel) */
static void box_h(const unsigned char *src, unsigned char *dst, int w, int h, int r)
{
    int y, x, c, n = 2 * r + 1;
    for (y = 0; y < h; y++)
        for (c = 0; c < 3; c++) {
            const unsigned char *s = src + (size_t)y * w * 3 + c;
            unsigned char *d = dst + (size_t)y * w * 3 + c;
            int sum = 0;
            for (x = -r; x <= r; x++) { int xx = x < 0 ? 0 : (x >= w ? w - 1 : x); sum += s[xx * 3]; }
            for (x = 0; x < w; x++) {
                int add = x + r + 1, sub = x - r;
                d[x * 3] = (unsigned char)(sum / n);
                add = add >= w ? w - 1 : add;
                sub = sub < 0 ? 0 : sub;
                sum += s[add * 3] - s[sub * 3];
            }
        }
}

static void box_v(const unsigned char *src, unsigned char *dst, int w, int h, int r)
{
    int y, x, c, n = 2 * r + 1;
    for (x = 0; x < w; x++)
        for (c = 0; c < 3; c++) {
            const unsigned char *s = src + (size_t)x * 3 + c;
            unsigned char *d = dst + (size_t)x * 3 + c;
            int sum = 0;
            for (y = -r; y <= r; y++) { int yy = y < 0 ? 0 : (y >= h ? h - 1 : y); sum += s[(size_t)yy * w * 3]; }
            for (y = 0; y < h; y++) {
                int add = y + r + 1, sub = y - r;
                d[(size_t)y * w * 3] = (unsigned char)(sum / n);
                add = add >= h ? h - 1 : add;
                sub = sub < 0 ? 0 : sub;
                sum += s[(size_t)add * w * 3] - s[(size_t)sub * w * 3];
            }
        }
}

/* signed distance from point (x,y) to a rounded rectangle; negative inside */
static float sdf_round_rect(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float inside = (qx > qy ? qx : qy);
    if (inside > 0) inside = 0;
    return sqrtf(ox * ox + oy * oy) + inside - r;
}

void glass_render(unsigned char *buf, int stride, int w, int h,
                  int px, int py, int pw, int ph, const GlassParams *gp)
{
    unsigned char *orig, *a, *b;
    float corner, tint, shadow, hw, hh, cx, cy;
    int x, y, i, passes;

    if (!buf || w < 4 || h < 4 || pw < 4 || ph < 4) return;
    orig = (unsigned char *)malloc((size_t)w * h * 3);
    a = (unsigned char *)malloc((size_t)w * h * 3);
    b = (unsigned char *)malloc((size_t)w * h * 3);
    if (!orig || !a || !b) { free(orig); free(a); free(b); return; }

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            const unsigned char *p = buf + (size_t)y * stride + (size_t)x * 4;
            unsigned char *o = orig + ((size_t)y * w + x) * 3;
            o[0] = p[1]; o[1] = p[2]; o[2] = p[3];
        }
    memcpy(a, orig, (size_t)w * h * 3);

    if (gp->blur > 0) {                       /* 3 box passes ~ gaussian */
        int r = gp->blur > 40 ? 40 : gp->blur;
        for (passes = 0; passes < 3; passes++) {
            box_h(a, b, w, h, r);
            box_v(b, a, w, h, r);
        }
    }

    corner = (float)gp->corner;
    if (corner > ph / 2.0f) corner = ph / 2.0f;
    if (corner > pw / 2.0f) corner = pw / 2.0f;
    tint = clampf(gp->tint / 100.0f, 0, 1);
    shadow = clampf(gp->shadow / 100.0f, 0, 1);
    hw = pw / 2.0f; hh = ph / 2.0f; cx = px + hw; cy = py + hh;

    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float d = sdf_round_rect(fx, fy, cx, cy, hw, hh, corner);
            float cov = clampf(0.5f - d, 0, 1);
            const unsigned char *o = orig + ((size_t)y * w + x) * 3;
            const unsigned char *g = a + ((size_t)y * w + x) * 3;
            unsigned char *p = buf + (size_t)y * stride + (size_t)x * 4;
            float col[3], base[3];
            float ry = clampf((fy - py) / (float)ph, 0, 1);
            float t = clampf(tint + 0.14f * (1.0f - 2.0f * ry), 0, 1);   /* lighter at the top */
            float edge = -d;                                              /* distance inside the pill */
            int c;

            /* shadow outside the pill, offset downwards */
            {
                float d2 = sdf_round_rect(fx, fy - 3.0f, cx, cy, hw, hh, corner);
                float s = 0;
                if (d2 < 9.0f) { float k = 1.0f - clampf(d2, 0, 9.0f) / 9.0f; s = shadow * 0.38f * k * k; }
                for (c = 0; c < 3; c++) base[c] = o[c] * (1.0f - s);
            }
            if (cov <= 0.0f) {
                for (c = 0; c < 3; c++) p[1 + c] = (unsigned char)(base[c] + 0.5f);
                p[0] = 255;
                continue;
            }
            for (c = 0; c < 3; c++) col[c] = g[c] * (1.0f - t) + 255.0f * t;
            if (edge < 1.6f) {                                            /* thin edge definition */
                float k = clampf(1.0f - edge / 1.6f, 0, 1);
                float hi = ry < 0.5f ? 0.55f : 0.20f;                      /* brighter rim on top half */
                for (c = 0; c < 3; c++) {
                    col[c] = col[c] * (1.0f - 0.10f * k) ;                 /* faint dark hairline */
                    col[c] = col[c] + (255.0f - col[c]) * hi * k * 0.6f;
                }
            }
            for (c = 0; c < 3; c++) p[1 + c] = (unsigned char)(base[c] * (1.0f - cov) + col[c] * cov + 0.5f);
            p[0] = 255;
        }
    (void)i;
    free(orig); free(a); free(b);
}

void glass_render_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, const GlassParams *gp)
{
    unsigned char *t;
    int i, n = w * h;
    if (!rgb || w < 4 || h < 4) return;
    t = (unsigned char *)malloc((size_t)n * 4);
    if (!t) return;
    for (i = 0; i < n; i++) { t[i*4] = 255; t[i*4+1] = rgb[i*3]; t[i*4+2] = rgb[i*3+1]; t[i*4+3] = rgb[i*3+2]; }
    glass_render(t, w * 4, w, h, px, py, pw, ph, gp);
    for (i = 0; i < n; i++) { rgb[i*3] = t[i*4+1]; rgb[i*3+1] = t[i*4+2]; rgb[i*3+2] = t[i*4+3]; }
    free(t);
}

/* Flat Windows-11-style bar: solid fill, 1px outline, rounded corners, faint shadow. No blur, no gradient. */
void flat_render_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph,
                     int corner, int shadow, const unsigned char *fill, const unsigned char *edge)
{
    float cr = (float)corner, hw = pw / 2.0f, hh = ph / 2.0f, cx = px + hw, cy = py + hh, sh = clampf(shadow / 100.0f, 0, 1);
    int x, y, c;
    if (!rgb || w < 4 || h < 4 || pw < 4 || ph < 4) return;
    if (cr > ph / 2.0f) cr = ph / 2.0f;
    if (cr > pw / 2.0f) cr = pw / 2.0f;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float d = sdf_round_rect(fx, fy, cx, cy, hw, hh, cr);
            float cov = clampf(0.5f - d, 0, 1);                 /* pill coverage (antialiased) */
            float rim = clampf(1.0f - (-d - 0.0f), 0, 1);       /* 1px band just inside the edge */
            unsigned char *p = rgb + ((size_t)y * w + x) * 3;
            float base[3], col[3], s = 0;
            float d2 = sdf_round_rect(fx, fy - 2.0f, cx, cy, hw, hh, cr);
            if (d2 < 6.0f) { float k = 1.0f - clampf(d2, 0, 6.0f) / 6.0f; s = sh * 0.30f * k * k; }
            for (c = 0; c < 3; c++) {
                base[c] = p[c] * (1.0f - s);
                col[c] = fill[c] * (1.0f - rim) + edge[c] * rim;
                p[c] = (unsigned char)(base[c] * (1.0f - cov) + col[c] * cov + 0.5f);
            }
        }
}


static int g_tr = 255, g_tg = 255, g_tb = 255, g_tp = 0;      /* tint colour and strength (0..100) */
void glass_set_tint(int r, int gr, int b, int pct)
{
    g_tr = r; g_tg = gr; g_tb = b;
    g_tp = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
}

static int g_skipL, g_skipR, g_noblur, g_skipB, g_full;
void glass_set_full(int on) { g_full = on; }
void glass_set_skip_bottom(int on) { g_skipB = on; }
void glass_set_edges(int skip_left, int skip_right) { g_skipL = skip_left; g_skipR = skip_right; }
void glass_set_noblur(int on) { g_noblur = on; }

void blur_bar_rgb_ex(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, int corner, int radius, int block)
{
    unsigned char *a, *b;
    float cr = (float)corner, hw, hh, cx, cy;
    int x, y, c, passes, r = radius;
    if (g_skipL || g_skipR) {                  /* a side that touches the monitor edge runs off-screen: no side line, no round corner */
        int L = g_skipL ? -4000 : px, R = g_skipR ? w + 4000 : px + pw;
        px = L; pw = R - L;
    }
    if (!rgb || w < 4 || h < 4 || pw < 4 || ph < 4) return;
    if (r < 1) r = 1;
    if (r > 120) r = 120;
    if (cr > ph) cr = (float)ph;
    if (cr > pw / 2.0f) cr = pw / 2.0f;
    a = (unsigned char *)malloc((size_t)w * h * 3);
    b = (unsigned char *)malloc((size_t)w * h * 3);
    if (!a || !b) { free(a); free(b); return; }
    memcpy(a, rgb, (size_t)w * h * 3);
    if (!g_noblur) for (passes = 0; passes < 4; passes++) { box_h(a, b, w, h, r); box_v(b, a, w, h, r > h ? h : r); }

    /* rounded rect that extends 2*corner below the bar, so only the top corners are round; the bar's own bottom row clips it */
    hw = pw / 2.0f; hh = g_full ? ph / 2.0f : (ph + 2.0f * cr + (g_skipB ? 4000.0f : 0.0f)) / 2.0f; cx = px + hw; cy = py + hh;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float d = sdf_round_rect(fx, fy, cx, cy, hw, hh, cr);
            float cov;
            /* block: 1 = square top-left corner, 2 = square top-right corner (bar sits in a screen corner) */
            if (block == 1 && fx < px + cr && fy < py + cr) d = sdf_round_rect(fx, fy, cx, cy, hw, hh, 0.0f);
            else if (block == 2 && fx > px + pw - cr && fy < py + cr) d = sdf_round_rect(fx, fy, cx, cy, hw, hh, 0.0f);
            cov = clampf(0.5f - d, 0, 1) * (g_full ? 1.0f : clampf((py + ph) - fy + 0.5f, 0, 1));
            float t = -d;                                   /* depth inside the shape (0 = edge) */
            float w1, w2, col[3];
            unsigned char *p = rgb + ((size_t)y * w + x) * 3;
            const unsigned char *g = a + ((size_t)y * w + x) * 3;
            if (cov <= 0) continue;
            /* two 1px rings along the top and the sides (like the Windows 11 taskbar):
               outer = slightly darker, inner = slightly lighter; both derived from the blurred colour, so they stay natural */
            w1 = clampf((t + 0.5f < 1.0f ? t + 0.5f : 1.0f) - (t - 0.5f > 0.0f ? t - 0.5f : 0.0f), 0, 1);
            w2 = clampf((t + 0.5f < 2.0f ? t + 0.5f : 2.0f) - (t - 0.5f > 1.0f ? t - 0.5f : 1.0f), 0, 1);
            for (c = 0; c < 3; c++) {
                col[c] = g[c];
                if (g_tp > 0 && !g_noblur) {
                    float tc = (c == 0) ? (float)g_tr : ((c == 1) ? (float)g_tg : (float)g_tb);
                    col[c] = col[c] * (1.0f - g_tp / 100.0f) + tc * (g_tp / 100.0f);
                }
                col[c] = col[c] * (1.0f - 0.20f * w1) + 0.20f * w1 * (col[c] * 0.55f);
                col[c] = col[c] * (1.0f - 0.32f * w2) + 0.32f * w2 * (col[c] + (255.0f - col[c]) * 0.55f);
                p[c] = (unsigned char)(p[c] * (1.0f - cov) + col[c] * cov + 0.5f);
            }
        }
    free(a); free(b);
}

void blur_bar_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, int corner, int radius)
{
    blur_bar_rgb_ex(rgb, w, h, px, py, pw, ph, corner, radius, 0);
}

/* Blur + tint a whole RGB buffer (no shape, no outline): used for the slide-in menu panel. */
void glass_blur_tint_rgb(unsigned char *rgb, int w, int h, int radius)
{
    unsigned char *a, *b;
    int x, y, c, passes, r = radius;
    if (!rgb || w < 4 || h < 4) return;
    if (r < 1) r = 1;
    if (r > 120) r = 120;
    a = (unsigned char *)malloc((size_t)w * h * 3);
    b = (unsigned char *)malloc((size_t)w * h * 3);
    if (!a || !b) { free(a); free(b); return; }
    memcpy(a, rgb, (size_t)w * h * 3);
    for (passes = 0; passes < 4; passes++) { box_h(a, b, w, h, r > w ? w : r); box_v(b, a, w, h, r > h ? h : r); }
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            unsigned char *p = rgb + ((size_t)y * w + x) * 3;
            const unsigned char *g = a + ((size_t)y * w + x) * 3;
            for (c = 0; c < 3; c++) {
                float col = g[c];
                if (g_tp > 0) {
                    float tc = (c == 0) ? (float)g_tr : ((c == 1) ? (float)g_tg : (float)g_tb);
                    col = col * (1.0f - g_tp / 100.0f) + tc * (g_tp / 100.0f);
                }
                p[c] = (unsigned char)(col + 0.5f);
            }
        }
    free(a); free(b);
}

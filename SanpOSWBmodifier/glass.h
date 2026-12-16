#ifndef GLASS_H
#define GLASS_H
/* Frosted-glass renderer for the SanpOS Launcher. Plain C, no OS calls.
 * Pixels are 4 bytes each in the order A,R,G,B (AROS RECTFMT_ARGB). */

typedef struct {
    int corner;    /* corner radius in pixels (0 = square)            */
    int blur;      /* blur radius in pixels (0 = no blur)             */
    int tint;      /* white overlay opacity 0..100                    */
    int shadow;    /* drop shadow strength 0..100                     */
} GlassParams;

/* buf: w*h pixels, stride in bytes. The glass pill is the rectangle
 * (px,py,pw,ph) inside it; everything else keeps the original pixels
 * (plus a soft shadow). */
void glass_render(unsigned char *buf, int stride, int w, int h,
                  int px, int py, int pw, int ph, const GlassParams *gp);
/* Same, for tightly packed R,G,B pixels (3 bytes each, no stride). */
void glass_render_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, const GlassParams *gp);
/* Flat bar: fill/edge are {R,G,B}. */
void flat_render_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph,
                     int corner, int shadow, const unsigned char *fill, const unsigned char *edge);
/* Pure blur bar: the rectangle (px,py,pw,ph) becomes a heavily blurred copy of what is behind it.
 * Only the TOP corners are rounded (radius corner); the bottom edge is square. No tint, no shadow, no outline. */
void blur_bar_rgb(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, int corner, int radius);
/* Same, with block = 1 (square top-left corner) or 2 (square top-right corner): for a bar that sits in a screen corner. */
void blur_bar_rgb_ex(unsigned char *rgb, int w, int h, int px, int py, int pw, int ph, int corner, int radius, int block);
/* Tint for blur_bar_rgb: colour and strength 0..100 (0 = no tint). */
void glass_set_tint(int r, int g, int b, int pct);
/* Bar ends that touch the monitor edge: no edge lines / rounded corner there (the glass runs straight off-screen).
 * Applies to the next blur_bar_rgb call(s) until changed. */
void glass_set_edges(int skip_left, int skip_right);
/* 1 = no blur and no tint at all: the bar keeps only its edge lines. */
void glass_set_noblur(int on);
/* 1 = the lower edge of the shape also runs off the buffer (no line there): used by the top bar, whose screen-top side is the flipped bottom. */
void glass_set_skip_bottom(int on);
/* 1 = blur_bar_rgb_ex makes a free-floating pill: all four corners rounded (used by the side launcher). */
void glass_set_full(int on);
/* Blur + tint a whole RGB buffer (no shape, no outline). */
void glass_blur_tint_rgb(unsigned char *rgb, int w, int h, int radius);
#endif

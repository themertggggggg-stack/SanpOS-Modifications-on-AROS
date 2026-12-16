#ifndef DRAWERPOP_H
#define DRAWERPOP_H
#include <exec/types.h>
#include <graphics/text.h>

struct DPStyle {
    LONG  blur, tint, corner;          /* same values as the bar                      */
    UBYTE tr, tg, tb;                  /* tint colour of the bar                      */
    LONG  speed;                       /* 1 slow .. 5 fast (the bar's animation speed) */
};

/* Opens the drawer menu above the bar and runs it until it has closed.
 *   path     the drawer (a folder)           title   name shown in the header
 *   anchorX  screen x of the drawer's icon   bottomY screen y where the menu ends (just above the bar)
 *   font     small label font (may be NULL)
 * Chosen items are opened with OpenWorkbenchObject(). */
void DrawerPopup_Run(const char *path, const char *title, LONG anchorX, LONG bottomY,
                     const struct DPStyle *st, struct TextFont *font);
/* lighten (amt > 0) or darken (amt < 0) a rounded rectangle inside a packed RGB buffer, soft edges */
void DP_Blend(UBYTE *px, LONG w, LONG h, LONG x0, LONG y0, LONG pw, LONG ph, float r, float amt);
#endif

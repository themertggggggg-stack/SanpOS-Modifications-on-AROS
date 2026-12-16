/* mmenu - the SanpOS rounded dark menu (used by the icon bar, the top bar and the bar's right-click menu) */
#ifndef MMENU_H
#define MMENU_H
#include <exec/types.h>
#include <intuition/intuition.h>

enum { MMF_SEP = 1, MMF_OFF = 2, MMF_CHECK = 4, MMF_SLIDER = 8, MMF_HDR = 16 };
struct MMItem {
    const char *label;
    int id;            /* returned when chosen (> 0) */
    int flags;         /* MMF_* */
};

/* Opens the menu at (x,y) (screen coordinates; it opens upward / leftward when there is no room), waits for a choice
 * and returns the item id, or 0 if the menu was dismissed.  The mouse button may still be held (release picks).
 * slider: pointer to a 0..100 value for the MMF_SLIDER row (may be NULL); onSlide(value, final) is called while dragging. */
int MMenu_Run(struct Screen *scr, LONG x, LONG y, struct MMItem *it, int n, int *slider, void (*onSlide)(int value, int final));
#endif

/* fade.c - full-screen fade to black (shutdown/restart) and from black (start-up).
 * Snapshots the screen, covers it with a borderless window and redraws the
 * snapshot darker each frame for FADE_MS.  Skipped if ENV:SanpOS/NoFade exists. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <string.h>
#include "wbmod.h"

#define FADE_MS 500
#define HOLD_MS 100

static struct Window *cover;       /* kept open (black) after Fade_Out */

static ULONG Ms(void)
{
    ULONG s, m;
    CurrentTime(&s, &m);
    return (s % 1000000UL) * 1000UL + m / 1000UL;
}

static BOOL Disabled(void)
{
    BPTR l = Lock("ENV:SanpOS/NoFade", ACCESS_READ);
    if (l) { UnLock(l); return TRUE; }
    return FALSE;
}

/* dir: 0 = to black, 1 = from black */
static void Run(int dir)
{
    struct Screen *s;
    UBYTE *src = NULL, *dst = NULL;
    LONG w, h, n;
    ULONG t0, el;
    UBYTE lut[256];
    int i;

    if (Disabled()) return;
    if (!(s = LockPubScreen(NULL))) return;
    w = s->Width; h = s->Height; n = w * h * 3;
    src = AllocVec(n, MEMF_ANY);
    dst = AllocVec(n, MEMF_ANY);
    if (!src || !dst) goto done;

    ReadPixelArray(src, 0, 0, w * 3, &s->RastPort, 0, 0, w, h, RECTFMT_RGB);

    if (cover) { CloseWindow(cover); cover = NULL; }
    cover = OpenWindowTags(NULL,
        WA_Left, 0, WA_Top, 0, WA_Width, w, WA_Height, h,
        WA_Borderless, TRUE, WA_Activate, FALSE, WA_RMBTrap, TRUE,
        WA_CustomScreen, (IPTR)s, WA_BackFill, LAYERS_NOBACKFILL,
        WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        TAG_DONE);
    if (!cover) goto done;
    WindowToFront(cover);

    if (dir == 1) {                          /* black first, short hold */
        memset(dst, 0, n);
        WritePixelArray(dst, 0, 0, w * 3, cover->RPort, 0, 0, w, h, RECTFMT_RGB);
        Delay(HOLD_MS / 20 ? HOLD_MS / 20 : 1);      /* Delay is in 1/50 s ticks */
    }

    t0 = Ms();
    for (;;) {
        ULONG f;                                         /* brightness 0..256 */
        el = Ms() - t0;
        if (el >= FADE_MS) break;
        f = (dir == 0) ? 256 - (el * 256 / FADE_MS) : (el * 256 / FADE_MS);
        for (i = 0; i < 256; i++) lut[i] = (UBYTE)((i * f) >> 8);
        {
            LONG k;
            for (k = 0; k < n; k++) dst[k] = lut[src[k]];
        }
        WritePixelArray(dst, 0, 0, w * 3, cover->RPort, 0, 0, w, h, RECTFMT_RGB);
        WaitTOF();
    }
    if (dir == 0) {                                      /* end fully black and stay */
        memset(dst, 0, n);
        WritePixelArray(dst, 0, 0, w * 3, cover->RPort, 0, 0, w, h, RECTFMT_RGB);
    } else {
        WritePixelArray(src, 0, 0, w * 3, cover->RPort, 0, 0, w, h, RECTFMT_RGB);
        CloseWindow(cover); cover = NULL;
    }
done:
    if (src) FreeVec(src);
    if (dst) FreeVec(dst);
    UnlockPubScreen(NULL, s);
}

void Fade_Out(void) { Run(0); }      /* leaves the screen black */
void Fade_In(void)  { Run(1); }

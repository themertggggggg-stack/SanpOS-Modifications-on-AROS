/* WinMax - SanpOS "maximize": the zoom button (or a title-bar double click) fills the Workbench between the top bar and the
 * dock, leaving a small margin (default 5 px) on every side.  Zoom again and the window goes back to where it was.
 * Put it in SYS:WBStartup.  The top bar and the dock publish their size in ENV:SanpOS/ReserveTop and ENV:SanpOS/ReserveBottom.
 * Off if ENV:SanpOS/NoWinMax exists.  ENV:SanpOS/MaxMargin = margin in pixels (0-40, default 5).  "WinMax QUIT" stops it. */
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include <exec/types.h>
#include <exec/ports.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>

#define PORTNAME "WinMax.port"
#define MAXW 96

struct IntuitionBase *IntuitionBase;

typedef struct { struct Window *w; BOOL zoomed; BOOL ours; LONG sx, sy, sw, sh; LONG tx, ty, tw, th; } Rec;

static LONG EnvNum(const char *name, LONG def, LONG lo, LONG hi)
{
    char b[16]; LONG n = def;
    if (GetVar((CONST_STRPTR)name, b, sizeof b, GVF_GLOBAL_ONLY) > 0) { n = atoi(b); if (n < lo) n = lo; if (n > hi) n = hi; }
    return n;
}
static BOOL Off(void)
{
    BPTR l = Lock((CONST_STRPTR)"ENV:SanpOS/NoWinMax", ACCESS_READ);
    if (l) { UnLock(l); return TRUE; }
    return FALSE;
}

/* the area windows may use: x,y,w,h on this screen */
static void WorkArea(struct Screen *s, LONG *x, LONG *y, LONG *w, LONG *h)
{
    LONG m = EnvNum("SanpOS/MaxMargin", 5, 0, 40);
    LONG top = EnvNum("SanpOS/ReserveTop", s->BarHeight + 1, 0, 400);
    LONG bot = EnvNum("SanpOS/ReserveBottom", 0, 0, 600);
    *x = m; *y = top + m; *w = s->Width - 2 * m; *h = s->Height - top - bot - 2 * m;
}

static void Poll(Rec *tab, LONG *ntab)
{
    static struct { struct Window *w; LONG x, y, wd, ht; ULONG fl; WORD minw, minh; UWORD maxw, maxh; struct Screen *s; } c[MAXW];
    LONG n = 0, i, j; struct Screen *s; struct Window *w; ULONG lock;
    lock = LockIBase(0);
    for (s = IntuitionBase->FirstScreen; s; s = s->NextScreen)
        for (w = s->FirstWindow; w && n < MAXW; w = w->NextWindow) {
            if (w->Flags & (WFLG_BACKDROP | WFLG_BORDERLESS)) continue;
            c[n].w = w; c[n].x = w->LeftEdge; c[n].y = w->TopEdge; c[n].wd = w->Width; c[n].ht = w->Height; c[n].fl = w->Flags;
            c[n].minw = w->MinWidth; c[n].minh = w->MinHeight; c[n].maxw = w->MaxWidth; c[n].maxh = w->MaxHeight; c[n].s = s; n++;
        }
    UnlockIBase(lock);
    for (i = 0; i < n; i++) {
        Rec *r = NULL; BOOL z = (c[i].fl & WFLG_ZOOMED) != 0;
        for (j = 0; j < *ntab; j++) if (tab[j].w == c[i].w) { r = &tab[j]; break; }
        if (!r) {                                                   /* new window: remember its state, never act on first sight */
            if (*ntab >= MAXW) continue;
            r = &tab[(*ntab)++]; memset(r, 0, sizeof *r); r->w = c[i].w; r->zoomed = z; continue;
        }
        if (z && !r->zoomed) {                                      /* just zoomed: fit it to the work area */
            LONG ax, ay, aw, ah;
            WorkArea(c[i].s, &ax, &ay, &aw, &ah);
            if (!r->ours) { r->sx = c[i].x; r->sy = c[i].y; r->sw = c[i].wd; r->sh = c[i].ht; }
            /* a size gadget window may refuse sizes past its own limits: respect MinWidth/MinHeight */
            if (aw < c[i].minw) aw = c[i].minw;
            if (ah < c[i].minh) ah = c[i].minh;
            r->tx = ax; r->ty = ay; r->tw = aw; r->th = ah; r->ours = TRUE;
            if (c[i].x != ax || c[i].y != ay || c[i].wd != aw || c[i].ht != ah) ChangeWindowBox(c[i].w, ax, ay, aw, ah);
        } else if (!z && r->zoomed && r->ours) {                    /* zoomed back: if Intuition didn't restore it, we do */
            if (c[i].x == r->tx && c[i].y == r->ty && c[i].wd == r->tw && c[i].ht == r->th)
                ChangeWindowBox(c[i].w, r->sx, r->sy, r->sw, r->sh);
            r->ours = FALSE;
        }
        r->zoomed = z;
    }
    for (j = 0; j < *ntab; ) {                                      /* forget closed windows */
        BOOL here = FALSE;
        for (i = 0; i < n; i++) if (c[i].w == tab[j].w) { here = TRUE; break; }
        if (!here) tab[j] = tab[--(*ntab)]; else j++;
    }
}

int main(int argc, char **argv)
{
    static Rec tab[MAXW]; LONG ntab = 0; struct MsgPort *port; BOOL quit = FALSE;
    if (argc >= 2 && !strcasecmp(argv[1], "QUIT")) quit = TRUE;
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((CONST_STRPTR)"intuition.library", 39);
    if (!IntuitionBase) return RETURN_FAIL;
    Forbid(); port = FindPort((STRPTR)PORTNAME);
    if (port) { if (quit && port->mp_SigTask) Signal(port->mp_SigTask, SIGBREAKF_CTRL_C); Permit(); CloseLibrary((struct Library *)IntuitionBase); return quit ? RETURN_OK : RETURN_WARN; }
    Permit();
    if (quit) { CloseLibrary((struct Library *)IntuitionBase); return RETURN_OK; }
    port = CreateMsgPort();
    if (port) { port->mp_Node.ln_Name = (char *)PORTNAME; AddPort(port); }
    for (;;) {
        if (SetSignal(0, 0) & SIGBREAKF_CTRL_C) break;
        Delay(2);                                                    /* ~40 ms */
        if (Off()) { ntab = 0; continue; }
        Poll(tab, &ntab);
    }
    if (port) { RemPort(port); DeleteMsgPort(port); }
    CloseLibrary((struct Library *)IntuitionBase);
    return RETURN_OK;
}

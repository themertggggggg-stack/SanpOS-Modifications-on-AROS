/* boot.c - the SanpOS start-up sequence.  The moment AROS reaches the desktop:
 *   1. a black cover fades to the bare wallpaper (nothing else is visible: no icons, no bars, no widgets)
 *   2. the top bar and the dock animate in
 *   3. the desktop icons fade in
 *   4. the widgets fade in
 * The cover is a borderless window; the bars are opened above it.  boot_stage tells every part of the program when it may show itself.
 * If the program is started later (Wanderer is already up) none of this happens.  Skipped with ENV:SanpOS/NoBoot or NoFade.
 * Debug: Echo "" >ENV:SanpOS/BootDebug  writes RAM:SanpBoot.log. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <intuition/intuitionbase.h>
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
#include <stdio.h>
#include "wbmod.h"

volatile int  boot_stage = BOOT_DONE;          /* BOOT_DONE until Boot_Begin decides this is a real boot */
volatile BOOL boot_top_up = FALSE, boot_dock_up = FALSE;
volatile BOOL boot_top_rdy = FALSE, boot_dock_rdy = FALSE;
static struct Screen *cscr = NULL;  /* unused */            /* the cover is its own black screen in front of Workbench, so Wanderer and the bars draw normally behind it */

static struct Window *cover = NULL;
static struct Screen *scr = NULL;
static LONG sw, sh;
static UBYTE *wall = NULL;                       /* bare wallpaper sw*sh*3 */
static BOOL dbg = FALSE;

static ULONG Ms(void) { ULONG s, m; CurrentTime(&s, &m); return (s % 1000000UL) * 1000UL + m / 1000UL; }
static BOOL Exists(const char *p) { BPTR l = Lock((CONST_STRPTR)p, ACCESS_READ); if (l) { UnLock(l); return TRUE; } return FALSE; }
static void Log(const char *fmt, long a, long b)
{
    BPTR f; char buf[160];
    if (!dbg) return;
    f = Open((CONST_STRPTR)"RAM:SanpBoot.log", MODE_READWRITE);
    if (!f) return;
    Seek(f, 0, OFFSET_END);
    snprintf(buf, sizeof buf, fmt, a, b); FPuts(f, (CONST_STRPTR)buf); FPuts(f, (CONST_STRPTR)"\n");
    Close(f);
}

void Boot_Wait(int stage)
{
    ULONG t0 = Ms();
    while (boot_stage < stage && !wb_quit) {
        Delay(2);
        if (Ms() - t0 > 45000UL) break;           /* never hang the desktop if the sequence stalls */
    }
}

/* both bars call this right before they open: whoever is ready first waits for the other, so they animate in together */
void Boot_Sync(BOOL top)
{
    ULONG t0 = Ms();
    if (boot_stage == BOOT_DONE) return;
    if (top) boot_top_rdy = TRUE; else boot_dock_rdy = TRUE;
    while (!(boot_top_rdy && boot_dock_rdy) && !wb_quit && Ms() - t0 < 4000UL) Delay(1);
}

static struct Window *FindDesktop(void)
{
    struct Window *w; struct Window *r = NULL; ULONG lock = LockIBase(0);
    for (w = scr->FirstWindow; w; w = w->NextWindow)
        if (w != cover && (w->Flags & WFLG_BACKDROP)) { r = w; break; }
    UnlockIBase(lock);
    return r;
}

static void Put(const UBYTE *buf) { WritePixelArray((APTR)buf, 0, 0, sw * 3, cover->RPort, 0, 0, sw, sh, RECTFMT_RGB); }

static void CloseCover(void)
{
    if (cover) { CloseWindow(cover); cover = NULL; }
    if (scr) { UnlockPubScreen(NULL, scr); scr = NULL; }
    if (wall) { FreeVec(wall); wall = NULL; }
}

static void Fade(const UBYTE *a, const UBYTE *b, UBYTE *dst, ULONG ms)      /* a -> b ; a == NULL means black */
{
    ULONG t0 = Ms(), el; LONG n = sw * sh * 3, k;
    for (;;) {
        ULONG f;
        el = Ms() - t0;
        if (el >= ms || wb_quit) break;
        f = el * 256 / ms;
        if (a) for (k = 0; k < n; k++) dst[k] = (UBYTE)(a[k] + (((int)b[k] - (int)a[k]) * (int)f >> 8));
        else   for (k = 0; k < n; k++) dst[k] = (UBYTE)((b[k] * f) >> 8);
        Put(dst);
        WaitTOF();
    }
    Put(b);
}

static void BootTask(void)
{
    UBYTE *dst = NULL, *icons = NULL; ULONG t0; struct Window *dw; LONG n = sw * sh * 3;
    dst = AllocVec(n, MEMF_ANY);
    if (!dst) goto end;

    /* 1. black -> bare wallpaper */
    Fade(NULL, wall, dst, 700);

    /* wait until Wanderer's desktop window is up (and has had time to draw its icons) */
    t0 = Ms();
    for (;;) {
        if (wb_quit) goto end;
        if ((dw = FindDesktop())) { Log("desktop window after %ld ms", (long)(Ms() - t0), 0); break; }
        if (Ms() - t0 > 25000UL) { Log("no desktop window after 25 s", 0, 0); break; }
        Delay(5);
    }

    Delay(60);                                    /* let Wanderer finish drawing its icons */

    /* 2. the icons: take Wanderer's picture from its own window, then cross-fade wallpaper -> desktop */
    dw = FindDesktop();
    icons = AllocVec(n, MEMF_ANY);
    if (icons && dw) {
        LONG diff = 0, k, step;
        memcpy(icons, wall, n);
        ReadPixelArray(icons, dw->LeftEdge, dw->TopEdge, sw * 3, dw->RPort, 0, 0,
                       dw->Width < sw - dw->LeftEdge ? dw->Width : sw - dw->LeftEdge,
                       dw->Height < sh - dw->TopEdge ? dw->Height : sh - dw->TopEdge, RECTFMT_RGB);
        step = n / 4096 ? n / 4096 : 1;
        for (k = 0; k < n; k += step) if (icons[k] != wall[k]) diff++;
        Log("icon picture: %ld of 4096 samples differ from the wallpaper", diff, 0);
        if (diff > 2) {
            Fade(wall, icons, dst, 700);
        } else Log("icon picture not usable - icons just appear", 0, 0);
    }
    CloseCover();
    Delay(10);

    /* 3. the bars - opened only after the cover is gone, so they capture the real wallpaper + icons and not the cover */
    boot_stage = BOOT_BARS;
    t0 = Ms();
    while ((!boot_top_up || !boot_dock_up) && Ms() - t0 < 6000UL && !wb_quit) Delay(3);
    Log("bars up top=%ld dock=%ld", (long)boot_top_up, (long)boot_dock_up);
    Delay(30);

    /* 4. the widgets */
    boot_stage = BOOT_WIDGETS;
end:
    if (dst) FreeVec(dst);
    if (icons) FreeVec(icons);
    CloseCover();
    boot_stage = BOOT_DONE;
}

static void BootBegin2(void)
{
    struct Screen *s; BOOL boot;
    if (Exists("ENV:SanpOS/NoBoot")) { boot_stage = BOOT_DONE; return; }
    dbg = Exists("ENV:SanpOS/BootDebug");
    if (Exists("ENV:SanpOS/NoFade")) { boot_stage = BOOT_DONE; return; }
    s = LockPubScreen(NULL);
    if (!s) { Log("no public screen yet", 0, 0); boot_stage = BOOT_DONE; return; }
    scr = s; sw = s->Width; sh = s->Height;
    { struct Window *w; ULONG lock = LockIBase(0); boot = TRUE;
      for (w = s->FirstWindow; w; w = w->NextWindow) if (w->Flags & WFLG_BACKDROP) { boot = FALSE; break; }
      UnlockIBase(lock); }
    if (!boot) {                                   /* Wanderer is already up: started by hand or by WBStartup */
        UnlockPubScreen(NULL, s); scr = NULL;
        boot_stage = BOOT_DONE; Fade_In(); return;
    }
    wall = AllocVec(sw * sh * 3, MEMF_CLEAR);
    if (!wall) { UnlockPubScreen(NULL, s); scr = NULL; boot_stage = BOOT_DONE; return; }
    if (!Wall_Read(wall, s, 0, 0, sw, sh)) { memset(wall, 0, sw * sh * 3); Log("wallpaper not readable - black cover, desktop is revealed later", 0, 0); }
    cover = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 0, WA_Width, sw, WA_Height, sh,
                           WA_Borderless, TRUE, WA_Activate, FALSE, WA_RMBTrap, TRUE, WA_CustomScreen, (IPTR)s,
                           WA_BackFill, LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH, TAG_DONE);
    if (!cover) { Log("no cover window", 0, 0); FreeVec(wall); wall = NULL; UnlockPubScreen(NULL, s); scr = NULL; boot_stage = BOOT_DONE; return; }
    {   UBYTE *blk = AllocVec(sw * sh * 3, MEMF_CLEAR);                    /* black right now */
        if (blk) { WindowToFront(cover); Put(blk); FreeVec(blk); } }
    boot_stage = 0;
    if (!CreateNewProcTags(NP_Entry, (IPTR)BootTask, NP_Name, (IPTR)"SanpOS Boot", NP_StackSize, 65536, NP_Cli, FALSE, NP_Priority, 4, TAG_DONE)) {
        CloseCover(); boot_stage = BOOT_DONE;
    }
}

/* Wanderer is started right after User-Startup.  User-Startup waits for this flag, so Wanderer (and its icons) can never show before the black cover is up. */
void Boot_Begin(void)
{
    BPTR f;
    BootBegin2();
    f = Open((CONST_STRPTR)"T:SanpCover", MODE_NEWFILE);
    if (f) Close(f);
}

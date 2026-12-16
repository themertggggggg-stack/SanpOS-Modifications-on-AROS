/*
 * SanpOSWBmodifier - the one program for the SanpOS desktop extras.
 *   - the glass Top Bar (clock, tray icons, SanpOS button + slide-in menu)      topbar.c / panel.c / tray.c
 *   - the Launcher dock (BoingIconBar based)                                    launcher.c
 *   - every setting window: Bar settings, Launcher settings                     app_cfg.c / launcherprefs.c
 *   - native apps: Network, Bluetooth, Battery, Calendar                        app_*.c
 * Put it in WBStartup (or Run >NIL: SanpOSWBmodifier).  Right-click the bar for its menu.
 *
 * Arguments / tool types (all optional):
 *   SPACE STATIC ALIGN AUTOREMAP NAMES SYSFONT LABELFONT FONTSIZE CORNER BLUR TINT SHADOW GLASS GAP DELAY   (Launcher)
 *   NOTOPBAR  NOLAUNCHER  NOSIDE  CONFIG (open the bar settings window at start)
 */
#include <exec/types.h>
#include <exec/ports.h>
#include <exec/memory.h>
#include <workbench/workbench.h>
#include <dos/dos.h>
#include <dos/rdargs.h>
#include <workbench/startup.h>
#include <workbench/icon.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wbmod.h"

const char version[] = "$VER: SanpOSWBmodifier 1.0 (29.10.2026)";

#define TEMPLATE "SPACE/N/K,STATIC/N/K,ALIGN/K,AUTOREMAP/S,NAMES/S,SYSFONT/K,LABELFONT/K,FONTSIZE/N/K,CORNER/N/K,BLUR/N/K,TINT/N/K,SHADOW/N/K,GLASS/N/K,GAP/N/K,DELAY/N/K,NOTOPBAR/S,NOLAUNCHER/S,CONFIG/S,NOSIDE/S,NOQUICK/S"
enum { A_SPACE, A_STATIC, A_ALIGN, A_AUTOREMAP, A_NAMES, A_SYSFONT, A_LABELFONT, A_FONTSIZE, A_CORNER, A_BLUR, A_TINT, A_SHADOW, A_GLASS, A_GAP, A_DELAY, A_NOTOP, A_NOLAUNCH, A_CONFIG, A_NOSIDE, A_NOQUICK, A_N };

static struct LInit li;
static BOOL noTop = FALSE, noLaunch = FALSE, openCfg = FALSE, noSide = FALSE, noQuick = FALSE;

static char *Dup(const char *s) { char *d = AllocVec(strlen(s) + 1, MEMF_CLEAR); if (d) strcpy(d, s); return d; }

static void FromArgs(IPTR *a)
{
    if (a[A_SPACE])    li.space    = *(LONG *)a[A_SPACE];
    if (a[A_STATIC])   li.stat     = *(LONG *)a[A_STATIC];
    if (a[A_ALIGN])    li.align    = Dup((char *)a[A_ALIGN]);
    li.autoremap = a[A_AUTOREMAP] != 0; li.names = a[A_NAMES] != 0;
    if (a[A_SYSFONT])  li.sysfont  = Dup((char *)a[A_SYSFONT]);
    if (a[A_LABELFONT]) li.labelfont = Dup((char *)a[A_LABELFONT]);
    if (a[A_FONTSIZE]) li.fontsize = *(LONG *)a[A_FONTSIZE];
    if (a[A_CORNER])   li.corner   = *(LONG *)a[A_CORNER];
    if (a[A_BLUR])     li.blur     = *(LONG *)a[A_BLUR];
    if (a[A_TINT])     li.tint     = *(LONG *)a[A_TINT];
    if (a[A_SHADOW])   li.shadow   = *(LONG *)a[A_SHADOW];
    if (a[A_GLASS])    li.glass    = *(LONG *)a[A_GLASS];
    if (a[A_GAP])      li.gap      = *(LONG *)a[A_GAP];
    if (a[A_DELAY])    li.delay    = *(LONG *)a[A_DELAY];
    noTop = a[A_NOTOP] != 0; noLaunch = a[A_NOLAUNCH] != 0; openCfg = a[A_CONFIG] != 0; noSide = a[A_NOSIDE] != 0; noQuick = a[A_NOQUICK] != 0;
}

static void FromToolTypes(struct WBStartup *wbs)
{
    struct DiskObject *dob;
    BPTR old;
    char *s;
    if (!wbs || wbs->sm_NumArgs < 1 || !wbs->sm_ArgList[0].wa_Lock) return;
    old = CurrentDir(wbs->sm_ArgList[0].wa_Lock);
    dob = GetDiskObjectNew((STRPTR)wbs->sm_ArgList[0].wa_Name);
    CurrentDir(old);
    if (!dob) return;
#define TT(n) (s = (char *)FindToolType(dob->do_ToolTypes, (STRPTR)n))
    if (TT("SPACE")) li.space = atoi(s);
    if (TT("STATIC")) li.stat = atoi(s);
    if (TT("ALIGN")) li.align = Dup(s);
    if (TT("AUTOREMAP")) li.autoremap = TRUE;
    if (TT("NAMES")) li.names = TRUE;
    if (TT("SYSFONT")) li.sysfont = Dup(s);
    if (TT("LABELFONT")) li.labelfont = Dup(s);
    if (TT("FONTSIZE")) li.fontsize = atoi(s);
    if (TT("CORNER")) li.corner = atoi(s);
    if (TT("BLUR")) li.blur = atoi(s);
    if (TT("TINT")) li.tint = atoi(s);
    if (TT("SHADOW")) li.shadow = atoi(s);
    if (TT("GLASS")) li.glass = atoi(s);
    if (TT("GAP")) li.gap = atoi(s);
    if (TT("DELAY")) li.delay = atoi(s);
    if (TT("NOTOPBAR")) noTop = TRUE;
    if (TT("NOLAUNCHER")) noLaunch = TRUE;
    if (TT("CONFIG")) openCfg = TRUE;
    if (TT("NOSIDE")) noSide = TRUE;
    if (TT("NOQUICK")) noQuick = TRUE;
#undef TT
    FreeDiskObject(dob);
}

int main(int argc, char **argv)
{
    struct RDArgs *rda = NULL;
    struct MsgPort *port;
    IPTR a[A_N];
    int rc = RETURN_OK;

    memset(&li, 0xFF, sizeof(li)); li.autoremap = li.names = FALSE; li.align = li.sysfont = li.labelfont = NULL;
    memset(a, 0, sizeof(a));
    if (argc) { rda = ReadArgs(TEMPLATE, a, NULL); if (!rda) { PrintFault(IoErr(), (STRPTR)"SanpOSWBmodifier"); return RETURN_ERROR; } FromArgs(a); }
    else FromToolTypes((struct WBStartup *)argv);

    Forbid();
    port = FindPort((STRPTR)"SANPOSWB");
    if (!port) { port = CreateMsgPort(); if (port) { port->mp_Node.ln_Name = (char *)"SANPOSWB"; AddPort(port); } }
    else port = NULL, rc = RETURN_WARN;                 /* somebody else owns the port: already running */
    Permit();
    if (rc != RETURN_OK) { puts("SanpOSWBmodifier is already running."); if (rda) FreeArgs(rda); return rc; }

    SetTaskPri(FindTask(NULL), 5);                      /* the bars stay smooth while programs load or run */
    Boot_Begin();                                       /* black cover -> wallpaper, then bars, icons, widgets (boot.c) */
    Theme_Start();
    Fx_Start();                                         /* window open / close animation (replaces WBStartup/WinAnim) */
    if (noTop) boot_top_up = boot_top_rdy = TRUE;
    if (noLaunch) boot_dock_up = boot_dock_rdy = TRUE;
    Batt_Init();
    if (!noLaunch) App_StartLauncher(&li);
    if (!noQuick) App_Open(APP_QHOT);                  /* Ctrl+Space: Quick Search */
    App_Open(APP_WATCH);                                /* freeze watchdog: logs stalls, resets a dead machine */
    App_Open(APP_WIDGETS);                              /* the Workbench widgets (only if some are switched on) */
    if (!noSide) App_Open(APP_SIDE);                    /* the optional right-edge launcher: sleeps until it is switched on */
    if (openCfg) App_Open(APP_CFG);

    if (!noTop) topbar_main();                          /* runs until Quit / Ctrl-C */
    else for (;;) { ULONG s = Wait(SIGBREAKF_CTRL_C); if ((s & SIGBREAKF_CTRL_C) || wb_quit) break; }

    Fx_Stop();
    App_StopAll(5);
    if (port) { RemPort(port); DeleteMsgPort(port); }
    if (rda) FreeArgs(rda);
    return rc;
}

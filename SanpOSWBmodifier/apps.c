/* Starts the modules of SanpOSWBmodifier as separate processes of this one executable. */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include "wbmod.h"

volatile BOOL wb_quit = FALSE, wb_reload = FALSE;

#define NSLOT (APP__COUNT)           /* slot 0 is the launcher */
static volatile BOOL running[NSLOT];
static struct Task * volatile taskOf[NSLOT];
static struct LInit *linit;

static int launcher_slot_main(void) { return launcher_main(-1, (char **)linit); }

static int (*const mainOf[NSLOT])(void) = { launcher_slot_main, net_main, bt_main, batt_main, cal_main, cfg_main, launcherprefs_main, sidebar_main, sideprefs_main, quick_main, quick_hot_main, widgets_main, watchdog_main };
static const char *const nameOf[NSLOT] = { "SanpOS Launcher", "SanpOS Network", "SanpOS Bluetooth", "SanpOS Battery", "SanpOS Calendar", "SanpOS Bar Settings", "SanpOS Launcher Settings", "SanpOS Side Launcher", "SanpOS Side Launcher Settings", "SanpOS Quick Search", "SanpOS Quick Keys", "SanpOS Widgets", "SanpOS Watchdog" };

static void Run(int k)
{
    taskOf[k] = FindTask(NULL);
    mainOf[k]();
    taskOf[k] = NULL;
    running[k] = FALSE;
}

#define ENTRY(k) static void ent##k(void) { Run(k); }
ENTRY(0) ENTRY(1) ENTRY(2) ENTRY(3) ENTRY(4) ENTRY(5) ENTRY(6) ENTRY(7) ENTRY(8) ENTRY(9) ENTRY(10) ENTRY(11) ENTRY(12)
static void (*const entry[NSLOT])(void) = { ent0, ent1, ent2, ent3, ent4, ent5, ent6, ent7, ent8, ent9, ent10, ent11, ent12 };

static void Start(int k)
{
    struct Process *p;
    if (k < 0 || k >= NSLOT || running[k]) return;
    running[k] = TRUE;
    p = CreateNewProcTags(NP_Entry, (IPTR)entry[k], NP_Name, (IPTR)nameOf[k], NP_StackSize, 262144,
                          NP_Cli, FALSE, NP_Priority, (IPTR)(k == 0 ? 5 : 3), TAG_DONE);
    if (!p) running[k] = FALSE;
}

void App_Open(int which)             { Start(which); }
void App_Signal(int which, ULONG sigs)
{
    if (which < 0 || which >= NSLOT) return;
    if (running[which] && taskOf[which]) Signal(taskOf[which], sigs);
    else Start(which);
}
void App_StartLauncher(struct LInit *li) { linit = li; Start(0); }

void App_StopAll(LONG seconds)
{
    int k; LONG t;
    for (k = 0; k < NSLOT; k++) if (running[k] && taskOf[k]) Signal(taskOf[k], SIGBREAKF_CTRL_C);
    for (t = 0; t < seconds * 10; t++)
    {
        BOOL any = FALSE;
        for (k = 0; k < NSLOT; k++) if (running[k]) any = TRUE;
        if (!any) break;
        Delay(5);
    }
}

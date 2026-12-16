/* themewatch.c - apply a theme change at once, no reboot.
 * The Appearance editor saves the chosen theme in ENV:SYS/theme.var ("THEMES:Name").  Stock AROS only reads it at boot (its own source says
 * "TODO: Signal Decoration to reload the theme").  This watches that file; when it changes it re-points THEME: and IMAGES:, then runs
 * C:Decoration again - the running Decoration takes that as "load the skin from THEME: now" - and then resets the Workbench screen
 * (Intuition builds the window borders when a screen opens).  If programs still have windows open it beeps once and finishes as soon as they are closed.  Off: Echo "" >ENV:SanpOS/NoThemeWatch */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <string.h>
#include <stdio.h>
#include "wbmod.h"

#define TV "ENV:SYS/theme.var"

static BOOL Stamp(struct DateStamp *ds)
{
    struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL); BPTR l; BOOL ok = FALSE;
    if (!fib) return FALSE;
    l = Lock((CONST_STRPTR)TV, ACCESS_READ);
    if (l) { if (Examine(l, fib)) { *ds = fib->fib_Date; ok = TRUE; } UnLock(l); }
    FreeDosObject(DOS_FIB, fib);
    return ok;
}
static void Sh(const char *cmd)
{
    BPTR nil = Open((CONST_STRPTR)"NIL:", MODE_OLDFILE), nil2 = Open((CONST_STRPTR)"NIL:", MODE_NEWFILE);
    SystemTags((CONST_STRPTR)cmd, SYS_Input, (IPTR)nil, SYS_Output, (IPTR)nil2, SYS_Asynch, FALSE, TAG_DONE);
    if (nil) Close(nil);
    if (nil2) Close(nil2);
}
static void Apply(void)
{
    char val[200], cmd[260]; BPTR l;
    if (GetVar((CONST_STRPTR)"SYS/theme.var", (STRPTR)val, sizeof val, GVF_GLOBAL_ONLY) <= 0) return;
    { char *e = val + strlen(val); while (e > val && (e[-1] == '\n' || e[-1] == '\r' || e[-1] == ' ')) *--e = 0; }
    if (!val[0]) return;
    l = Lock((CONST_STRPTR)val, ACCESS_READ);
    if (!l) return;                                  /* the theme drawer is not there: leave everything as it is */
    UnLock(l);
    snprintf(cmd, sizeof cmd, "Assign THEME: \"%s\"", val); Sh(cmd);
    l = Lock((CONST_STRPTR)"THEME:Images", ACCESS_READ);
    if (l) { UnLock(l); Sh("Assign IMAGES: THEME:Images PREPEND"); }
    Sh("C:Decoration");                              /* the running Decoration loads the new skin from THEME: */
    /* Intuition gives every screen its window-border objects when the screen opens, so the new skin only reaches a screen that is opened
       afterwards.  Reset the Workbench screen exactly like a resolution change does.  CloseWorkBench() refuses while a program still has a
       window on it: wait quietly (one beep) and retry until the windows are closed - no requester. */
    {   int tries; BOOL beeped = FALSE;
        for (tries = 0; tries < 120 && !wb_quit; tries++) {
            if (CloseWorkBench()) { OpenWorkBench(); break; }
            if (!beeped) { DisplayBeep(NULL); beeped = TRUE; }
            Delay(100);
        }
    }
}
static void Task(void)
{
    struct DateStamp last, now; BOOL have = Stamp(&last);
    while (!wb_quit) {
        Delay(50);
        if (!Stamp(&now)) continue;
        if (!have) { last = now; have = TRUE; continue; }
        if (CompareDates(&last, &now) != 0) {
            last = now;
            Delay(100);                              /* the editor is still copying the theme's other files */
            if (!wb_quit) Apply();
            Stamp(&last);
        }
    }
}
void Theme_Start(void)
{
    BPTR l = Lock((CONST_STRPTR)"ENV:SanpOS/NoThemeWatch", ACCESS_READ);
    if (l) { UnLock(l); return; }
    CreateNewProcTags(NP_Entry, (IPTR)Task, NP_Name, (IPTR)"SanpOS Theme", NP_StackSize, 32768, NP_Cli, FALSE, TAG_DONE);
}

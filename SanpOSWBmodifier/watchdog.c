/* watchdog.c - SanpOS freeze watchdog.
   A normal task beats once a second. A VBlank interrupt handler (which still runs when a task holds Forbid() or spins) counts the seconds
   since the last beat. Over WD_WARN seconds it remembers which task was running; when the beat comes back it logs the stall
   (ENVARC:SanpOS/Watchdog.log) and tells the user. If the beat never comes back for TIMEOUT seconds the handler resets the machine
   (keyboard-controller reset), unless REBOOT=off.   Config: ENVARC:SanpOS/Watchdog.cfg  ENABLED=on|off  REBOOT=on|off  TIMEOUT=30
   Cannot help if the CPU is locked with interrupts off (nothing can run then). */
#include <exec/types.h>
#include <exec/execbase.h>
#include <exec/interrupts.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <aros/asmcall.h>
#include <hardware/intbits.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "wbmod.h"

#define WD_WARN 8
#define CFG "ENVARC:SanpOS/Watchdog.cfg"
#define LOGF "ENVARC:SanpOS/Watchdog.log"

static volatile ULONG beat, seenBeat, stale, subTick, peak, rebootAt = 30;
static volatile LONG peakFlag, doReboot = 1, fired;
static char culprit[40], peakCulprit[40];
static volatile ULONG tps = 50, rawTicks;     /* interrupt ticks per second, measured by the beating task */

static void HardReset(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __asm__ __volatile__("outb %%al, $0x64" : : "a"((unsigned char)0xFE));      /* keyboard controller: pulse the CPU reset line */
#endif
}

AROS_INTH1(WdInt, APTR, data)
{
    AROS_INTFUNC_INIT
    struct Task *t;
    (void)data;
    rawTicks++;
    if (++subTick >= tps)
    {
        subTick = 0;
        if (beat != seenBeat)
        {
            seenBeat = beat;
            if (stale >= WD_WARN) { peak = stale; memcpy(peakCulprit, culprit, sizeof peakCulprit); peakFlag = 1; }
            stale = 0;
        }
        else stale++;
        if (stale >= WD_WARN)
        {
            t = FindTask(NULL);
            if (t && t->tc_Node.ln_Name)
            {
                const char *n = t->tc_Node.ln_Name; int i;
                for (i = 0; i < (int)sizeof culprit - 1 && n[i]; i++) culprit[i] = n[i];
                culprit[i] = 0;
            }
        }
        if (stale >= rebootAt && doReboot && !fired) { fired = 1; HardReset(); }
    }
    return 0;
    AROS_INTFUNC_EXIT
}

static void LoadCfg(BOOL *enabled)
{
    BPTR f = Open((CONST_STRPTR)CFG, MODE_OLDFILE); char ln[80];
    *enabled = TRUE; doReboot = 1; rebootAt = 30;
    if (!f) return;
    while (FGets(f, (STRPTR)ln, sizeof ln))
    {
        if (!strncmp(ln, "ENABLED=off", 11)) *enabled = FALSE;
        else if (!strncmp(ln, "REBOOT=off", 10)) doReboot = 0;
        else if (!strncmp(ln, "TIMEOUT=", 8)) { int v = atoi(ln + 8); if (v >= 15 && v <= 600) rebootAt = (ULONG)v; }
    }
    Close(f);
}

static void Log(ULONG secs, const char *who)
{
    BPTR f = Open((CONST_STRPTR)LOGF, MODE_READWRITE);
    char ln[160]; struct DateStamp ds; int n;
    if (!f) return;
    Seek(f, 0, OFFSET_END);
    DateStamp(&ds);
    n = snprintf(ln, sizeof ln, "day %ld %02ld:%02ld  froze for ~%lu s; running when stuck: %s\n", (long)ds.ds_Days, (long)(ds.ds_Minute / 60), (long)(ds.ds_Minute % 60), (unsigned long)secs, who && who[0] ? who : "(unknown)");
    Write(f, ln, n);
    Close(f);
}

int watchdog_main(void)
{
    struct Interrupt irq; BOOL on, added = FALSE; extern volatile BOOL wb_quit;
    LoadCfg(&on);
    if (!on) return RETURN_OK;
    SetTaskPri(FindTask(NULL), 5);
    memset(&irq, 0, sizeof irq);
    irq.is_Node.ln_Type = NT_INTERRUPT; irq.is_Node.ln_Pri = 0; irq.is_Node.ln_Name = (char *)"SanpOS Watchdog";
    irq.is_Data = NULL; irq.is_Code = (VOID_FUNC)WdInt;
    AddIntServer(INTB_VERTB, &irq); added = TRUE;
    for (;;)
    {
        Delay(50);
        if (wb_quit || (SetSignal(0, 0) & SIGBREAKF_CTRL_C)) break;
        beat++;
        {   /* how fast does the VBlank handler tick? the handler's "second" follows it */
            static ULONG last; ULONG d = rawTicks - last; last = rawTicks;
            if (d >= 20 && d <= 250 && !stale) tps = d;
        }
        if (peakFlag)
        {
            char msg[200]; ULONG p = peak; char who[40];
            memcpy(who, peakCulprit, sizeof who); who[39] = 0;
            peakFlag = 0;
            Log(p, who);
            snprintf(msg, sizeof msg, "SanpOS stopped responding for about %lu seconds.\nRunning when it got stuck: %s\nDetails are in ENVARC:SanpOS/Watchdog.log", (unsigned long)p, who[0] ? who : "(unknown)");
            {
                struct EasyStruct es; es.es_StructSize = sizeof es; es.es_Flags = 0; es.es_Title = (UBYTE *)"SanpOS Watchdog"; es.es_TextFormat = (UBYTE *)"%s"; es.es_GadgetFormat = (UBYTE *)"OK";
                EasyRequest(NULL, &es, NULL, (IPTR)msg);
            }
        }
    }
    if (added) RemIntServer(INTB_VERTB, &irq);
    return RETURN_OK;
}

/* network / bluetooth / airplane-mode helpers shared by the tray and the small apps */
#include <exec/types.h>
#include <exec/execbase.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/var.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <string.h>
#include <stdio.h>
#include "wbmod.h"

static BOOL LibLoaded(const char *name)
{
    BOOL f;
    Forbid();
    f = (FindName(&SysBase->LibList, (STRPTR)name) != NULL);
    Permit();
    return f;
}

BOOL Net_Running(void)     { return LibLoaded("bsdsocket.library"); }
BOOL BT_StackLoaded(void)  { return LibLoaded("bluetooth.library"); }

static BOOL Exists(const char *p)
{
    BPTR l = Lock((STRPTR)p, ACCESS_READ);
    if (!l) return FALSE;
    UnLock(l);
    return TRUE;
}

static BOOL FindCfg(char *out, int max)
{
    static const char *cand[] = { "SYS:Extras/Networking/AROSTCP", "SYS:Network", "SYS:Extras/Network/AROSTCP", "SYS:Extras/AROSTCP", "SYS:AROSTCP", NULL };
    char v[256], t[300]; int i;
    if (GetVar((CONST_STRPTR)"AROSTCP/Config", (STRPTR)v, sizeof v, 0) > 0)
    {
        size_t l = strlen(v);
        if (l > 3 && !strcasecmp(v + l - 3, "/db")) v[l - 3] = 0;
        snprintf(t, sizeof t, "%s/S/StartNet", v);
        if (Exists(t)) { strncpy(out, v, max - 1); out[max - 1] = 0; return TRUE; }
    }
    for (i = 0; cand[i]; i++)
    {
        snprintf(t, sizeof t, "%s/S/StartNet", cand[i]);
        if (Exists(t)) { strncpy(out, cand[i], max - 1); out[max - 1] = 0; return TRUE; }
    }
    return FALSE;
}

void Net_Stop(void)  { SystemTags("StopNet >NIL: 2>NIL:", TAG_DONE); }

void Net_Start(void)
{
    char base[256], s[600];
    BPTR f;
    if (!FindCfg(base, sizeof base)) return;
    snprintf(s, sizeof s, "CD \"%s\"\nExecute S/StartNet\n", base);
    f = Open((STRPTR)"T:wb_startnet", MODE_NEWFILE);
    if (!f) return;
    Write(f, s, (LONG)strlen(s)); Close(f);
    SystemTags("Execute T:wb_startnet >NIL: 2>NIL:", TAG_DONE);
}

/* ---- airplane mode: state lives in ENV:SanpOS/Airplane (not kept over a reboot) */
BOOL Air_Get(void)
{
    char v[8];
    return GetVar((CONST_STRPTR)"SanpOS/Airplane", (STRPTR)v, sizeof v, GVF_GLOBAL_ONLY) > 0 && v[0] == '1';
}

void Air_Set(BOOL on)
{
    if (on == Air_Get()) return;
    if (on)
    {
        SetVar((CONST_STRPTR)"SanpOS/AirNetWas", (CONST_STRPTR)(Net_Running() ? "1" : "0"), -1, GVF_GLOBAL_ONLY);
        if (Net_Running()) Net_Stop();
        if (BT_StackLoaded()) SystemTags("BTCtrl DISCOVERABLE off CONNECTABLE off STOP >NIL: 2>NIL:", TAG_DONE);
        if (Exists("SYS:S/SanpOS-AirplaneOn")) SystemTags("Execute SYS:S/SanpOS-AirplaneOn >NIL: 2>NIL:", TAG_DONE);
        SetVar((CONST_STRPTR)"SanpOS/Airplane", (CONST_STRPTR)"1", -1, GVF_GLOBAL_ONLY);
    }
    else
    {
        char v[8];
        SetVar((CONST_STRPTR)"SanpOS/Airplane", (CONST_STRPTR)"0", -1, GVF_GLOBAL_ONLY);
        if (GetVar((CONST_STRPTR)"SanpOS/AirNetWas", (STRPTR)v, sizeof v, GVF_GLOBAL_ONLY) > 0 && v[0] == '1') Net_Start();
        if (BT_StackLoaded()) SystemTags("BTCtrl CONNECTABLE on >NIL: 2>NIL:", TAG_DONE);
        if (Exists("SYS:S/SanpOS-AirplaneOff")) SystemTags("Execute SYS:S/SanpOS-AirplaneOff >NIL: 2>NIL:", TAG_DONE);
    }
}

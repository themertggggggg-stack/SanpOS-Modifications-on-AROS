/* Battery information from AROS's own power HIDD (ACPI battery driver).
   Built with -DHAVE_POWER_HIDD when the SDK has the hidd headers; otherwise every call says "no battery". */
#include <exec/types.h>
#include <string.h>
#include "wbmod.h"

#ifdef HAVE_POWER_HIDD
#include <aros/asmcall.h>
#include <utility/hooks.h>
#include <utility/tagitem.h>
#include <oop/oop.h>
#include <hidd/hidd.h>
#include <hidd/system.h>
#include <hidd/power.h>
#include <hidd/telemetry.h>
#include <proto/exec.h>
#include <proto/oop.h>
#include <proto/utility.h>

OOP_AttrBase   HiddPowerAB, HiddTelemetryAB;
OOP_MethodID   HiddTelemetryBase;
static const struct OOP_ABDescr abd[] = { { IID_Hidd_Power, &HiddPowerAB }, { IID_Hidd_Telemetry, &HiddTelemetryAB }, { NULL, NULL } };
static OOP_Object *batt = NULL;
static BOOL inited = FALSE, have = FALSE;

static BOOL IsPower(OOP_Object *obj)
{
    OOP_Class *cl;
    for (cl = OOP_OCLASS(obj); cl; cl = cl->superclass)
        if (cl->ClassNode.ln_Name && !strcmp(cl->ClassNode.ln_Name, CLID_Hidd_Power)) return TRUE;
    return FALSE;
}

AROS_UFH3S(BOOL, DriverEnum,
    AROS_UFHA(struct Hook *, hook, A0),
    AROS_UFHA(OOP_Object *, obj, A2),
    AROS_UFHA(OOP_Object **, found, A1))
{
    AROS_USERFUNC_INIT
    (void)hook;
    if (!*found && IsPower(obj))
    {
        IPTR type = 0;
        OOP_GetAttr(obj, aHidd_Power_Type, &type);
        if (type == vHW_PowerType_Battery) *found = obj;
    }
    return FALSE;
    AROS_USERFUNC_EXIT
}

BOOL Batt_Init(void)
{
    struct Hook h;
    OOP_Object *root;
    if (inited) return have;
    inited = TRUE;
    if (!OOP_ObtainAttrBases(abd)) return FALSE;
    HiddTelemetryBase = OOP_GetMethodID(IID_Hidd_Telemetry, 0);
    h.h_Entry = (HOOKFUNC)DriverEnum; h.h_Data = NULL;
    root = OOP_NewObject(NULL, CLID_Hidd_System, NULL);
    if (!root) root = OOP_NewObject(NULL, CLID_HW_Root, NULL);
    if (root) HW_EnumDrivers(root, &h, &batt);
    have = (batt != NULL);
    return have;
}

static BOOL Entry(ULONG idx, LONG *value)
{
    CONST_STRPTR id = NULL; ULONG units = 0; LONG mn = 0, mx = 0, val = 0; BOOL ro = TRUE;
    struct TagItem t[] = {
        { tHidd_Telemetry_EntryID, (IPTR)&id }, { tHidd_Telemetry_EntryUnits, (IPTR)&units },
        { tHidd_Telemetry_EntryMin, (IPTR)&mn }, { tHidd_Telemetry_EntryMax, (IPTR)&mx },
        { tHidd_Telemetry_EntryValue, (IPTR)&val }, { tHidd_Telemetry_EntryReadOnly, (IPTR)&ro }, { TAG_DONE, 0 } };
    if (!HIDD_Telemetry_GetEntryAttribs(batt, idx, t)) return FALSE;
    *value = val;
    return TRUE;
}

BOOL Batt_Read(struct BattInfo *b)
{
    IPTR state = 0, count = 0;
    LONG pct = 0, cap = 0, full = 0, rate = 0;
    if (!Batt_Init()) return FALSE;
    OOP_GetAttr(batt, aHidd_Power_State, &state);
    if (state == vHW_PowerState_NotPresent) return FALSE;
    OOP_GetAttr(batt, aHidd_Telemetry_EntryCount, &count);
    if (count < 1 || !Entry(0, &pct)) return FALSE;
    if (count > 3) { Entry(1, &cap); Entry(2, &full); Entry(3, &rate); }
    b->present = TRUE; b->pct = pct < 0 ? 0 : (pct > 100 ? 100 : pct);
    b->charging = (state == vHW_PowerState_Charging);
    b->discharging = (state == vHW_PowerState_Discharging);
    b->rate = rate; b->minutes = -1;
    if (rate > 0 && b->discharging && cap > 0) b->minutes = (cap * 60) / rate;
    else if (rate > 0 && b->charging && full > cap) b->minutes = ((full - cap) * 60) / rate;
    return TRUE;
}
#else
BOOL Batt_Init(void) { return FALSE; }
BOOL Batt_Read(struct BattInfo *b) { (void)b; return FALSE; }
#endif

/* SanpOS Top Bar Settings - edits ENV:SanpOS/TopBar.cfg (Apply) and ENVARC (Save). */
#include <exec/types.h>
#include <dos/dos.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/alib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include "wbmod.h"

#define CFG_ENV    "ENV:SanpOS/TopBar.cfg"
#define CFG_ENVARC "ENVARC:SanpOS/TopBar.cfg"
enum { ID_APPLY = 100, ID_SAVE, ID_DEFAULTS };

static LONG sBlur = 22, sTint = 10, sCorner = 14, sHeight = 0, sAnim = 2, sSpeed = 3;
static LONG sClock = 1, sHour24 = 0, sLight = 0, sMenu = 1, sColor = 0, sNoBlur = 0;
static ULONG sColorHex = 0xFFFFFF;
static LONG sTNet = 1, sTBt = 1, sTAir = 1, sTBat = 1;

#include "palette.h"
#define ColorNames PalNames
#define ColorHex   PalHex
static const char *AnimNames[]  = { "None", "Slide down", "Slide down + bounce", "Fade in", "Wipe from left", NULL };
static const char *ClockNames[] = { "Off", "Time", "Date and time", NULL };
static const char *YesNo[]      = { "No", "Yes", NULL };
static const char *TextNames[]  = { "Auto", "Dark text", "Light text", NULL };

static Object *app, *win, *status, *strHex;
static Object *slBlur, *slTint, *slCorner, *slHeight, *slSpeed;
static Object *cyAnim, *cyClock, *cy24, *cyText, *cyMenu, *cyColor, *cyNoBlur;
static Object *cyTNet, *cyTBt, *cyTAir, *cyTBat;
static Object *bApply, *bSave, *bDefaults, *bClose;

static LONG Clamp(LONG v, LONG lo, LONG hi) { return v < lo ? lo : (v > hi ? hi : v); }

static void Defaults(void)
{
    sBlur = 22; sTint = 10; sCorner = 14; sHeight = 0; sAnim = 2; sSpeed = 3;
    sClock = 1; sHour24 = 0; sLight = 0; sMenu = 1; sColor = 0; sColorHex = 0xFFFFFF; sNoBlur = 0;
    sTNet = sTBt = sTAir = sTBat = 1;
}

static void Load(void)
{
    BPTR f = Open(CFG_ENV, MODE_OLDFILE);
    char line[96];
    if (!f) f = Open(CFG_ENVARC, MODE_OLDFILE);
    if (!f) return;
    while (FGets(f, line, sizeof(line)))
    {
        char *v = strchr(line, '=');
        LONG n; int i;
        if (!v) continue;
        *v++ = 0; n = atoi(v);
        if      (!strcmp(line, "BLUR"))   sBlur = Clamp(n, 15, 60);
        else if (!strcmp(line, "TINT"))   sTint = Clamp(n, 0, 100);
        else if (!strcmp(line, "CORNER")) sCorner = Clamp(n, 0, 30);
        else if (!strcmp(line, "HEIGHT")) sHeight = Clamp(n, 0, 80);
        else if (!strcmp(line, "ANIM"))   sAnim = Clamp(n, 0, 4);
        else if (!strcmp(line, "SPEED"))  sSpeed = Clamp(n, 1, 5);
        else if (!strcmp(line, "CLOCK"))  sClock = Clamp(n, 0, 2);
        else if (!strcmp(line, "HOUR24")) sHour24 = n != 0;
        else if (!strcmp(line, "LIGHT"))  sLight = Clamp(n, 0, 2);
        else if (!strcmp(line, "MENU"))   sMenu = n != 0;
        else if (!strcmp(line, "NOBLUR")) sNoBlur = n != 0;
        else if (!strcmp(line, "TRAYNET")) sTNet = n != 0;
        else if (!strcmp(line, "TRAYBT"))  sTBt  = n != 0;
        else if (!strcmp(line, "TRAYAIR")) sTAir = n != 0;
        else if (!strcmp(line, "TRAYBAT")) sTBat = n != 0;
        else if (!strcmp(line, "COLOR"))
        {
            sColorHex = (ULONG)strtoul(v, NULL, 16); sColor = PAL_N;
            for (i = 0; i < PAL_N; i++) if (ColorHex[i] == sColorHex) sColor = i;
        }
    }
    Close(f);
}

static void ReadGui(void)
{
    sBlur = XGET(slBlur, MUIA_Numeric_Value);   sTint = XGET(slTint, MUIA_Numeric_Value);
    sCorner = XGET(slCorner, MUIA_Numeric_Value); sHeight = XGET(slHeight, MUIA_Numeric_Value);
    sSpeed = XGET(slSpeed, MUIA_Numeric_Value);
    sAnim = XGET(cyAnim, MUIA_Cycle_Active);    sClock = XGET(cyClock, MUIA_Cycle_Active);
    sHour24 = XGET(cy24, MUIA_Cycle_Active);    sLight = XGET(cyText, MUIA_Cycle_Active);
    sMenu = XGET(cyMenu, MUIA_Cycle_Active);
    sNoBlur = XGET(cyNoBlur, MUIA_Cycle_Active);
    sColorHex = PalRead(&sColor, sColorHex, cyColor, strHex);
    PalSet(strHex, sColorHex);
    sTNet = XGET(cyTNet, MUIA_Cycle_Active); sTBt = XGET(cyTBt, MUIA_Cycle_Active);
    sTAir = XGET(cyTAir, MUIA_Cycle_Active); sTBat = XGET(cyTBat, MUIA_Cycle_Active);
}

static void SetGui(void)
{
    set(slBlur, MUIA_Numeric_Value, sBlur); set(slTint, MUIA_Numeric_Value, sTint);
    set(slCorner, MUIA_Numeric_Value, sCorner); set(slHeight, MUIA_Numeric_Value, sHeight);
    set(slSpeed, MUIA_Numeric_Value, sSpeed);
    set(cyAnim, MUIA_Cycle_Active, sAnim); set(cyClock, MUIA_Cycle_Active, sClock);
    set(cy24, MUIA_Cycle_Active, sHour24); set(cyText, MUIA_Cycle_Active, sLight);
    set(cyMenu, MUIA_Cycle_Active, sMenu); set(cyColor, MUIA_Cycle_Active, sColor); PalSet(strHex, sColorHex);
    set(cyNoBlur, MUIA_Cycle_Active, sNoBlur);
    set(cyTNet, MUIA_Cycle_Active, sTNet); set(cyTBt, MUIA_Cycle_Active, sTBt);
    set(cyTAir, MUIA_Cycle_Active, sTAir); set(cyTBat, MUIA_Cycle_Active, sTBat);
}

static void EnsureDir(const char *d)
{
    BPTR l = Lock((STRPTR)d, SHARED_LOCK);
    if (l) UnLock(l); else { l = CreateDir((STRPTR)d); if (l) UnLock(l); }
}

static void WriteCfg(const char *name)
{
    BPTR f = Open((STRPTR)name, MODE_NEWFILE);
    char b[160];
    if (!f) return;
    snprintf(b, sizeof(b), "BLUR=%ld\nTINT=%ld\nCORNER=%ld\nHEIGHT=%ld\nANIM=%ld\nSPEED=%ld\n", (long)sBlur, (long)sTint, (long)sCorner, (long)sHeight, (long)sAnim, (long)sSpeed);
    FPuts(f, b);
    snprintf(b, sizeof(b), "CLOCK=%ld\nHOUR24=%ld\nLIGHT=%ld\nMENU=%ld\nCOLOR=%06lX\nNOBLUR=%ld\n", (long)sClock, (long)sHour24, (long)sLight, (long)sMenu, (unsigned long)sColorHex, (long)sNoBlur);
    FPuts(f, b);
    snprintf(b, sizeof(b), "TRAYNET=%ld\nTRAYBT=%ld\nTRAYAIR=%ld\nTRAYBAT=%ld\n", (long)sTNet, (long)sTBt, (long)sTAir, (long)sTBat);
    FPuts(f, b);
    Close(f);
}

int cfg_main(void)
{
    ULONG sigs = 0; LONG id; BOOL run = TRUE;
    Load();
    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Bar Settings",
        MUIA_Application_Base,  (IPTR)"SANPOSBARSETTINGS",
        MUIA_Application_Version, (IPTR)"$VER: SanpOSTopBarPrefs 1.0 (28.10.2026)",
        MUIA_Application_Description, (IPTR)"Settings for the SanpOS Top Bar",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"SanpOS Bar Settings",
            MUIA_Window_ID, 0x534C5032,
            WindowContents, VGroup,
                Child, ColGroup(2), GroupFrameT("Glass"),
                    Child, Label("No blur (edge lines only)"), Child, cyNoBlur = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sNoBlur, End,
                    Child, Label("Blur"),        Child, slBlur   = SliderObject, MUIA_Numeric_Min, 15, MUIA_Numeric_Max, 60,  MUIA_Numeric_Value, sBlur, End,
                    Child, Label("Tint"),        Child, slTint   = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, MUIA_Numeric_Value, sTint, End,
                    Child, Label("Tint colour"), Child, cyColor  = CycleObject, MUIA_Cycle_Entries, (IPTR)ColorNames, MUIA_Cycle_Active, sColor, End,
                    Child, Label("Pick colour"), Child, strHex = PalPicker(sColorHex),
                    Child, Label("Corner curve"),     Child, slCorner = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 30,  MUIA_Numeric_Value, sCorner, End,
                    Child, Label("Height (0=auto)"), Child, slHeight = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 80, MUIA_Numeric_Value, sHeight, End,
                    Child, Label("Text"),        Child, cyText   = CycleObject, MUIA_Cycle_Entries, (IPTR)TextNames, MUIA_Cycle_Active, sLight, End,
                End,
                Child, ColGroup(2), GroupFrameT("Contents"),
                    Child, Label("Clock"),       Child, cyClock  = CycleObject, MUIA_Cycle_Entries, (IPTR)ClockNames, MUIA_Cycle_Active, sClock, End,
                    Child, Label("24-hour clock"), Child, cy24   = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sHour24, End,
                    Child, Label("Programs button"), Child, cyMenu = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sMenu, End,
                End,
                Child, ColGroup(2), GroupFrameT("Icons on the right"),
                    Child, Label("Network"),        Child, cyTNet = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sTNet, End,
                    Child, Label("Bluetooth"),      Child, cyTBt  = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sTBt, End,
                    Child, Label("Airplane mode"),  Child, cyTAir = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sTAir, End,
                    Child, Label("Battery %"),      Child, cyTBat = CycleObject, MUIA_Cycle_Entries, (IPTR)YesNo, MUIA_Cycle_Active, sTBat, End,
                End,
                Child, ColGroup(2), GroupFrameT("Login animation"),
                    Child, Label("Animation"),   Child, cyAnim   = CycleObject, MUIA_Cycle_Entries, (IPTR)AnimNames, MUIA_Cycle_Active, sAnim, End,
                    Child, Label("Speed"),       Child, slSpeed  = SliderObject, MUIA_Numeric_Min, 1, MUIA_Numeric_Max, 5, MUIA_Numeric_Value, sSpeed, End,
                End,
                Child, status = TextObject, TextFrame, MUIA_Text_Contents, (IPTR)"Apply = try it now (replays the animation).  Save = keep it.", End,
                Child, HGroup,
                    Child, bApply    = SimpleButton("Apply"),
                    Child, bSave     = SimpleButton("Save"),
                    Child, bDefaults = SimpleButton("Defaults"),
                    Child, bClose    = SimpleButton("Close"),
                End,
            End,
        End,
    End;
    if (!app) return RETURN_FAIL;

    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bClose,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bApply,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_APPLY);
    DoMethod(bSave,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SAVE);
    DoMethod(bDefaults, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DEFAULTS);

    set(win, MUIA_Window_Open, TRUE);
    while (run)
    {
        id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
            case (LONG)MUIV_Application_ReturnID_Quit: run = FALSE; break;
            case ID_APPLY:
                ReadGui(); EnsureDir("ENV:SanpOS"); WriteCfg(CFG_ENV);
                set(status, MUIA_Text_Contents, (IPTR)"Applied (not saved yet).");
                break;
            case ID_SAVE:
                ReadGui(); EnsureDir("ENV:SanpOS"); EnsureDir("ENVARC:SanpOS");
                WriteCfg(CFG_ENV); WriteCfg(CFG_ENVARC);
                set(status, MUIA_Text_Contents, (IPTR)"Saved. It will be used at every login.");
                break;
            case ID_DEFAULTS:
                Defaults(); SetGui();
                set(status, MUIA_Text_Contents, (IPTR)"Defaults loaded - press Apply or Save.");
                break;
        }
        if (run && sigs) { sigs = Wait(sigs | SIGBREAKF_CTRL_C); if (sigs & SIGBREAKF_CTRL_C) break; }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    return RETURN_OK;
}

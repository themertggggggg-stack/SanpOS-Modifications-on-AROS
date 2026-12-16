/* SanpOS Battery - native battery window (data from AROS's ACPI battery driver). */
#include <exec/types.h>
#include <dos/dos.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/alib.h>
#include <stdio.h>
#include <string.h>
#include "wbmod.h"

int batt_main(void)
{
    Object *app, *win, *tBig, *tState, *tTime, *tRate, *gauge;
    struct WbTimer tm;
    ULONG sigs = 0, tmSig;
    char big[16], state[64], timeS[64], rate[64];
    BOOL run = TRUE;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Battery",
        MUIA_Application_Base, (IPTR)"SANPOSBATTERY",
        MUIA_Application_Version, (IPTR)"$VER: SanpOS Battery 1.0 (29.10.2026)",
        MUIA_Application_Description, (IPTR)"Battery status",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"Battery",
            MUIA_Window_ID, MAKE_ID('S','B','A','T'),
            WindowContents, VGroup,
                Child, tBig = TextObject, MUIA_Text_PreParse, (IPTR)"\33c\33b", MUIA_Text_Contents, (IPTR)"--", End,
                Child, gauge = GaugeObject, GaugeFrame, MUIA_Gauge_Horiz, TRUE, MUIA_Gauge_Max, 100, MUIA_Gauge_Current, 0, MUIA_Gauge_InfoText, (IPTR)"%ld %%", End,
                Child, tState = TextObject, TextFrame, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
                Child, tTime  = TextObject, TextFrame, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
                Child, tRate  = TextObject, TextFrame, MUIA_Text_PreParse, (IPTR)"\33c", MUIA_Text_Contents, (IPTR)"", End,
            End,
        End,
    End;
    if (!app) return RETURN_FAIL;
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    WbTimer_Open(&tm, 3);
    tmSig = tm.mask;
    set(win, MUIA_Window_Open, TRUE);

    while (run)
    {
        struct BattInfo b;
        if (Batt_Read(&b))
        {
            snprintf(big, sizeof(big), "%ld%%", (long)b.pct);
            snprintf(state, sizeof(state), b.charging ? (b.pct >= 100 ? "Fully charged" : "Charging") : (b.discharging ? "On battery" : "Plugged in"));
            if (b.minutes >= 0) snprintf(timeS, sizeof(timeS), b.charging ? "About %ldh %02ldm until full" : "About %ldh %02ldm remaining", (long)(b.minutes / 60), (long)(b.minutes % 60));
            else snprintf(timeS, sizeof(timeS), "Time estimate not available");
            if (b.rate > 0) snprintf(rate, sizeof(rate), "Current draw: %ld (battery units)", (long)b.rate); else rate[0] = 0;
            set(gauge, MUIA_Gauge_Current, b.pct);
        }
        else
        {
            snprintf(big, sizeof(big), "--");
            snprintf(state, sizeof(state), "No battery found");
            snprintf(timeS, sizeof(timeS), "This computer runs on mains power, or the ACPI battery driver is not available.");
            rate[0] = 0;
            set(gauge, MUIA_Gauge_Current, 0);
        }
        set(tBig, MUIA_Text_Contents, (IPTR)big);
        set(tState, MUIA_Text_Contents, (IPTR)state);
        set(tTime, MUIA_Text_Contents, (IPTR)timeS);
        set(tRate, MUIA_Text_Contents, (IPTR)rate);

        for (;;)                                           /* wait for the next tick, handling the window meanwhile */
        {
            LONG id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
            if (id == (LONG)MUIV_Application_ReturnID_Quit) { run = FALSE; break; }
            sigs = Wait(sigs | tmSig | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) { run = FALSE; break; }
            if (WbTimer_Fired(&tm, 3)) break;
        }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    WbTimer_Close(&tm);
    return RETURN_OK;
}

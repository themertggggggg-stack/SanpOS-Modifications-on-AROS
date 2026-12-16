/* The right-click menu of the bar: the same rounded dark menu as the rest of SanpOS. */
#include "topbar.h"
#include "wbmod.h"
#include "mmenu.h"

int Popup_Run(LONG x, LONG y, int light)
{
    struct MMItem mi[20];
    char air[40], side[48];
    int n = 0;
    (void)light;
    snprintf(side, sizeof(side), "Side launcher: %s", Side_GetEnabled() ? "On" : "Off");
    snprintf(air, sizeof(air), "Airplane mode: %s", Air_Get() ? "On" : "Off");
#define ADD(l, i) do { mi[n].label = (l); mi[n].id = (i); mi[n].flags = 0; n++; } while (0)
#define SEP() do { mi[n].label = ""; mi[n].id = 0; mi[n].flags = MMF_SEP; n++; } while (0)
    ADD("Bar settings...", PM_CFG); ADD("Launcher settings...", PM_LPREFS); SEP();
    ADD("Quick search   (Ctrl+Space)", PM_QUICK); SEP();
    ADD(side, PM_SIDE); ADD("Side launcher settings...", PM_SPREFS); SEP();
    ADD("Network", PM_NET); ADD("Bluetooth", PM_BT); ADD("Battery", PM_BATT); ADD("Calendar", PM_CAL); SEP();
    ADD(air, PM_AIR); SEP();
    ADD("Reload bar", PM_RELOAD);
    return MMenu_Run(scr, x, y, mi, n, NULL, NULL);
}

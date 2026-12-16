/* SanpOS Bluetooth - native window on top of AROS's bluetooth.library tools:
   start the stack, scan, list devices, pair / connect / disconnect / forget, visibility. */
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
#include <ctype.h>
#include "wbmod.h"

enum { ID_REFRESH = 1, ID_START, ID_SCAN, ID_PAIR, ID_CONNECT, ID_DISCONNECT, ID_FORGET, ID_VISIBLE, ID_HIDE, ID_AIR };

static Object *devList, *logList, *tStatus;

static void Log(const char *s) { DoMethod(logList, MUIM_List_InsertSingle, (IPTR)s, MUIV_List_Insert_Bottom); set(logList, MUIA_List_Active, MUIV_List_Active_Bottom); }

static BOOL IsAddr(const char *p)              /* xx:xx:xx:xx:xx:xx */
{
    int i;
    for (i = 0; i < 17; i++)
    {
        if (i % 3 == 2) { if (p[i] != ':') return FALSE; }
        else if (!isxdigit((unsigned char)p[i])) return FALSE;
    }
    return TRUE;
}

static void ShowFile(const char *path, BOOL toDevList)
{
    static char t[16384];
    BPTR f = Open((STRPTR)path, MODE_OLDFILE);
    LONG n; char *p, *e;
    if (!f) return;
    n = Read(f, t, sizeof(t) - 1); Close(f);
    if (n <= 0) return;
    t[n] = 0;
    for (p = t; *p; p = e + 1)
    {
        e = strchr(p, '\n');
        if (e) *e = 0;
        if (*p)
        {
            if (!toDevList) Log(p);
            else { char *a = p; while (*a == ' ') a++; if (IsAddr(a)) DoMethod(devList, MUIM_List_InsertSingle, (IPTR)a, MUIV_List_Insert_Bottom); }
        }
        if (!e) break;
    }
}

static void Refresh(void)
{
    DoMethod(devList, MUIM_List_Clear);
    if (!BT_StackLoaded()) { set(tStatus, MUIA_Text_Contents, (IPTR)(Air_Get() ? "Airplane mode is on" : "Bluetooth is not running - press Start Bluetooth")); return; }
    WbRun("BTDevLister DEVICES", "T:wb_btdev.txt");
    ShowFile("T:wb_btdev.txt", TRUE);
    set(tStatus, MUIA_Text_Contents, (IPTR)(Air_Get() ? "Airplane mode is on (Bluetooth is hidden)" : "Bluetooth is running"));
}

static BOOL SelAddr(char *out, int max)
{
    IPTR s = 0;
    DoMethod(devList, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (IPTR)&s);
    if (!s) { Log("Select a device first."); return FALSE; }
    strncpy(out, (char *)s, 17); out[17] = 0; (void)max;
    return TRUE;
}

static void DevCmd(const char *verb)
{
    char a[24], c[160];
    if (!SelAddr(a, sizeof(a))) return;
    snprintf(c, sizeof(c), "BTCtrl DEVICE %s %s", a, verb);
    WbRun(c, "T:wb_bt.txt"); ShowFile("T:wb_bt.txt", FALSE);
    Refresh();
}

int bt_main(void)
{
    Object *app, *win, *bRefresh, *bStart, *bScan, *bPair, *bConn, *bDisc, *bForget, *bAir, *bVis, *bHide;
    ULONG sigs = 0; LONG id; BOOL run = TRUE;

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Bluetooth",
        MUIA_Application_Base, (IPTR)"SANPOSBLUETOOTH",
        MUIA_Application_Version, (IPTR)"$VER: SanpOS Bluetooth 1.0 (29.10.2026)",
        MUIA_Application_Description, (IPTR)"Bluetooth devices",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"Bluetooth",
            MUIA_Window_ID, MAKE_ID('S','B','L','U'),
            WindowContents, VGroup,
                Child, tStatus = TextObject, TextFrame, MUIA_Text_Contents, (IPTR)"", End,
                Child, HGroup,
                    Child, bStart = SimpleButton("Start Bluetooth"),
                    Child, bScan = SimpleButton("Scan for devices"),
                    Child, bRefresh = SimpleButton("Refresh"),
                    Child, bAir = SimpleButton("Airplane mode"),
                End,
                Child, HGroup,
                    Child, bVis = SimpleButton("Make this computer visible"), Child, bHide = SimpleButton("Hide this computer"),
                End,
                Child, VGroup, GroupFrameT("Devices"),
                    Child, ListviewObject, MUIA_Listview_List, devList = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                    Child, HGroup,
                        Child, bPair = SimpleButton("Pair"), Child, bConn = SimpleButton("Connect"),
                        Child, bDisc = SimpleButton("Disconnect"), Child, bForget = SimpleButton("Forget"),
                    End,
                End,
                Child, VGroup, GroupFrameT("Messages"),
                    Child, ListviewObject, MUIA_Listview_List, logList = ListObject, ReadListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                End,
            End,
        End,
    End;
    if (!app) return RETURN_FAIL;
    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bRefresh, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_REFRESH);
    DoMethod(bStart,   MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_START);
    DoMethod(bScan,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SCAN);
    DoMethod(bPair,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_PAIR);
    DoMethod(bConn,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_CONNECT);
    DoMethod(bDisc,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DISCONNECT);
    DoMethod(bForget,  MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_FORGET);
    DoMethod(bAir,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_AIR);
    DoMethod(bVis,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_VISIBLE);
    DoMethod(bHide,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_HIDE);
    set(win, MUIA_Window_Open, TRUE);
    Refresh();

    while (run)
    {
        id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
            case (LONG)MUIV_Application_ReturnID_Quit: run = FALSE; break;
            case ID_REFRESH: Refresh(); break;
            case ID_START:
                WbRun("BTStackLoader", "T:wb_bt.txt"); ShowFile("T:wb_bt.txt", FALSE);
                Delay(50); Refresh(); break;
            case ID_SCAN:
                if (!BT_StackLoaded()) { Log("Start Bluetooth first."); break; }
                Log("Scanning (8 seconds)...");
                WbRun("BTCtrl SCAN DURATION 8 WAIT", "T:wb_bt.txt"); ShowFile("T:wb_bt.txt", FALSE);
                Refresh(); break;
            case ID_PAIR:       DevCmd("PAIR"); break;
            case ID_CONNECT:    DevCmd("CONNECT"); break;
            case ID_DISCONNECT: DevCmd("DISCONNECT"); break;
            case ID_FORGET:     DevCmd("FORGET"); break;
            case ID_AIR:        Air_Set(!Air_Get()); Refresh(); break;
            case ID_VISIBLE:
                if (!BT_StackLoaded()) { Log("Start Bluetooth first."); break; }
                WbRun("BTCtrl DISCOVERABLE on CONNECTABLE on", "T:wb_bt.txt"); ShowFile("T:wb_bt.txt", FALSE);
                break;
            case ID_HIDE:
                if (!BT_StackLoaded()) { Log("Start Bluetooth first."); break; }
                WbRun("BTCtrl DISCOVERABLE off", "T:wb_bt.txt"); ShowFile("T:wb_bt.txt", FALSE);
                break;
        }
        if (run && sigs) { sigs = Wait(sigs | SIGBREAKF_CTRL_C); if (sigs & SIGBREAKF_CTRL_C) break; }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    return RETURN_OK;
}

/*
 * SanpOS Side Launcher Settings - edits ENV:Iconbar2.prefs (and ENVARC:Iconbar2.prefs), the prefs of the optional
 * second launcher on the right screen edge.  Separate from the normal launcher's settings.
 *   - switch it on / off, add / remove / reorder programs and drawers
 *   - icon size, spacing, padding, distance to the screen edge, corners, blur, tint (+colour), shadow,
 *     vertical position, auto-hide
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <libraries/mui.h>
#include <libraries/asl.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/asl.h>
#include <proto/alib.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#ifndef CheckMark
#define CheckMark(sel) ImageObject, ImageButtonFrame, MUIA_Image_Spec, MUII_CheckMark, MUIA_Image_FreeVert, TRUE, MUIA_Selected, sel, MUIA_Background, MUII_ButtonBack, MUIA_ShowSelState, FALSE, MUIA_InputMode, MUIV_InputMode_Toggle, End
#endif
#ifndef LLabel
#define LLabel(t) Label(t)
#endif
#define SP_ENV     "ENV:Iconbar2.prefs"
#define SP_ENVARC  "ENVARC:Iconbar2.prefs"
#define MAXE   40
#define PATHL  255
#define LABL   40

enum { ID_NONE = 100, ID_UP, ID_DOWN, ID_ADD, ID_ADDD, ID_REMOVE, ID_RENAME, ID_SEL, ID_APPLY, ID_SAVE };

struct Entry { char path[PATHL]; char label[LABL]; };
static struct Entry E[MAXE];
static char disp[MAXE][PATHL + LABL + 8];
static int nE = 0;

static LONG sOn = 0, sSize = 48, sGap = 8, sPad = 12, sMargin = 12, sCorner = 24, sBlur = 22, sTint = 8, sShadow = 40, sValign = 0, sAuto = 0, sColor = 0;
static ULONG sColorHex = 0xFFFFFF;

#include "palette.h"
#define ColorNames PalNames
#define ColorHex   PalHex

static Object *app, *win, *list, *strLabel, *status, *strHex;
static Object *ckOn, *ckAuto, *slSize, *slGap, *slPad, *slMargin, *slCorner, *slBlur, *slTint, *slShadow, *cyColor;
static Object *bUp, *bDown, *bAdd, *bAddD, *bRemove, *bApply, *bSave, *bClose;

static void trimnl(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ')) s[--n] = 0;
}

static void LabelFromPath(struct Entry *e)
{
    const char *p = FilePart((STRPTR)e->path);
    if (*p) { strncpy(e->label, p, LABL - 1); e->label[LABL - 1] = 0; }
    else { strncpy(e->label, e->path, LABL - 1); e->label[LABL - 1] = 0; if (strchr(e->label, ':')) *strchr(e->label, ':') = 0; }
}

static void MakeDisp(int i) { snprintf(disp[i], sizeof(disp[i]), "%s   (%s)", E[i].label, E[i].path); }

static void Setting(char *s)
{
    char *v = strchr(s, '=');
    LONG n;
    if (!v) return;
    *v++ = 0; n = atoi(v);
    if      (!strcmp(s, "ENABLED"))   sOn = n ? 1 : 0;
    else if (!strcmp(s, "SIZE"))      sSize = n;
    else if (!strcmp(s, "GAP"))       sGap = n;
    else if (!strcmp(s, "PAD"))       sPad = n;
    else if (!strcmp(s, "MARGIN"))    sMargin = n;
    else if (!strcmp(s, "CORNER"))    sCorner = n;
    else if (!strcmp(s, "BLUR"))      sBlur = n;
    else if (!strcmp(s, "TINT"))      sTint = n;
    else if (!strcmp(s, "SHADOW"))    sShadow = n;
    else if (!strcmp(s, "VALIGN"))    sValign = 0;
    else if (!strcmp(s, "AUTOHIDE"))  sAuto = n ? 1 : 0;
    else if (!strcmp(s, "TINTCOLOR")) sColorHex = (ULONG)strtoul(v, NULL, 16);
}

static void LoadPrefs(void)
{
    BPTR f = Open((STRPTR)SP_ENV, MODE_OLDFILE);
    char line[PATHL + 64];
    int i;
    nE = 0;
    if (!f) f = Open((STRPTR)SP_ENVARC, MODE_OLDFILE);
    if (f)
    {
        if (FGets(f, (STRPTR)line, sizeof(line)))
            while (nE < MAXE && FGets(f, (STRPTR)line, sizeof(line)))
            {
                char *semi;
                trimnl(line);
                if (!line[0]) continue;
                if (line[0] == '@') { Setting(line + 1); continue; }
                memset(&E[nE], 0, sizeof(E[nE]));
                semi = strchr(line, ';');
                if (semi) { *semi = 0; strncpy(E[nE].label, semi + 1, LABL - 1); }
                strncpy(E[nE].path, line, PATHL - 1);
                if (!E[nE].label[0]) LabelFromPath(&E[nE]);
                MakeDisp(nE);
                nE++;
            }
        Close(f);
    }
    sColor = PAL_N;
    for (i = 0; i < PAL_N; i++) if (ColorHex[i] == sColorHex) sColor = i;
}

static BOOL WriteFile(const char *name)
{
    BPTR f = Open((STRPTR)name, MODE_NEWFILE);
    char buf[PATHL + 80];
    int i;
    if (!f) return FALSE;
    FPuts(f, (STRPTR)"BOING_PREFS\n");
    snprintf(buf, sizeof(buf), "@ENABLED=%ld\n@SIZE=%ld\n@GAP=%ld\n@PAD=%ld\n@MARGIN=%ld\n@CORNER=%ld\n", (long)sOn, (long)sSize, (long)sGap, (long)sPad, (long)sMargin, (long)sCorner);
    FPuts(f, (STRPTR)buf);
    snprintf(buf, sizeof(buf), "@BLUR=%ld\n@TINT=%ld\n@SHADOW=%ld\n@VALIGN=%ld\n@AUTOHIDE=%ld\n@TINTCOLOR=%06lX\n", (long)sBlur, (long)sTint, (long)sShadow, (long)sValign, (long)sAuto, (unsigned long)sColorHex);
    FPuts(f, (STRPTR)buf);
    for (i = 0; i < nE; i++)
    {
        struct Entry t; memset(&t, 0, sizeof(t)); strcpy(t.path, E[i].path); LabelFromPath(&t);
        if (strcmp(t.label, E[i].label) != 0) snprintf(buf, sizeof(buf), "%s;%s\n", E[i].path, E[i].label);
        else                                  snprintf(buf, sizeof(buf), "%s\n", E[i].path);
        FPuts(f, (STRPTR)buf);
    }
    Close(f);
    return TRUE;
}

static void ReadGui(void)
{
    sOn     = (LONG)XGET(ckOn, MUIA_Selected) ? 1 : 0;
    sAuto   = (LONG)XGET(ckAuto, MUIA_Selected) ? 1 : 0;
    sSize   = (LONG)XGET(slSize, MUIA_Numeric_Value);
    sGap    = (LONG)XGET(slGap, MUIA_Numeric_Value);
    sPad    = (LONG)XGET(slPad, MUIA_Numeric_Value);
    sMargin = (LONG)XGET(slMargin, MUIA_Numeric_Value);
    sCorner = (LONG)XGET(slCorner, MUIA_Numeric_Value);
    sBlur   = (LONG)XGET(slBlur, MUIA_Numeric_Value);
    sTint   = (LONG)XGET(slTint, MUIA_Numeric_Value);
    sShadow = (LONG)XGET(slShadow, MUIA_Numeric_Value);
    sValign = 0;                                   /* always centred */
    sColorHex = PalRead(&sColor, sColorHex, cyColor, strHex);
    PalSet(strHex, sColorHex);
}

static void Rebuild(int select)
{
    int i;
    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    for (i = 0; i < nE; i++) DoMethod(list, MUIM_List_InsertSingle, (IPTR)disp[i], MUIV_List_Insert_Bottom);
    set(list, MUIA_List_Quiet, FALSE);
    if (select >= 0 && select < nE) set(list, MUIA_List_Active, select);
}

static void SetStatus(const char *t)
{
    static char buf[160];
    strncpy(buf, t, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
    set(status, MUIA_Text_Contents, (IPTR)buf);
}

static BOOL DoWrite(BOOL permanent)
{
    BOOL ok;
    ReadGui();
    ok = WriteFile(SP_ENV);
    if (permanent) ok = WriteFile(SP_ENVARC) && ok;
    return ok;
}

static void InsertEntry(const char *path)
{
    LONG act = (LONG)XGET(list, MUIA_List_Active);
    int pos = (act >= 0 && act < nE) ? act + 1 : nE, i;
    if (nE >= MAXE) { SetStatus("That is the most the side launcher can show."); return; }
    for (i = nE; i > pos; i--) { E[i] = E[i-1]; MakeDisp(i); }
    memset(&E[pos], 0, sizeof(E[pos]));
    strncpy(E[pos].path, path, PATHL - 1);
    i = (int)strlen(E[pos].path);
    while (i > 1 && E[pos].path[i - 1] == '/') E[pos].path[--i] = 0;
    LabelFromPath(&E[pos]);
    MakeDisp(pos);
    nE++;
    Rebuild(pos);
    SetStatus("Added. Press Apply to see it.");
}

static void AddProgram(BOOL drawer)
{
    struct FileRequester *fr = AllocAslRequestTags(ASL_FileRequest,
            ASLFR_TitleText, (IPTR)(drawer ? "Choose a drawer for the side launcher" : "Choose a program for the side launcher"),
            ASLFR_InitialDrawer, (IPTR)"SYS:",
            ASLFR_DoPatterns, FALSE,
            ASLFR_DrawersOnly, drawer ? TRUE : FALSE,
            TAG_DONE);
    if (!fr) return;
    if (AslRequest(fr, NULL))
    {
        char p[PATHL];
        if (drawer)
        {
            if (fr->fr_Drawer && fr->fr_Drawer[0]) { strncpy(p, (char *)fr->fr_Drawer, PATHL - 1); p[PATHL - 1] = 0; InsertEntry(p); }
        }
        else if (fr->fr_File && fr->fr_File[0])
        {
            strncpy(p, (char *)fr->fr_Drawer, PATHL - 1); p[PATHL - 1] = 0;
            AddPart((STRPTR)p, fr->fr_File, PATHL);
            InsertEntry(p);
        }
    }
    FreeAslRequest(fr);
}

#define SL(var, lo, hi) SliderObject, MUIA_Numeric_Min, lo, MUIA_Numeric_Max, hi, MUIA_Numeric_Value, var, End

int main(void)
{
    ULONG sigs = 0;
    LONG id;
    BOOL run = TRUE;

    LoadPrefs();

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Side Launcher Settings",
        MUIA_Application_Base,  (IPTR)"SANPOSSIDEPREFS",
        MUIA_Application_Version, (IPTR)"$VER: SanpOSSidePrefs 1.0 (16.11.2026)",
        MUIA_Application_Description, (IPTR)"Settings for the SanpOS side launcher",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"SanpOS Side Launcher Settings",
            MUIA_Window_ID, 0x534C5332,
            WindowContents, VGroup,
                Child, HGroup,
                    Child, ckOn = CheckMark(sOn),
                    Child, LLabel("Show the side launcher on the right edge of the Workbench"),
                    Child, HSpace(0),
                End,
                Child, HGroup,
                    Child, VGroup, GroupFrameT("Programs and drawers (top to bottom)"),
                        Child, ListviewObject, MUIA_Listview_List, list = ListObject, InputListFrame, End, End,
                        Child, HGroup,
                            Child, Label("Name"),
                            Child, strLabel = StringObject, StringFrame, MUIA_String_MaxLen, LABL - 1, End,
                        End,
                        Child, HGroup, Child, bUp = SimpleButton("Move up"), Child, bDown = SimpleButton("Move down"), End,
                        Child, HGroup, Child, bAdd = SimpleButton("Add program..."), Child, bAddD = SimpleButton("Add drawer..."), Child, bRemove = SimpleButton("Remove"), End,
                    End,
                    Child, VGroup, GroupFrameT("Look"),
                        Child, ColGroup(2),
                            Child, Label("Icon size"),      Child, slSize   = SL(sSize, 24, 96),
                            Child, Label("Icon spacing"),   Child, slGap    = SL(sGap, 0, 40),
                            Child, Label("Padding"),        Child, slPad    = SL(sPad, 0, 40),
                            Child, Label("Edge distance"),  Child, slMargin = SL(sMargin, 0, 80),
                            Child, Label("Corners"),        Child, slCorner = SL(sCorner, 0, 60),
                            Child, Label("Blur"),           Child, slBlur   = SL(sBlur, 0, 60),
                            Child, Label("Tint"),           Child, slTint   = SL(sTint, 0, 100),
                            Child, Label("Tint colour"),    Child, cyColor  = CycleObject, MUIA_Cycle_Entries, (IPTR)ColorNames, MUIA_Cycle_Active, sColor, End,
                            Child, Label("Pick colour"), Child, strHex = PalPicker(sColorHex),
                            Child, Label("Shadow"),         Child, slShadow = SL(sShadow, 0, 100),
                            Child, Label("Auto-hide"),      Child, HGroup, Child, ckAuto = CheckMark(sAuto), Child, LLabel("Slide away until the mouse touches the edge"), Child, HSpace(0), End,
                        End,
                    End,
                End,
                Child, status = TextObject, TextFrame, MUIA_Text_Contents, (IPTR)"Change things, then press Apply (try it) or Save (keep it).", End,
                Child, HGroup,
                    Child, bApply = SimpleButton("Apply"),
                    Child, bSave  = SimpleButton("Save"),
                    Child, bClose = SimpleButton("Close"),
                End,
            End,
        End,
    End;

    if (!app) { puts("Cannot create the window (muimaster.library missing?)"); return RETURN_FAIL; }

    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bClose,  MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bUp,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_UP);
    DoMethod(bDown,   MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DOWN);
    DoMethod(bAdd,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_ADD);
    DoMethod(bAddD,   MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_ADDD);
    DoMethod(bRemove, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_REMOVE);
    DoMethod(bApply,  MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_APPLY);
    DoMethod(bSave,   MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SAVE);
    DoMethod(list,    MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SEL);
    DoMethod(strLabel, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_RENAME);

    Rebuild(0);
    set(win, MUIA_Window_Open, TRUE);

    while (run)
    {
        id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);
        switch (id)
        {
            case (LONG)MUIV_Application_ReturnID_Quit: run = FALSE; break;
            case ID_SEL:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                set(strLabel, MUIA_String_Contents, (IPTR)((act >= 0 && act < nE) ? E[act].label : ""));
                break;
            }
            case ID_RENAME:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                char *txt = (char *)XGET(strLabel, MUIA_String_Contents);
                if (act >= 0 && act < nE && txt && txt[0])
                {
                    strncpy(E[act].label, txt, LABL - 1); E[act].label[LABL - 1] = 0;
                    MakeDisp(act); Rebuild(act);
                }
                break;
            }
            case ID_UP:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 1 && act < nE) { struct Entry t = E[act]; E[act] = E[act-1]; E[act-1] = t; MakeDisp(act); MakeDisp(act-1); Rebuild(act - 1); }
                break;
            }
            case ID_DOWN:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 0 && act < nE - 1) { struct Entry t = E[act]; E[act] = E[act+1]; E[act+1] = t; MakeDisp(act); MakeDisp(act+1); Rebuild(act + 1); }
                break;
            }
            case ID_ADD:  AddProgram(FALSE); break;
            case ID_ADDD: AddProgram(TRUE); break;
            case ID_REMOVE:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 0 && act < nE)
                {
                    int k;
                    for (k = act; k < nE - 1; k++) { E[k] = E[k + 1]; MakeDisp(k); }
                    nE--;
                    Rebuild(act < nE ? act : nE - 1);
                }
                break;
            }
            case ID_APPLY: SetStatus(DoWrite(FALSE) ? "Applied. The side launcher updates by itself." : "Could not write ENV:Iconbar2.prefs"); break;
            case ID_SAVE:  SetStatus(DoWrite(TRUE) ? "Saved (also kept for the next boot)." : "Could not save the settings."); break;
        }
        if (run && sigs)
        {
            sigs = Wait(sigs | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C) run = FALSE;
        }
    }
    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    return RETURN_OK;
}

/*
 * SanpOS Launcher Settings
 * Edits ENV:Iconbar.prefs (and ENVARC:Iconbar.prefs) used by SanpOSLauncher 3.x.
 *   - reorder / add / remove / rename programs
 *   - blur, tint (+colour), corner radius, bar height, gap, icon spacing
 *   - opening animation, icon launch animation, animation speed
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

#define PREFS_ENV     "ENV:Iconbar.prefs"
#define PREFS_ENVARC  "ENVARC:Iconbar.prefs"
#define MAXE   200
#define PATHL  255
#define LABL   40

enum { ID_NONE = 100, ID_UP, ID_DOWN, ID_ADD, ID_ADDLEVEL, ID_REMOVE, ID_RENAME, ID_SEL,
       ID_APPLY, ID_SAVE, ID_DEFAULTS, ID_DADD, ID_DREM, ID_DSEL, ID_DREN };

#define MAXD 12

struct Entry { BOOL level; char path[PATHL]; char label[LABL]; char disp[LABL + 8]; };
static struct Entry E[MAXE];
static int nE = 0;

/* drawers shown on the bar after the programs ('@DRAWER=path[;name]') */
struct DEnt { char path[PATHL]; char label[LABL]; char disp[PATHL + LABL + 8]; };
static struct DEnt Dw[MAXD];
static int nD = 0;

/* settings (same keys as the launcher) */
static LONG sBlur = 22, sTint = 0, sCorner = 16, sHeight = 0, sGap = 0, sSpace = 5;
static LONG sBarAnim = 1, sIconAnim = 2, sSpeed = 3, sColor = 0, sAlign = 0;
static ULONG sColorHex = 0xFFFFFF;

#include "palette.h"
#define ColorNames PalNames
#define ColorHex   PalHex
static const char *AlignNames[]    = { "Centre", "Bottom-left corner", "Bottom-right corner", NULL };
static const char *BarAnimNames[]  = { "None", "Slide up", "Slide up + bounce", "Fade in", NULL };
static const char *IconAnimNames[] = { "None", "Blink", "Bounce", "Pulse", NULL };

static Object *app, *win, *lv, *list, *strLabel, *status, *strHex;
static Object *listD, *strDName, *bDAdd, *bDRem;
static Object *slBlur, *slTint, *slCorner, *slHeight, *slGap, *slSpace, *slSpeed, *cyBar, *cyIcon, *cyColor, *cyAlign;
static Object *bUp, *bDown, *bAdd, *bAddLevel, *bRemove, *bApply, *bSave, *bClose;

/* ---------------------------------------------------------------- helpers */
static void trimnl(char *s)
{
    int n = (int)strlen(s);
    while (n > 0 && (s[n-1] == '\n' || s[n-1] == '\r' || s[n-1] == ' ')) s[--n] = 0;
}

static void MakeDisp(struct Entry *e)
{
    if (e->level) snprintf(e->disp, sizeof(e->disp), "Programs on the bar");
    else          snprintf(e->disp, sizeof(e->disp), "%s", e->label);
}

static void LabelFromPath(struct Entry *e)
{
    const char *p = FilePart((STRPTR)e->path);
    strncpy(e->label, p, LABL - 1);
    e->label[LABL - 1] = 0;
}

static void DrawerLabelFromPath(struct DEnt *d)
{
    const char *p = FilePart((STRPTR)d->path);
    if (*p) { strncpy(d->label, p, LABL - 1); d->label[LABL - 1] = 0; }
    else                                                  /* a volume like Work: */
    {
        strncpy(d->label, d->path, LABL - 1); d->label[LABL - 1] = 0;
        if (strchr(d->label, ':')) *strchr(d->label, ':') = 0;
    }
}

static void DrawerDisp(struct DEnt *d)
{
    snprintf(d->disp, sizeof(d->disp), "%s   (%s)", d->label, d->path);
}

static void AddDrawerCfg(const char *v)                 /* v = "path[;name]" */
{
    struct DEnt *d;
    char *semi;
    int len;
    if (nD >= MAXD || !v[0]) return;
    d = &Dw[nD];
    memset(d, 0, sizeof(*d));
    strncpy(d->path, v, PATHL - 1);
    semi = strchr(d->path, ';');
    if (semi) { *semi = 0; strncpy(d->label, semi + 1, LABL - 1); }
    len = (int)strlen(d->path);
    while (len > 1 && d->path[len - 1] == '/') d->path[--len] = 0;
    if (!d->label[0]) DrawerLabelFromPath(d);
    DrawerDisp(d);
    nD++;
}

static void ApplySettingLine(char *s)           /* s = "KEY=value" */
{
    char *v = strchr(s, '=');
    LONG n;
    if (!v) return;
    *v++ = 0;
    n = atoi(v);
    if      (!strcmp(s, "DRAWER"))    AddDrawerCfg(v);
    else if (!strcmp(s, "BLUR"))      sBlur = n;
    else if (!strcmp(s, "TINT"))      sTint = n;
    else if (!strcmp(s, "CORNER"))    sCorner = n;
    else if (!strcmp(s, "HEIGHT"))    sHeight = n;
    else if (!strcmp(s, "GAP"))       sGap = n;
    else if (!strcmp(s, "SPACE"))     sSpace = n;
    else if (!strcmp(s, "BARANIM"))   sBarAnim = n;
    else if (!strcmp(s, "ICONANIM"))  sIconAnim = n;
    else if (!strcmp(s, "ALIGN"))     sAlign = n < 0 ? 0 : (n > 2 ? 2 : n);
    else if (!strcmp(s, "ANIMSPEED")) sSpeed = n;
    else if (!strcmp(s, "TINTCOLOR")) sColorHex = (ULONG)strtoul(v, NULL, 16);
}

static void LoadPrefs(void)
{
    BPTR f = Open(PREFS_ENV, MODE_OLDFILE);
    char line[PATHL + 64];
    int i;

    nE = 0;
    nD = 0;
    if (!f) f = Open(PREFS_ENVARC, MODE_OLDFILE);
    if (f)
    {
        if (FGets(f, line, sizeof(line)))             /* BOING_PREFS header */
        {
            while (nE < MAXE && FGets(f, line, sizeof(line)))
            {
                trimnl(line);
                if (!line[0]) continue;
                if (line[0] == '@') { ApplySettingLine(line + 1); continue; }
                memset(&E[nE], 0, sizeof(E[nE]));
                if (line[0] == ';')
                {
                    E[nE].level = TRUE;
                    strncpy(E[nE].path, line, PATHL - 1);
                }
                else
                {
                    char *semi = strchr(line, ';');
                    if (semi) { *semi = 0; strncpy(E[nE].label, semi + 1, LABL - 1); }
                    strncpy(E[nE].path, line, PATHL - 1);
                    if (!E[nE].label[0]) LabelFromPath(&E[nE]);
                }
                MakeDisp(&E[nE]);
                nE++;
            }
        }
        Close(f);
    }

    { int k, w = 0;                                   /* the bar is one single page: older page lines go (the first stays), their programs stay in order */
      for (k = 0; k < nE; k++) if (!E[k].level || k == 0) E[w++] = E[k];
      nE = w;
    }
    if (nE == 0 || !E[0].level)                       /* the launcher needs a first menu level */
    {
        for (i = nE; i > 0; i--) E[i] = E[i-1];
        memset(&E[0], 0, sizeof(E[0]));
        E[0].level = TRUE;
        strcpy(E[0].path, ";Main");
        MakeDisp(&E[0]);
        nE++;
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
    FPuts(f, "BOING_PREFS\n");
    snprintf(buf, sizeof(buf), "@BLUR=%ld\n@TINT=%ld\n@CORNER=%ld\n@HEIGHT=%ld\n@GAP=%ld\n@SPACE=%ld\n", (long)sBlur, (long)sTint, (long)sCorner, (long)sHeight, (long)sGap, (long)sSpace);
    FPuts(f, buf);
    snprintf(buf, sizeof(buf), "@BARANIM=%ld\n@ICONANIM=%ld\n@ANIMSPEED=%ld\n@TINTCOLOR=%06lX\n@ALIGN=%ld\n", (long)sBarAnim, (long)sIconAnim, (long)sSpeed, (unsigned long)sColorHex, (long)sAlign);
    FPuts(f, buf);
    for (i = 0; i < nD; i++)
    {
        char def[LABL];
        struct DEnt tmp = Dw[i];
        DrawerLabelFromPath(&tmp);
        strncpy(def, tmp.label, LABL - 1); def[LABL - 1] = 0;
        if (strcmp(def, Dw[i].label) != 0) snprintf(buf, sizeof(buf), "@DRAWER=%s;%s\n", Dw[i].path, Dw[i].label);
        else                               snprintf(buf, sizeof(buf), "@DRAWER=%s\n", Dw[i].path);
        FPuts(f, buf);
    }
    for (i = 0; i < nE; i++)
    {
        if (E[i].level) snprintf(buf, sizeof(buf), "%s\n", E[i].path);
        else
        {
            char def[LABL];
            strncpy(def, FilePart((STRPTR)E[i].path), LABL - 1); def[LABL - 1] = 0;
            if (strcmp(def, E[i].label) != 0) snprintf(buf, sizeof(buf), "%s;%s\n", E[i].path, E[i].label);
            else                              snprintf(buf, sizeof(buf), "%s\n", E[i].path);
        }
        FPuts(f, buf);
    }
    Close(f);
    return TRUE;
}

/* ---------------------------------------------------------------- gui <-> data */
static void ReadGui(void)
{
    sBlur   = (LONG)XGET(slBlur,   MUIA_Numeric_Value);
    sTint   = (LONG)XGET(slTint,   MUIA_Numeric_Value);
    sCorner = (LONG)XGET(slCorner, MUIA_Numeric_Value);
    sHeight = (LONG)XGET(slHeight, MUIA_Numeric_Value);
    sGap    = (LONG)XGET(slGap,    MUIA_Numeric_Value);
    sSpace  = (LONG)XGET(slSpace,  MUIA_Numeric_Value);
    sSpeed  = (LONG)XGET(slSpeed,  MUIA_Numeric_Value);
    sBarAnim  = (LONG)XGET(cyBar,  MUIA_Cycle_Active);
    sIconAnim = (LONG)XGET(cyIcon, MUIA_Cycle_Active);
    sAlign    = (LONG)XGET(cyAlign, MUIA_Cycle_Active);
    sColorHex = PalRead(&sColor, sColorHex, cyColor, strHex);               /* "Custom" keeps the old value */
    PalSet(strHex, sColorHex);
}

static void WriteGui(void)
{
    set(slBlur, MUIA_Numeric_Value, sBlur);     set(slTint, MUIA_Numeric_Value, sTint);
    set(slCorner, MUIA_Numeric_Value, sCorner); set(slHeight, MUIA_Numeric_Value, sHeight);
    set(slGap, MUIA_Numeric_Value, sGap);       set(slSpace, MUIA_Numeric_Value, sSpace);
    set(slSpeed, MUIA_Numeric_Value, sSpeed);
    set(cyBar, MUIA_Cycle_Active, sBarAnim);    set(cyIcon, MUIA_Cycle_Active, sIconAnim); set(cyAlign, MUIA_Cycle_Active, sAlign);
    set(cyColor, MUIA_Cycle_Active, sColor); PalSet(strHex, sColorHex);
}

static void Rebuild(int select)
{
    int i;
    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    for (i = 0; i < nE; i++) DoMethod(list, MUIM_List_InsertSingle, (IPTR)E[i].disp, MUIV_List_Insert_Bottom);
    set(list, MUIA_List_Quiet, FALSE);
    if (select >= 0 && select < nE) set(list, MUIA_List_Active, select);
}

static void RebuildD(int select)
{
    int i;
    set(listD, MUIA_List_Quiet, TRUE);
    DoMethod(listD, MUIM_List_Clear);
    for (i = 0; i < nD; i++) DoMethod(listD, MUIM_List_InsertSingle, (IPTR)Dw[i].disp, MUIV_List_Insert_Bottom);
    set(listD, MUIA_List_Quiet, FALSE);
    if (select >= 0 && select < nD) set(listD, MUIA_List_Active, select);
}

static void SetStatus(const char *t)
{
    static char buf[160];
    strncpy(buf, t, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = 0;
    set(status, MUIA_Text_Contents, (IPTR)buf);
}

static BOOL DoWrite(BOOL permanent)
{
    BOOL ok;
    ReadGui();
    ok = WriteFile(PREFS_ENV);
    if (permanent) ok = WriteFile(PREFS_ENVARC) && ok;
    return ok;
}

/* ---------------------------------------------------------------- actions */
static void SwapEntries(int a, int b)
{
    struct Entry t = E[a]; E[a] = E[b]; E[b] = t;
}

static void AddProgram(void)
{
    struct FileRequester *fr;
    LONG act = (LONG)XGET(list, MUIA_List_Active);
    int pos = (act >= 0 && act < nE) ? act + 1 : nE;
    int i;

    if (nE >= MAXE) return;
    fr = AllocAslRequestTags(ASL_FileRequest,
            ASLFR_TitleText, (IPTR)"Choose a program to add to the launcher",
            ASLFR_InitialDrawer, (IPTR)"SYS:",
            ASLFR_DoPatterns, FALSE,
            TAG_DONE);
    if (!fr) return;
    if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0])
    {
        for (i = nE; i > pos; i--) E[i] = E[i-1];
        memset(&E[pos], 0, sizeof(E[pos]));
        strncpy(E[pos].path, (char *)fr->fr_Drawer, PATHL - 1);
        AddPart((STRPTR)E[pos].path, fr->fr_File, PATHL);
        LabelFromPath(&E[pos]);
        MakeDisp(&E[pos]);
        nE++;
        Rebuild(pos);
        SetStatus("Added. Press Apply to see it on the launcher.");
    }
    FreeAslRequest(fr);
}

static void AddDrawer(void)
{
    struct FileRequester *fr;
    if (nD >= MAXD) { SetStatus("That is the most drawers the bar can show."); return; }
    fr = AllocAslRequestTags(ASL_FileRequest,
            ASLFR_TitleText, (IPTR)"Choose a drawer to show on the bar",
            ASLFR_InitialDrawer, (IPTR)"SYS:",
            ASLFR_DrawersOnly, TRUE,
            TAG_DONE);
    if (!fr) return;
    if (AslRequest(fr, NULL) && fr->fr_Drawer && fr->fr_Drawer[0])
    {
        struct DEnt *d = &Dw[nD];
        int len;
        memset(d, 0, sizeof(*d));
        strncpy(d->path, (char *)fr->fr_Drawer, PATHL - 1);
        len = (int)strlen(d->path);
        while (len > 1 && d->path[len - 1] == '/') d->path[--len] = 0;
        DrawerLabelFromPath(d);
        DrawerDisp(d);
        nD++;
        RebuildD(nD - 1);
        SetStatus("Drawer added. Press Apply to see it on the bar.");
    }
    FreeAslRequest(fr);
}

static void AddLevel(void)
{
    LONG act = (LONG)XGET(list, MUIA_List_Active);
    int pos = (act >= 0 && act < nE) ? act + 1 : nE;
    int i;
    if (nE >= MAXE) return;
    for (i = nE; i > pos; i--) E[i] = E[i-1];
    memset(&E[pos], 0, sizeof(E[pos]));
    E[pos].level = TRUE;
    snprintf(E[pos].path, PATHL, ";Page%d", pos);
    MakeDisp(&E[pos]);
    nE++;
    Rebuild(pos);
    SetStatus("New page added. Rename it in the Name box.");
}

int main(void)
{
    ULONG sigs = 0;
    LONG id;
    BOOL run = TRUE;

    LoadPrefs();

    app = ApplicationObject,
        MUIA_Application_Title, (IPTR)"SanpOS Launcher Settings",
        MUIA_Application_Base,  (IPTR)"SANPOSLAUNCHERPREFS",
        MUIA_Application_Version, (IPTR)"$VER: SanpOSLauncherPrefs 1.0 (27.10.2026)",
        MUIA_Application_Description, (IPTR)"Settings for the SanpOS Launcher",
        SubWindow, win = WindowObject,
            MUIA_Window_Title, (IPTR)"SanpOS Launcher Settings",
            MUIA_Window_ID, 0x534C5031,
            WindowContents, VGroup,
                Child, HGroup,
                    Child, VGroup,
                    Child, VGroup, GroupFrameT("Programs (order = order on the bar)"),
                        Child, lv = ListviewObject,
                            MUIA_Listview_List, list = ListObject, InputListFrame, End,
                        End,
                        Child, HGroup,
                            Child, Label("Name"),
                            Child, strLabel = StringObject, StringFrame, MUIA_String_MaxLen, LABL - 1, End,
                        End,
                        Child, HGroup,
                            Child, bUp   = SimpleButton("Move up"),
                            Child, bDown = SimpleButton("Move down"),
                        End,
                        Child, HGroup,
                            Child, bAdd      = SimpleButton("Add program..."),
                            Child, bRemove   = SimpleButton("Remove"),
                        End,
                    End,
                        Child, VGroup, GroupFrameT("Drawers (after the programs, with a line between)"),
                            Child, ListviewObject, MUIA_VertWeight, 40,
                                MUIA_Listview_List, listD = ListObject, InputListFrame, End,
                            End,
                            Child, HGroup,
                                Child, Label("Name"),
                                Child, strDName = StringObject, StringFrame, MUIA_String_MaxLen, LABL - 1, End,
                            End,
                            Child, HGroup,
                                Child, bDAdd = SimpleButton("Add drawer..."),
                                Child, bDRem = SimpleButton("Remove drawer"),
                            End,
                        End,
                    End,
                    Child, VGroup,
                        Child, VGroup, GroupFrameT("Look"),
                            Child, ColGroup(2),
                                Child, Label("Blur"),         Child, slBlur   = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 60, MUIA_Numeric_Value, sBlur, End,
                                Child, Label("Tint"),         Child, slTint   = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, MUIA_Numeric_Value, sTint, End,
                                Child, Label("Tint colour"),  Child, cyColor  = CycleObject, MUIA_Cycle_Entries, (IPTR)ColorNames, MUIA_Cycle_Active, sColor, End,
                                Child, Label("Pick colour"), Child, strHex = PalPicker(sColorHex),
                                Child, Label("Bar position"), Child, cyAlign  = CycleObject, MUIA_Cycle_Entries, (IPTR)AlignNames, MUIA_Cycle_Active, sAlign, End,
                                Child, Label("Corners"),      Child, slCorner = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 40, MUIA_Numeric_Value, sCorner, End,
                                Child, Label("Extra height"), Child, slHeight = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 60, MUIA_Numeric_Value, sHeight, End,
                                Child, Label("Gap to edge"),  Child, slGap    = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 60, MUIA_Numeric_Value, sGap, End,
                                Child, Label("Icon spacing"), Child, slSpace  = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 40, MUIA_Numeric_Value, sSpace, End,
                            End,
                        End,
                        Child, VGroup, GroupFrameT("Animation"),
                            Child, ColGroup(2),
                                Child, Label("Bar opens with"), Child, cyBar  = CycleObject, MUIA_Cycle_Entries, (IPTR)BarAnimNames,  MUIA_Cycle_Active, sBarAnim, End,
                                Child, Label("Icon launch"),    Child, cyIcon = CycleObject, MUIA_Cycle_Entries, (IPTR)IconAnimNames, MUIA_Cycle_Active, sIconAnim, End,
                                Child, Label("Speed"),          Child, slSpeed = SliderObject, MUIA_Numeric_Min, 1, MUIA_Numeric_Max, 5, MUIA_Numeric_Value, sSpeed, End,
                            End,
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

    if (!app)
    {
        puts("Cannot create the window (muimaster.library missing?)");
        return RETURN_FAIL;
    }

    DoMethod(win, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bClose,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bUp,       MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_UP);
    DoMethod(bDown,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DOWN);
    DoMethod(bAdd,      MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_ADD);
    DoMethod(bRemove,   MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_REMOVE);
    DoMethod(bApply,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_APPLY);
    DoMethod(bSave,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_SAVE);
    DoMethod(list,      MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_SEL);
    DoMethod(strLabel,  MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_RENAME);
    DoMethod(bDAdd,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DADD);
    DoMethod(bDRem,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_DREM);
    DoMethod(listD,     MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_DSEL);
    DoMethod(strDName,  MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, app, 2, MUIM_Application_ReturnID, ID_DREN);

    Rebuild(0);
    RebuildD(-1);
    set(win, MUIA_Window_Open, TRUE);

    while (run)
    {
        id = (LONG)DoMethod(app, MUIM_Application_NewInput, (IPTR)&sigs);

        switch (id)
        {
            case (LONG)MUIV_Application_ReturnID_Quit:
                run = FALSE;
                break;

            case ID_SEL:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 0 && act < nE)
                    set(strLabel, MUIA_String_Contents, (IPTR)(E[act].level ? (E[act].path + 1) : E[act].label));
                else
                    set(strLabel, MUIA_String_Contents, (IPTR)"");
                break;
            }

            case ID_RENAME:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                char *txt = (char *)XGET(strLabel, MUIA_String_Contents);
                if (act >= 0 && act < nE && txt && txt[0])
                {
                    if (E[act].level)
                    {
                        E[act].path[0] = ';';
                        strncpy(E[act].path + 1, txt, PATHL - 2);
                        E[act].path[PATHL - 1] = 0;
                        E[act].path[19] = 0;                   /* the launcher keeps 19 characters of a page name */
                    }
                    else
                    {
                        strncpy(E[act].label, txt, LABL - 1);
                        E[act].label[LABL - 1] = 0;
                    }
                    MakeDisp(&E[act]);
                    Rebuild(act);
                }
                break;
            }

            case ID_UP:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 2 && act < nE)                       /* entry 0 is the first page and stays on top */
                {
                    SwapEntries(act, act - 1);
                    Rebuild(act - 1);
                }
                break;
            }

            case ID_DOWN:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 1 && act < nE - 1)
                {
                    SwapEntries(act, act + 1);
                    Rebuild(act + 1);
                }
                break;
            }

            case ID_ADD:
                AddProgram();
                break;

            case ID_ADDLEVEL:
                AddLevel();
                break;

            case ID_REMOVE:
            {
                LONG act = (LONG)XGET(list, MUIA_List_Active);
                if (act >= 0 && act < nE)
                {
                    int k;
                    if (act == 0 && E[0].level)
                    {
                        SetStatus("The first page cannot be removed.");
                        break;
                    }
                    for (k = act; k < nE - 1; k++) E[k] = E[k + 1];
                    nE--;
                    Rebuild(act < nE ? act : nE - 1);
                }
                break;
            }

            case ID_DADD:
                AddDrawer();
                break;

            case ID_DSEL:
            {
                LONG act = (LONG)XGET(listD, MUIA_List_Active);
                set(strDName, MUIA_String_Contents, (IPTR)((act >= 0 && act < nD) ? Dw[act].label : ""));
                break;
            }

            case ID_DREN:
            {
                LONG act = (LONG)XGET(listD, MUIA_List_Active);
                char *txt = (char *)XGET(strDName, MUIA_String_Contents);
                if (act >= 0 && act < nD && txt && txt[0])
                {
                    strncpy(Dw[act].label, txt, LABL - 1);
                    Dw[act].label[LABL - 1] = 0;
                    DrawerDisp(&Dw[act]);
                    RebuildD(act);
                    SetStatus("Only the first 7 letters of the name show on the bar.");
                }
                break;
            }

            case ID_DREM:
            {
                LONG act = (LONG)XGET(listD, MUIA_List_Active);
                if (act >= 0 && act < nD)
                {
                    int k;
                    for (k = act; k < nD - 1; k++) Dw[k] = Dw[k + 1];
                    nD--;
                    RebuildD(act < nD ? act : nD - 1);
                    SetStatus("Drawer removed. Press Apply to update the bar.");
                }
                break;
            }

            case ID_APPLY:
                SetStatus(DoWrite(FALSE) ? "Applied. The launcher reloads by itself." : "Could not write ENV:Iconbar.prefs");
                break;

            case ID_SAVE:
                SetStatus(DoWrite(TRUE) ? "Saved (also kept for the next boot)." : "Could not save the settings.");
                break;
        }

        if (run && sigs)
        {
            sigs = Wait(sigs | SIGBREAKF_CTRL_C);
            if (sigs & SIGBREAKF_CTRL_C)
                run = FALSE;
        }
    }

    set(win, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    return RETURN_OK;
}

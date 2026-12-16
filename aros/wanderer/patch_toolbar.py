#!/usr/bin/env python3
# STAGE 3 patch for Wanderer's drawer toolbar (panel_toolbar.c). Apply to the ORIGINAL file.
#  row 1: Back Forward Up Refresh | path | search      row 2: Copy Cut Paste ToDesktop | Icons List ShowAll
#  + Quick Access bar at the bottom of every drawer window
import sys
p = sys.argv[1]
s = open(p).read()
if 'SANP_TOOLBAR' in s:
    print("already patched"); sys.exit(0)

def rep(old, new):
    global s
    n = s.count(old)
    if n != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (n, old[:200])); sys.exit(1)
    s = s.replace(old, new)

rep("extern struct List                     iconwindow_Extensions;",
    "#define ICONWINDOW_OPTION_NOSEARCHBUTTON /* SANP_TOOLBAR */\nextern struct List                     iconwindow_Extensions;")
rep("#include <proto/dos.h>", "#include <proto/dos.h>\n#include <dos/dostags.h>")

rep("""    Object                              *iwp_ToolBar_LocationStringObj;
    struct Hook                         iwp_ToolBar_LocationStrHook;
};""", """    Object                              *iwp_ToolBar_LocationStringObj;
    struct Hook                         iwp_ToolBar_LocationStrHook;
    /* SANP_TOOLBAR */
    struct Hook                         iwp_Hook_Back, iwp_Hook_Fwd, iwp_Hook_Refresh, iwp_Hook_Icons, iwp_Hook_List,
                                        iwp_Hook_Hidden, iwp_Hook_Search, iwp_Hook_Copy, iwp_Hook_Cut, iwp_Hook_Paste,
                                        iwp_Hook_Desktop, iwp_Hook_QAAdd, iwp_Hook_QARem;
    struct Hook                         iwp_Hook_QA[SANP_QA_MAX];
    Object                              *iwp_SearchObj, *iwp_HiddenTxt, *iwp_QASlot[SANP_QA_MAX];
    char                                iwp_Hist[SANP_HIST_MAX][SANP_HIST_LEN];
    int                                 iwp_HistCount, iwp_HistPos;
    BOOL                                iwp_Navigating;
};""")
rep("struct panel_ToolBar_DATA\n{", """#define SANP_HIST_MAX 24
#define SANP_HIST_LEN 512
#define SANP_QA_MAX   8
#define SANP_QA_FILE  "ENVARC:SYS/Wanderer/quickaccess.txt"
struct panel_ToolBar_DATA
{""")

HOOKS = r'''
/*** SANP_TOOLBAR helpers ****************************************************/
extern void sanp_leaveout_refresh(void);

static char  sanp_qa[SANP_QA_MAX][SANP_HIST_LEN];
static int   sanp_qa_n = 0;
static BOOL  sanp_qa_loaded = FALSE;
static char  *sanp_clip[64];
static int   sanp_clip_n = 0;
static BOOL  sanp_clip_cut = FALSE;

static BOOL sanp_exists(CONST_STRPTR path)
{
    BPTR l = Lock(path, SHARED_LOCK);
    if (l) { UnLock(l); return TRUE; }
    return FALSE;
}

static BOOL sanp_isdir(CONST_STRPTR path)
{
    BOOL res = FALSE;
    BPTR l = Lock(path, SHARED_LOCK);
    if (l)
    {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        if (fib)
        {
            if (Examine(l, fib) && fib->fib_DirEntryType > 0) res = TRUE;
            FreeDosObject(DOS_FIB, fib);
        }
        UnLock(l);
    }
    return res;
}

static LONG sanp_run(CONST_STRPTR cmd)
{
    BPTR in = Open("NIL:", MODE_OLDFILE), out = Open("NIL:", MODE_NEWFILE);
    LONG rc = SystemTags(cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, TAG_DONE);
    if (in)  Close(in);
    if (out) Close(out);
    return rc;
}

static void sanp_clip_clear(void)
{
    int i;
    for (i = 0; i < sanp_clip_n; i++) if (sanp_clip[i]) FreeVec(sanp_clip[i]);
    sanp_clip_n = 0;
}

static void sanp_clip_fill(Object *iconlist, BOOL cut)
{
    struct IconList_Entry *e = (APTR)(IPTR)MUIV_IconList_NextIcon_Start;
    sanp_clip_clear();
    sanp_clip_cut = cut;
    for (;;)
    {
        STRPTR path;
        DoMethod(iconlist, MUIM_IconList_NextIcon, MUIV_IconList_NextIcon_Selected, (IPTR)&e);
        if ((IPTR)e == MUIV_IconList_NextIcon_End) break;
        if (e->type == ST_ROOT || !e->ile_IconEntry) continue;
        path = e->ile_IconEntry->ie_IconNode.ln_Name;
        if (!path || sanp_clip_n >= 64) continue;
        if ((sanp_clip[sanp_clip_n] = AllocVec(strlen(path) + 1, MEMF_CLEAR)) != NULL)
        {
            strcpy(sanp_clip[sanp_clip_n], path);
            sanp_clip_n++;
        }
    }
}

static void sanp_paste_one(CONST_STRPTR src, CONST_STRPTR dir, BOOL cut)
{
    char dst[768], tmp[768], a[800], b[800], cmd[1700], name[256];
    BOOL isdir = sanp_isdir(src);
    int n = 0;

    strncpy(name, FilePart(src), 200); name[200] = 0;
    if (!name[0]) return;
    strcpy(dst, dir); AddPart(dst, name, sizeof(dst));
    if (cut && Stricmp(src, dst) == 0) return;                       /* moving onto itself */
    if (isdir && Strnicmp(dst, src, strlen(src)) == 0) return;       /* folder into itself */
    while (sanp_exists(dst) && n < 50)
    {
        if (n == 0) snprintf(tmp, sizeof(tmp), "Copy of %s", name);
        else        snprintf(tmp, sizeof(tmp), "Copy %d of %s", n + 1, name);
        strcpy(dst, dir); AddPart(dst, tmp, sizeof(dst));
        n++;
    }
    snprintf(a, sizeof(a), "%s.info", src);
    snprintf(b, sizeof(b), "%s.info", dst);
    if (cut && Rename(src, dst))
    {
        if (sanp_exists(a)) Rename(a, b);
        return;
    }
    if (isdir) { BPTR l = CreateDir(dst); if (l) UnLock(l); }
    snprintf(cmd, sizeof(cmd), "C:Copy FROM \"%s\" TO \"%s\" ALL CLONE QUIET", src, dst);
    if (sanp_run(cmd) == 0)
    {
        if (sanp_exists(a))
        {
            snprintf(cmd, sizeof(cmd), "C:Copy FROM \"%s\" TO \"%s\" CLONE QUIET", a, b);
            sanp_run(cmd);
        }
        if (cut)
        {
            snprintf(cmd, sizeof(cmd), "C:Delete \"%s\" ALL FORCE QUIET", src);
            sanp_run(cmd);
            if (sanp_exists(a))
            {
                snprintf(cmd, sizeof(cmd), "C:Delete \"%s\" FORCE QUIET", a);
                sanp_run(cmd);
            }
        }
    }
}

static void sanp_qa_load(void)
{
    BPTR f;
    if (sanp_qa_loaded) return;
    sanp_qa_loaded = TRUE;
    sanp_qa_n = 0;
    if ((f = Open(SANP_QA_FILE, MODE_OLDFILE)))
    {
        char line[SANP_HIST_LEN];
        while (sanp_qa_n < SANP_QA_MAX && FGets(f, line, sizeof(line)))
        {
            int l = strlen(line);
            while (l > 0 && (line[l-1] == '\n' || line[l-1] == '\r')) line[--l] = 0;
            if (l > 0) strcpy(sanp_qa[sanp_qa_n++], line);
        }
        Close(f);
    }
    else
    {
        strcpy(sanp_qa[0], "SYS:");
        sanp_qa_n = 1;
    }
}

static void sanp_qa_save(void)
{
    BPTR f = Open(SANP_QA_FILE, MODE_NEWFILE);
    if (f)
    {
        int i;
        for (i = 0; i < sanp_qa_n; i++) { FPuts(f, sanp_qa[i]); FPuts(f, "\n"); }
        Close(f);
    }
}

static void sanp_qa_refresh(struct panel_ToolBar_DATA *pd)
{
    int i;
    for (i = 0; i < SANP_QA_MAX; i++)
    {
        if (!pd->iwp_QASlot[i]) continue;
        if (i < sanp_qa_n)
        {
            CONST_STRPTR fp = FilePart(sanp_qa[i]);
            SET(pd->iwp_QASlot[i], MUIA_Text_Contents, (IPTR)((fp && fp[0]) ? fp : sanp_qa[i]));
            SET(pd->iwp_QASlot[i], MUIA_ShowMe, TRUE);
        }
        else SET(pd->iwp_QASlot[i], MUIA_ShowMe, FALSE);
    }
}

static void sanp_hist_push(struct panel_ToolBar_DATA *pd, CONST_STRPTR path)
{
    if (!path || !path[0] || pd->iwp_Navigating) return;
    if (pd->iwp_HistCount > 0 && pd->iwp_HistPos >= 0 &&
        strcmp(pd->iwp_Hist[pd->iwp_HistPos], path) == 0) return;
    pd->iwp_HistCount = pd->iwp_HistPos + 1;
    if (pd->iwp_HistCount >= SANP_HIST_MAX)
    {
        int i;
        for (i = 1; i < SANP_HIST_MAX; i++) strcpy(pd->iwp_Hist[i - 1], pd->iwp_Hist[i]);
        pd->iwp_HistCount = SANP_HIST_MAX - 1;
    }
    strncpy(pd->iwp_Hist[pd->iwp_HistCount], path, SANP_HIST_LEN - 1);
    pd->iwp_Hist[pd->iwp_HistCount][SANP_HIST_LEN - 1] = 0;
    pd->iwp_HistPos = pd->iwp_HistCount;
    pd->iwp_HistCount++;
}

static void sanp_hist_go(Object *self, struct panel_ToolBar_DATA *pd, int newpos)
{
    if (newpos < 0 || newpos >= pd->iwp_HistCount) return;
    pd->iwp_HistPos = newpos;
    pd->iwp_Navigating = TRUE;
    SET(self, MUIA_IconWindow_Location, (IPTR)pd->iwp_Hist[newpos]);
    pd->iwp_Navigating = FALSE;
}

#define SANP_HOOK_PROLOG \
    Object *self = (Object *)obj; \
    Class *CLASS = *(Class **)param; \
    struct panel_ToolBar_DATA *pd = NULL; \
    SETUP_ICONWINDOW_INST_DATA; \
    if ((pd = (struct panel_ToolBar_DATA *)data->iwd_TopPanel.iwp_PanelPrivate) == NULL) return; \
    if (pd->iwp_Node.ln_Name != (char *)extension_Name) return;

#define SANP_SNAPSHOT(w) DoMethod((w), MUIM_IconWindow_Snapshot, (IPTR)TRUE)
#define SANP_HOOK(name) AROS_UFH3(void, name, AROS_UFHA(struct Hook *, hook, A0), AROS_UFHA(APTR *, obj, A2), AROS_UFHA(APTR, param, A1))

SANP_HOOK(sanp_HookBack)    { AROS_USERFUNC_INIT SANP_HOOK_PROLOG sanp_hist_go(self, pd, pd->iwp_HistPos - 1); AROS_USERFUNC_EXIT }
SANP_HOOK(sanp_HookFwd)     { AROS_USERFUNC_INIT SANP_HOOK_PROLOG sanp_hist_go(self, pd, pd->iwp_HistPos + 1); AROS_USERFUNC_EXIT }

SANP_HOOK(sanp_HookRefresh)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    if (data->iwd_IconListObj)
    {
        DoMethod(data->iwd_IconListObj, MUIM_IconList_Update);
        DoMethod(data->iwd_IconListObj, MUIM_IconList_Sort);
    }
    SANP_SNAPSHOT(self);
    AROS_USERFUNC_EXIT
}

static void sanp_set_viewmode(Object *self, Class *CLASS, ULONG mode)
{
    SETUP_ICONWINDOW_INST_DATA;
    if (data->iwd_IconListObj)
    {
        ULONG flags = (ULONG)XGET(data->iwd_IconListObj, MUIA_IconList_DisplayFlags);
        ULONG sortf = (ULONG)XGET(data->iwd_IconListObj, MUIA_IconList_SortFlags);
        flags = (flags & ~ICONLIST_DISP_MODE_MASK) | mode;
        SET(data->iwd_IconListObj, MUIA_IconList_SortFlags, sortf | MUIV_IconList_Sort_AutoSort);
        SET(data->iwd_IconListObj, MUIA_IconList_DisplayFlags, flags);
        DoMethod(data->iwd_IconListObj, MUIM_IconList_Sort);
    }
    SANP_SNAPSHOT(self);
}

SANP_HOOK(sanp_HookIcons) { AROS_USERFUNC_INIT SANP_HOOK_PROLOG sanp_set_viewmode(self, CLASS, ICONLIST_DISP_MODEDEFAULT); AROS_USERFUNC_EXIT }
SANP_HOOK(sanp_HookList)  { AROS_USERFUNC_INIT SANP_HOOK_PROLOG sanp_set_viewmode(self, CLASS, ICONLIST_DISP_MODELIST);    AROS_USERFUNC_EXIT }

SANP_HOOK(sanp_HookHidden)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    if (data->iwd_IconListObj)
    {
        ULONG flags = (ULONG)XGET(data->iwd_IconListObj, MUIA_IconList_DisplayFlags);
        if (flags & ICONLIST_DISP_SHOWHIDDEN)
        {
            flags &= ~ICONLIST_DISP_SHOWHIDDEN;
            flags |= ICONLIST_DISP_SHOWINFO;
            if (pd->iwp_HiddenTxt) SET(pd->iwp_HiddenTxt, MUIA_Text_Contents, (IPTR)"Show All");
        }
        else
        {
            flags |= ICONLIST_DISP_SHOWHIDDEN;
            flags &= ~ICONLIST_DISP_SHOWINFO;
            if (pd->iwp_HiddenTxt) SET(pd->iwp_HiddenTxt, MUIA_Text_Contents, (IPTR)"Hide Extra");
        }
        SET(data->iwd_IconListObj, MUIA_IconList_DisplayFlags, flags);
        DoMethod(data->iwd_IconListObj, MUIM_IconList_Update);
        DoMethod(data->iwd_IconListObj, MUIM_IconList_Sort);
    }
    SANP_SNAPSHOT(self);
    AROS_USERFUNC_EXIT
}

SANP_HOOK(sanp_HookSearch)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    {
        STRPTR text = NULL;
        char   buf[1100];
        GET(pd->iwp_SearchObj, MUIA_String_Contents, &text);
        snprintf(buf, sizeof(buf), "%s|%s", data->iwd_DirectoryPath, text ? (char *)text : "");
        SetVar("SYS/Wanderer/sanp_search", buf, -1, GVF_GLOBAL_ONLY);
        if (data->iwd_IconListObj)
        {
            DoMethod(data->iwd_IconListObj, MUIM_IconList_Update);
            DoMethod(data->iwd_IconListObj, MUIM_IconList_Sort);
        }
    }
    AROS_USERFUNC_EXIT
}

SANP_HOOK(sanp_HookCopy) { AROS_USERFUNC_INIT SANP_HOOK_PROLOG if (data->iwd_IconListObj) sanp_clip_fill(data->iwd_IconListObj, FALSE); AROS_USERFUNC_EXIT }
SANP_HOOK(sanp_HookCut)  { AROS_USERFUNC_INIT SANP_HOOK_PROLOG if (data->iwd_IconListObj) sanp_clip_fill(data->iwd_IconListObj, TRUE);  AROS_USERFUNC_EXIT }

SANP_HOOK(sanp_HookPaste)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    if (sanp_clip_n > 0 && data->iwd_DirectoryPath && data->iwd_DirectoryPath[0])
    {
        int i;
        for (i = 0; i < sanp_clip_n; i++) sanp_paste_one(sanp_clip[i], data->iwd_DirectoryPath, sanp_clip_cut);
        if (sanp_clip_cut) sanp_clip_clear();
        if (data->iwd_IconListObj)
        {
            DoMethod(data->iwd_IconListObj, MUIM_IconList_Update);
            DoMethod(data->iwd_IconListObj, MUIM_IconList_Sort);
        }
    }
    AROS_USERFUNC_EXIT
}

/* "To Desktop" = Wanderer's own Leave Out: the selected icons also appear on the Workbench desktop */
SANP_HOOK(sanp_HookDesktop) { AROS_USERFUNC_INIT SANP_HOOK_PROLOG sanp_leaveout_refresh(); AROS_USERFUNC_EXIT }

SANP_HOOK(sanp_HookQA)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    {
        int i = (int)(IPTR)hook->h_Data;
        if (i >= 0 && i < sanp_qa_n) SET(self, MUIA_IconWindow_Location, (IPTR)sanp_qa[i]);
    }
    AROS_USERFUNC_EXIT
}

SANP_HOOK(sanp_HookQAAdd)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    {
        int i;
        CONST_STRPTR cur = data->iwd_DirectoryPath;
        if (cur && cur[0] && sanp_qa_n < SANP_QA_MAX)
        {
            for (i = 0; i < sanp_qa_n; i++) if (Stricmp(sanp_qa[i], cur) == 0) break;
            if (i == sanp_qa_n)
            {
                strncpy(sanp_qa[sanp_qa_n], cur, SANP_HIST_LEN - 1);
                sanp_qa[sanp_qa_n][SANP_HIST_LEN - 1] = 0;
                sanp_qa_n++;
                sanp_qa_save();
                sanp_qa_refresh(pd);
            }
        }
    }
    AROS_USERFUNC_EXIT
}

SANP_HOOK(sanp_HookQARem)
{
    AROS_USERFUNC_INIT
    SANP_HOOK_PROLOG
    {
        int i, j;
        CONST_STRPTR cur = data->iwd_DirectoryPath;
        for (i = 0; cur && i < sanp_qa_n; i++)
        {
            if (Stricmp(sanp_qa[i], cur) == 0)
            {
                for (j = i + 1; j < sanp_qa_n; j++) strcpy(sanp_qa[j - 1], sanp_qa[j]);
                sanp_qa_n--;
                sanp_qa_save();
                sanp_qa_refresh(pd);
                break;
            }
        }
    }
    AROS_USERFUNC_EXIT
}

@@SANP_EMBED@@
/* big framed button: picture on top, plain-English label below, tooltip on hover */
static Object *sanp_MakeBtn(CONST_STRPTR label, CONST_STRPTR imgfile, CONST_STRPTR tip, Object **txtout)
{
    char path[256];
    BPTR l;
    Object *img = NULL, *txt, *grp;
    /* the pictures are built into Wanderer: written to RAM:SanpImg the first time, so no install step can miss them */
    snprintf(path, sizeof(path), "RAM:SanpImg/%s", imgfile);
    if (!(l = Lock(path, SHARED_LOCK)))
    {
        const struct sanp_img *si;
        BPTR dl = CreateDir("RAM:SanpImg");
        if (dl) UnLock(dl);
        for (si = sanp_imgs; si->name; si++)
            if (strcmp(si->name, imgfile) == 0)
            {
                BPTR f = Open(path, MODE_NEWFILE);
                if (f) { Write(f, (APTR)si->data, si->len); Close(f); }
                break;
            }
        l = Lock(path, SHARED_LOCK);
    }
    if (l)
    {
        UnLock(l);
        img = MUI_NewObject(MUIC_Dtpic, MUIA_Dtpic_Name, (IPTR)path, MUIA_Frame, MUIV_Frame_None,
                            MUIA_FixWidth, 40, MUIA_FixHeight, 40, TAG_DONE);
    }
    txt = MUI_NewObject(MUIC_Text, MUIA_Font, MUIV_Font_Tiny, MUIA_Text_PreParse, (IPTR)"\33c",
                        MUIA_Text_Contents, (IPTR)label, TAG_DONE);
    if (txtout) *txtout = txt;
    grp = MUI_NewObject(MUIC_Group,
            MUIA_Group_Horiz, FALSE, MUIA_Group_Spacing, 1,
            MUIA_Frame, MUIV_Frame_Button, MUIA_Background, MUII_ButtonBack,
            MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_CycleChain, 1,
            MUIA_ShortHelp, (IPTR)tip,
            MUIA_InnerLeft, 6, MUIA_InnerRight, 6, MUIA_InnerTop, 3, MUIA_InnerBottom, 3,
            MUIA_HorizWeight, 0,
            img ? Child : TAG_IGNORE, (IPTR)img,
            Child, (IPTR)txt,
        TAG_DONE);
    return grp;
}

static Object *sanp_TextBtn(CONST_STRPTR label, CONST_STRPTR tip)
{
    Object *o = MUI_MakeObject(MUIO_Button, (IPTR)label);
    if (o) { SET(o, MUIA_ShortHelp, (IPTR)tip); SET(o, MUIA_CycleChain, 1); }
    return o;
}

#define SANP_NOTIFY(obj, hookfield, fn) \
    pd->hookfield.h_Entry = (HOOKFUNC)fn; \
    DoMethod(obj, MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)self, 3, MUIM_CallHook, &pd->hookfield, (IPTR)CLASS)

/* Quick Access bar along the bottom of the window */
static void sanp_QA_Init(Class *CLASS, Object *self, struct IconWindow_DATA *data, struct panel_ToolBar_DATA *pd)
{
    Object *bar, *add, *rem, *slot[SANP_QA_MAX];
    int i;
    if (!data->iwd_BottomPanel.iwp_PanelGroupObj) return;
    sanp_qa_load();
    for (i = 0; i < SANP_QA_MAX; i++)
    {
        slot[i] = MUI_MakeObject(MUIO_Button, (IPTR)"-");
        if (slot[i]) { SET(slot[i], MUIA_ShowMe, FALSE); SET(slot[i], MUIA_CycleChain, 1); SET(slot[i], MUIA_ShortHelp, (IPTR)"Go to this folder"); }
        pd->iwp_QASlot[i] = slot[i];
    }
    add = sanp_TextBtn("+ Add This Folder", "Put the folder you are looking at into Quick Access");
    rem = sanp_TextBtn("- Remove", "Take the folder you are looking at out of Quick Access");
    bar = MUI_NewObject(MUIC_Group,
        MUIA_InnerLeft, 0, MUIA_InnerRight, 0, MUIA_InnerTop, 0, MUIA_InnerBottom, 0, MUIA_Frame, MUIV_Frame_None,
        Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_InnerLeft, 0, MUIA_InnerRight, 0,
                MUIA_InnerTop, 0, MUIA_InnerBottom, 0, MUIA_Group_Spacing, 0, MUIA_FixHeight, 1,
                MUIA_Frame, MUIV_Frame_None, MUIA_Background, MUII_SHADOW,
                Child, (IPTR)MUI_NewObject(MUIC_Rectangle, MUIA_Frame, MUIV_Frame_None, TAG_DONE),
            TAG_DONE),
        Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE,
                MUIA_InnerLeft, 4, MUIA_InnerRight, 4, MUIA_InnerTop, 3, MUIA_InnerBottom, 3, MUIA_Frame, MUIV_Frame_None,
                Child, (IPTR)MUI_NewObject(MUIC_Text, MUIA_Text_Contents, (IPTR)"Quick Access:", MUIA_Weight, 0, TAG_DONE),
                Child, (IPTR)slot[0], Child, (IPTR)slot[1], Child, (IPTR)slot[2], Child, (IPTR)slot[3],
                Child, (IPTR)slot[4], Child, (IPTR)slot[5], Child, (IPTR)slot[6], Child, (IPTR)slot[7],
                Child, (IPTR)MUI_NewObject(MUIC_Rectangle, MUIA_Weight, 100, MUIA_Frame, MUIV_Frame_None, TAG_DONE),
                Child, (IPTR)add, Child, (IPTR)rem,
            TAG_DONE),
        TAG_DONE);
    if (!bar) return;
    if (DoMethod(data->iwd_BottomPanel.iwp_PanelGroupObj, MUIM_Group_InitChange))
    {
        DoMethod(data->iwd_BottomPanel.iwp_PanelGroupObj, OM_ADDMEMBER, (IPTR)bar);
        if (data->iwd_BottomPanel.iwp_PanelGroupSpacerObj)
        {
            DoMethod(data->iwd_BottomPanel.iwp_PanelGroupObj, OM_REMMEMBER, (IPTR)data->iwd_BottomPanel.iwp_PanelGroupSpacerObj);
            data->iwd_BottomPanel.iwp_PanelGroupSpacerObj = NULL;
        }
        DoMethod(data->iwd_BottomPanel.iwp_PanelGroupObj, MUIM_Group_ExitChange);
    }
    for (i = 0; i < SANP_QA_MAX; i++)
    {
        if (!slot[i]) continue;
        pd->iwp_Hook_QA[i].h_Entry = (HOOKFUNC)sanp_HookQA;
        pd->iwp_Hook_QA[i].h_Data  = (APTR)(IPTR)i;
        DoMethod(slot[i], MUIM_Notify, MUIA_Pressed, FALSE, (IPTR)self, 3, MUIM_CallHook, &pd->iwp_Hook_QA[i], (IPTR)CLASS);
    }
    SANP_NOTIFY(add, iwp_Hook_QAAdd, sanp_HookQAAdd);
    SANP_NOTIFY(rem, iwp_Hook_QARem, sanp_HookQARem);
    sanp_qa_refresh(pd);
}
/* used by the right-click menu (wanderer.c): op 0 = copy, 1 = cut, 2 = paste into the window's folder */
void sanp_clipboard_op(Object *window, int op)
{
    Object *il;
    STRPTR dir;
    if (!window) return;
    il  = (Object *)XGET(window, MUIA_IconWindow_IconList);
    dir = (STRPTR)XGET(window, MUIA_IconWindow_Location);
    if (!il) return;
    if (op == 0 || op == 1) sanp_clip_fill(il, op == 1);
    else if (sanp_clip_n > 0 && dir && dir[0])
    {
        int i;
        for (i = 0; i < sanp_clip_n; i++) sanp_paste_one(sanp_clip[i], dir, sanp_clip_cut);
        if (sanp_clip_cut) sanp_clip_clear();
        DoMethod(il, MUIM_IconList_Update);
        DoMethod(il, MUIM_IconList_Sort);
    }
}
/*** end SANP_TOOLBAR helpers ************************************************/

'''
rep("#define TOOLBAR_PREFSSIZE     1024", HOOKS + "#define TOOLBAR_PREFSSIZE     1024")

rep("""                                        *panelToolBar_StringLocation = NULL;

    struct panel_ToolBar_DATA           *panelToolBarPrivate = NULL;

    if (!(!(data->iwd_Flags & IWDFLAG_ISROOT)""", """                                        *panelToolBar_StringLocation = NULL;
    Object                              *sanp_BtnBack = NULL, *sanp_BtnFwd = NULL, *sanp_BtnRefresh = NULL,
                                        *sanp_BtnIcons = NULL, *sanp_BtnList = NULL, *sanp_BtnHidden = NULL,
                                        *sanp_BtnCopy = NULL, *sanp_BtnCut = NULL, *sanp_BtnPaste = NULL,
                                        *sanp_BtnDesktop = NULL, *sanp_Search = NULL, *sanp_HiddenTxt = NULL;

    struct panel_ToolBar_DATA           *panelToolBarPrivate = NULL;

    if (!(!(data->iwd_Flags & IWDFLAG_ISROOT)""")

# replace the whole panel construction
a = s.index('        /* Create the "ToolBar" panel object .. */')
b = s.index('        /* Got a toolbarpanel?')
NEWPANEL = r'''        /* SANP_TOOLBAR: big framed buttons, two rows */
        sanp_BtnBack    = sanp_MakeBtn("Back",      "Back.png",    "Go back to the folder you were in before", NULL);
        sanp_BtnFwd     = sanp_MakeBtn("Forward",   "Forward.png", "Go forward again", NULL);
        panelToolBar_ButtonDirUp
                        = sanp_MakeBtn("Up",        "Up.png",      "Go to the folder that contains this one", NULL);
        sanp_BtnRefresh = sanp_MakeBtn("Refresh",   "Refresh.png", "Reload this folder", NULL);
        sanp_BtnCopy    = sanp_MakeBtn("Copy",      "Copy.png",    "Copy the selected icons (then open a folder and press Paste)", NULL);
        sanp_BtnCut     = sanp_MakeBtn("Cut",       "Cut.png",     "Move the selected icons (then open a folder and press Paste)", NULL);
        sanp_BtnPaste   = sanp_MakeBtn("Paste",     "Paste.png",   "Put the copied or cut icons into this folder", NULL);
        sanp_BtnDesktop = sanp_MakeBtn("To Desktop","Desktop.png", "Also show the selected icons on the desktop", NULL);
        sanp_BtnIcons   = sanp_MakeBtn("Icons",     "Icons.png",   "Show big icons", NULL);
        sanp_BtnList    = sanp_MakeBtn("List",      "List.png",    "Show a list with sizes and dates", NULL);
        sanp_BtnHidden  = sanp_MakeBtn("Show All",  "Hidden.png",  "Show or hide files that have no icon, and hidden files", &sanp_HiddenTxt);
        sanp_Search     = MUI_NewObject(MUIC_String, MUIA_String_Contents, (IPTR)"", MUIA_CycleChain, 1,
                                        MUIA_Frame, MUIV_Frame_String, MUIA_ShortHelp, (IPTR)"Type here to find files in this folder", TAG_DONE);

        panel_ToolBar = MUI_NewObject(MUIC_Group,
            MUIA_InnerLeft,(0), MUIA_InnerRight,(0), MUIA_InnerTop,(0), MUIA_InnerBottom,(0),
            MUIA_Frame, MUIV_Frame_None,
            Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE,
                MUIA_InnerLeft,(4), MUIA_InnerRight,(4), MUIA_InnerTop,(4), MUIA_InnerBottom,(2),
                MUIA_Frame, MUIV_Frame_None, MUIA_Weight, 100,
                Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_InnerLeft,(0), MUIA_InnerRight,(6),
                    MUIA_InnerTop,(0), MUIA_InnerBottom,(0), MUIA_HorizWeight, 0,
                    Child, (IPTR)sanp_BtnBack, Child, (IPTR)sanp_BtnFwd,
                    Child, (IPTR)panelToolBar_ButtonDirUp, Child, (IPTR)sanp_BtnRefresh,
                TAG_DONE),
                Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_InnerLeft,(0), MUIA_InnerRight,(0),
                    MUIA_InnerTop,(0), MUIA_InnerBottom,(0), MUIA_Weight, 100,
                    Child, (IPTR)( panelToolBar_StringLocation = MUI_NewObject(MUIC_String,
                        MUIA_String_Contents, (IPTR)"", MUIA_CycleChain, 1, MUIA_Frame, MUIV_Frame_String,
                    TAG_DONE) ),
                TAG_DONE),
                Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE, MUIA_InnerLeft,(6), MUIA_InnerRight,(0),
                    MUIA_InnerTop,(0), MUIA_InnerBottom,(0), MUIA_Weight, 40,
                    Child, (IPTR)sanp_Search,
                TAG_DONE),
            TAG_DONE),
            Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE,
                MUIA_InnerLeft,(4), MUIA_InnerRight,(4), MUIA_InnerTop,(2), MUIA_InnerBottom,(4),
                MUIA_Frame, MUIV_Frame_None,
                Child, (IPTR)sanp_BtnCopy, Child, (IPTR)sanp_BtnCut, Child, (IPTR)sanp_BtnPaste, Child, (IPTR)sanp_BtnDesktop,
                Child, (IPTR)MUI_NewObject(MUIC_Rectangle, MUIA_Weight, 100, MUIA_Frame, MUIV_Frame_None, TAG_DONE),
                Child, (IPTR)sanp_BtnIcons, Child, (IPTR)sanp_BtnList, Child, (IPTR)sanp_BtnHidden,
            TAG_DONE),
            Child, (IPTR)MUI_NewObject(MUIC_Group, MUIA_Group_Horiz, TRUE,
                MUIA_InnerLeft,(0), MUIA_InnerRight,(0), MUIA_InnerTop,(0), MUIA_InnerBottom,(0),
                MUIA_Group_Spacing, 0, MUIA_FixHeight, 1, MUIA_Frame, MUIV_Frame_None, MUIA_Background, MUII_SHADOW,
                Child, (IPTR)MUI_NewObject(MUIC_Rectangle, MUIA_Frame, MUIV_Frame_None, TAG_DONE),
            TAG_DONE),
        TAG_DONE);

'''
s = s[:a] + NEWPANEL + s[b:]

# keep the framed look of the Up button (original code flattened it)
rep("            SET(panelToolBar_ButtonDirUp, MUIA_Background, XGET( panel_ToolBar, MUIA_Background ) );\n", "")
rep("            SET(panelToolBar_ButtonDirUp, MUIA_Frame, MUIV_Frame_None );\n", "")

rep("""                panelToolBarPrivate->iwp_ToolBar_LocationStringObj = panelToolBar_StringLocation;""",
"""                {   /* SANP_TOOLBAR: hooks + notifications */
                    struct panel_ToolBar_DATA *pd = panelToolBarPrivate;
                    pd->iwp_SearchObj = sanp_Search;
                    pd->iwp_HiddenTxt = sanp_HiddenTxt;
                    pd->iwp_HistPos = -1;
                    SANP_NOTIFY(sanp_BtnBack,    iwp_Hook_Back,    sanp_HookBack);
                    SANP_NOTIFY(sanp_BtnFwd,     iwp_Hook_Fwd,     sanp_HookFwd);
                    SANP_NOTIFY(sanp_BtnRefresh, iwp_Hook_Refresh, sanp_HookRefresh);
                    SANP_NOTIFY(sanp_BtnIcons,   iwp_Hook_Icons,   sanp_HookIcons);
                    SANP_NOTIFY(sanp_BtnList,    iwp_Hook_List,    sanp_HookList);
                    SANP_NOTIFY(sanp_BtnHidden,  iwp_Hook_Hidden,  sanp_HookHidden);
                    SANP_NOTIFY(sanp_BtnCopy,    iwp_Hook_Copy,    sanp_HookCopy);
                    SANP_NOTIFY(sanp_BtnCut,     iwp_Hook_Cut,     sanp_HookCut);
                    SANP_NOTIFY(sanp_BtnPaste,   iwp_Hook_Paste,   sanp_HookPaste);
                    SANP_NOTIFY(sanp_BtnDesktop, iwp_Hook_Desktop, sanp_HookDesktop);
                    pd->iwp_Hook_Search.h_Entry = (HOOKFUNC)sanp_HookSearch;
                    DoMethod(sanp_Search, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, (IPTR)self, 3, MUIM_CallHook, &pd->iwp_Hook_Search, (IPTR)CLASS);
                    if (data->iwd_IconListObj)
                        SET(data->iwd_IconListObj, MUIA_IconList_SortFlags,
                            (ULONG)XGET(data->iwd_IconListObj, MUIA_IconList_SortFlags) | MUIV_IconList_Sort_AutoSort);
                    sanp_hist_push(pd, (CONST_STRPTR)XGET(data->iwd_IconListObj, MUIA_IconDrawerList_Drawer));
                    sanp_QA_Init(CLASS, self, data, pd);
                }

                panelToolBarPrivate->iwp_ToolBar_LocationStringObj = panelToolBar_StringLocation;""")

rep("""                SET(panelToolBarPrivate->iwp_ToolBar_LocationStringObj, MUIA_String_Contents, (IPTR)data->iwd_DirectoryPath);
""", """                SET(panelToolBarPrivate->iwp_ToolBar_LocationStringObj, MUIA_String_Contents, (IPTR)data->iwd_DirectoryPath);
                sanp_hist_push(panelToolBarPrivate, data->iwd_DirectoryPath); /* SANP_TOOLBAR */
""")
import os, glob
_here = os.path.dirname(os.path.abspath(__file__))
_arr, _tab = [], []
for _f in sorted(glob.glob(_here + '/Images/*.png')):
    _n = os.path.basename(_f); _d = open(_f, 'rb').read(); _id = 'sanp_img_' + _n[:-4]
    _arr.append('static const unsigned char %s[] = {%s};' % (_id, ','.join(str(b) for b in _d)))
    _tab.append('    { "%s", %s, %d },' % (_n, _id, len(_d)))
_emb = ('/* SANP built-in toolbar pictures */\n' + '\n'.join(_arr) +
        '\nstruct sanp_img { const char *name; const unsigned char *data; unsigned long len; };\n'
        'static const struct sanp_img sanp_imgs[] = {\n' + '\n'.join(_tab) + '\n    { NULL, NULL, 0 }\n};\n\n')
if '@@SANP_EMBED@@' not in s:
    print("PATCH FAILED: embed marker"); sys.exit(1)
s = s.replace('@@SANP_EMBED@@\n', _emb)
open(p, 'w').write(s)
print("patched OK:", p)

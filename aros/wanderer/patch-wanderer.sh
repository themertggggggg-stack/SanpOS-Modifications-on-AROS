#!/bin/bash
# Patches ONLY Wanderer (Directory Surfer as default browser + the SanpOS right-click menu), builds it and writes a small ADD-ON ISO.   Usage: bash sanpos-update-wb.sh      (no arguments)
# In SanpOS:  mount the ISO, Execute SANPWB:InstallWB, reboot, then Surfer > gear > "Use Directory Surfer as the default file browser".
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC=~/arosbuilds/AROS
BUILD=~/arosbuilds/core-pc-x86_64; BIN=$BUILD/bin/pc-x86_64/AROS
OUT=/mnt/c/Users/theme/Desktop/SanpWBUpdate_$(date +%H%M%S).iso

cat > /tmp/patch_wanderer.py <<'PYEOF'
import sys
f = sys.argv[1]
s = open(f, newline='').read()
if 'Sanp_OpenInSurfer' in s:
    print("already patched"); sys.exit(0)
def sub(s, a, b):
    if s.count(a) != 1:
        print("ANCHOR NOT FOUND (%d): %s" % (s.count(a), a[:60])); sys.exit(1)
    return s.replace(a, b)
helper = r'''
/* ---- SanpOS: Directory Surfer as the default file browser (ENV:SanpOS/DefaultBrowser starts with "D") ---- */
#include <dos/dostags.h>
#include <dos/var.h>
static BOOL Sanp_OpenInSurfer(CONST_STRPTR path)
{
    char var[16], cmd[700];
    BPTR l, nin, nout;
    LONG r;

    if (!path || !path[0])
        return FALSE;
    if (GetVar("SanpOS/DefaultBrowser", var, sizeof(var), GVF_GLOBAL_ONLY) <= 0 || (var[0] != 'D' && var[0] != 'd'))
        return FALSE;
    {
        static const char * const cand[] = {
            "SanpOS:Programs/DirectorySurfer/DirectorySurfer",
            "SYS:Programs/DirectorySurfer/DirectorySurfer",
            "SanpOS:Programs/DirectorySurfer",
            "SYS:Tools/DirectorySurfer", NULL };
        const char *exe = NULL;
        int i;
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);

        for (i = 0; cand[i] && !exe; i++)
        {
            if ((l = Lock(cand[i], ACCESS_READ)))
            {
                /* must be a file, not the drawer */
                if (fib && Examine(l, fib) && fib->fib_DirEntryType < 0)
                    exe = cand[i];
                UnLock(l);
            }
        }
        if (fib) FreeDosObject(DOS_FIB, fib);
        if (!exe)
            return FALSE;
        if (strlen(path) > 600)
            return FALSE;
        snprintf(cmd, sizeof(cmd), "\"%s\" \"%s\"", exe, path);
    }
    nin = Open("NIL:", MODE_OLDFILE);
    nout = Open("NIL:", MODE_NEWFILE);
    r = SystemTags(cmd, SYS_Asynch, TRUE, SYS_Input, (IPTR)nin, SYS_Output, (IPTR)nout, NP_StackSize, 65536, TAG_DONE);
    if (r == -1)
    {
        if (nin) Close(nin);
        if (nout) Close(nout);
        return FALSE;
    }
    return TRUE;
}
/* ---- end SanpOS ---- */
'''
s = sub(s, '#include "version.h"\n', '#include "version.h"\n' + helper)
# 1) double-click on a drawer / volume / linked drawer
s = sub(s, '        if  ((ent->type == ST_ROOT) || (ent->type == ST_USERDIR) || (ent->type == ST_LINKDIR))\n        {\n',
 '''        if (((ent->type == ST_ROOT) || (ent->type == ST_USERDIR) || (ent->type == ST_LINKDIR)) &&
            Sanp_OpenInSurfer(ent->ile_IconEntry->ie_IconNode.ln_Name))
        {
            FreeVec(windowTitle);
            return;
        }

        if  ((ent->type == ST_ROOT) || (ent->type == ST_USERDIR) || (ent->type == ST_LINKDIR))
        {
''')
# 2) every other way of opening a drawer window (menus, Open Parent, WBHM open)
s = sub(s, 'D(bug("[Wanderer]: %s()\\n", __func__));\n\n    if ((isWorkbenchWindow = (message->drawer == NULL ? TRUE : FALSE)))',
 'D(bug("[Wanderer]: %s()\\n", __func__));\n\n    if (message->drawer != NULL && Sanp_OpenInSurfer((CONST_STRPTR)message->drawer))\n        return NULL;\n\n    if ((isWorkbenchWindow = (message->drawer == NULL ? TRUE : FALSE)))')
open(f, 'w', newline='').write(s)
print("patched")
PYEOF
cat > /tmp/patch_ctx.py <<'PYEOF'
import sys, os
d = sys.argv[1]            # .../workbench/system/Wanderer
code = open(sys.argv[2]).read()

def rd(n): return open(os.path.join(d, n), newline='').read()
def wr(n, s): open(os.path.join(d, n), 'w', newline='').write(s)
def sub(s, a, b, what):
    if s.count(a) != 1:
        print("ANCHOR NOT FOUND (%d): %s [%s]" % (s.count(a), what, a[:70])); sys.exit(1)
    return s.replace(a, b)

# ---------- wanderer.c ----------
s = rd('wanderer.c')
if 'Sanp_ContextBuild' not in s:
    s = sub(s, '///Wanderer__Func_CreateWandererIntuitionMenu()\n', code + '///Wanderer__Func_CreateWandererIntuitionMenu()\n', 'ins code')
    # no screen menu on icon windows any more
    s = sub(s, '                MUIA_Window_Menustrip,                (IPTR) _NewWandDrawerMenu__menustrip,\n', '', 'strip')
    wr('wanderer.c', s)

# ---------- iconwindow_iconlist.h : two more methods for each class macro ----------
h = rd('iconwindow_iconlist.h')
if 'm10_dl' not in h:
    a = h.index('#define ICONWINDOWICONDRAWERLIST_CUSTOMCLASS')
    b = h.index('#define ICONWINDOWICONVOLUMELIST_CUSTOMCLASS')
    c = h.index('#define ICONWINDOWICONNETWORKBROWSERLIST_CUSTOMCLASS')
    dl, vl = h[a:b], h[b:c]
    dl = sub(dl, 'm9, m9_msg_type)                          \\\n',
                 'm9, m9_msg_type,                          \\\n                           m10_dl, m10_dl_msg_type,                  \\\n                           m11_dl, m11_dl_msg_type)                  \\\n', 'dl params')
    dl = sub(dl, '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m9, m9, m9_msg_type);    \\\n',
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m9, m9, m9_msg_type);    \\\n'
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m10_dl, m10_dl, m10_dl_msg_type); \\\n'
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m11_dl, m11_dl, m11_dl_msg_type); \\\n', 'dl methods')
    vl = sub(vl, 'm14, m14_msg_type)                        \\\n',
                 'm14, m14_msg_type,                        \\\n                           m15_vl, m15_vl_msg_type,                  \\\n                           m16_vl, m16_vl_msg_type)                  \\\n', 'vl params')
    vl = sub(vl, '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m14, m14, m14_msg_type); \\\n',
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m14, m14, m14_msg_type); \\\n'
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m15_vl, m15_vl, m15_vl_msg_type); \\\n'
                 '    __ZUNE_CUSTOMCLASS_METHOD(name ## __ ## m16_vl, m16_vl, m16_vl_msg_type); \\\n', 'vl methods')
    wr('iconwindow_iconlist.h', h[:a] + dl + vl + h[c:])

wrap = r'''
/* ---- SanpOS custom right-click menu glue ---- */
struct SanpCtxBuild  { ULONG MethodID; LONG mx; LONG my; };
struct SanpCtxChoice { ULONG MethodID; Object *item; };
extern Object *Sanp_ContextBuild(Class *cl, Object *self, LONG mx, LONG my);
extern void Sanp_ContextChoice(Object *self, Object *item);
IPTR %(N)s__MUIM_ContextMenuBuild(Class *CLASS, Object *self, struct SanpCtxBuild *message)
{
    return (IPTR)Sanp_ContextBuild(CLASS, self, message->mx, message->my);
}
IPTR %(N)s__MUIM_ContextMenuChoice(Class *CLASS, Object *self, struct SanpCtxChoice *message)
{
    Sanp_ContextChoice(self, message->item);
    return 0;
}
/* ---- end SanpOS glue ---- */

'''

# ---------- drawer list ----------
s = rd('iconwindow_drawerlist.c')
if 'Sanp_ContextBuild' not in s:
    s = sub(s, 'ICONWINDOWICONDRAWERLIST_CUSTOMCLASS\n(', wrap % {'N': 'IconWindowDrawerList'} + 'ICONWINDOWICONDRAWERLIST_CUSTOMCLASS\n(', 'dl glue')
    s = sub(s, '    MUIM_IconWindowIconList_RateLimitRefresh,       Msg\n);',
               '    MUIM_IconWindowIconList_RateLimitRefresh,       Msg,\n    MUIM_ContextMenuBuild,                          struct SanpCtxBuild *,\n    MUIM_ContextMenuChoice,                         struct SanpCtxChoice *\n);', 'dl macro')
    s = sub(s, '        MUIA_CycleChain, 1,\n', '        MUIA_CycleChain, 1,\n        MUIA_ContextMenu, (IPTR)TRUE,\n', 'dl tag')
    wr('iconwindow_drawerlist.c', s)

# ---------- volume list (desktop) ----------
s = rd('iconwindow_volumelist.c')
if 'Sanp_ContextBuild' not in s:
    s = sub(s, 'ICONWINDOWICONVOLUMELIST_CUSTOMCLASS\n(', wrap % {'N': 'IconWindowVolumeList'} + 'ICONWINDOWICONVOLUMELIST_CUSTOMCLASS\n(', 'vl glue')
    s = sub(s, '    MUIM_IconList_DrawEntryLabel, struct MUIP_IconList_DrawEntryLabel *\n);',
               '    MUIM_IconList_DrawEntryLabel, struct MUIP_IconList_DrawEntryLabel *,\n    MUIM_ContextMenuBuild,      struct SanpCtxBuild *,\n    MUIM_ContextMenuChoice,     struct SanpCtxChoice *\n);', 'vl macro')
    s = sub(s, '        MUIA_CycleChain, 1,\n', '        MUIA_CycleChain, 1,\n        MUIA_ContextMenu, (IPTR)TRUE,\n', 'vl tag')
    wr('iconwindow_volumelist.c', s)
print("context menu patched")
PYEOF
cat > /tmp/ctx_code.c <<'CEOF'
/* ---- SanpOS: custom icon right-click menu (replaces the Wanderer screen menu) ---- */
enum { SCM_EXECUTE = 1, SCM_EXECWITH, SCM_CUT, SCM_COPY, SCM_PASTE, SCM_PUTSHORT,
       SCM_INFO, SCM_SNAP, SCM_ERASE, SCM_REMSHORT, SCM_RENAME, SCM_OPENCLI, SCM_COUNT };

static Object *sanp_ctx_strip = NULL;
static Object *sanp_ctx_items[SCM_COUNT + 1];
static struct { ULONG mode; ULONG count; STRPTR *paths; } sanp_clip = { 0, 0, NULL };

struct Sanp_Sel
{
    ULONG n, drawers, files, roots, links, apps;
    struct IconList_Entry *first;
};

static STRPTR Sanp_Dup(CONST_STRPTR s)
{
    STRPTR d = AllocVec(strlen(s) + 1, MEMF_CLEAR | MEMF_PUBLIC);
    if (d) strcpy(d, s);
    return d;
}

static void Sanp_GetSel(Object *il, struct Sanp_Sel *s)
{
    struct IconList_Entry *e = (APTR)(IPTR)MUIV_IconList_NextIcon_Start;

    memset(s, 0, sizeof(*s));
    if (!il) return;
    for (;;)
    {
        DoMethod(il, MUIM_IconList_NextIcon, MUIV_IconList_NextIcon_Selected, (IPTR)&e);
        if ((IPTR)e == MUIV_IconList_NextIcon_End) break;
        if (!s->first) s->first = e;
        s->n++;
        switch (e->type)
        {
            case ST_ROOT:      s->roots++; s->drawers++; break;
            case ST_USERDIR:   s->drawers++; break;
            case ST_LINKDIR:   s->links++; s->drawers++; break;
            case ST_LINKFILE:  s->links++; s->files++; break;
            case ILE_TYPE_APPICON: s->apps++; break;
            default:           s->files++; break;
        }
    }
}

/* Where Paste puts things: the single selected drawer/disk, else the window's own drawer. */
static STRPTR Sanp_PasteTarget(Object *il, struct Sanp_Sel *s)
{
    Object *win = _win(il);
    IPTR isRoot = XGET(win, MUIA_IconWindow_IsRoot);
    STRPTR loc;

    if (s->n == 1 && s->first && (s->first->type == ST_USERDIR || s->first->type == ST_ROOT))
        return Sanp_Dup(s->first->ile_IconEntry->ie_IconNode.ln_Name);
    if (!isRoot)
    {
        loc = (STRPTR)XGET(win, MUIA_IconWindow_Location);
        if (loc && loc[0]) return Sanp_Dup(loc);
    }
    return NULL;
}

static void Sanp_ClipClear(void)
{
    ULONG i;
    for (i = 0; i < sanp_clip.count; i++)
        if (sanp_clip.paths[i]) FreeVec(sanp_clip.paths[i]);
    if (sanp_clip.paths) FreeVec(sanp_clip.paths);
    sanp_clip.paths = NULL; sanp_clip.count = 0; sanp_clip.mode = 0;
}

static void Sanp_ClipSet(Object *il, ULONG mode)
{
    struct Sanp_Sel s;
    struct IconList_Entry *e = (APTR)(IPTR)MUIV_IconList_NextIcon_Start;
    ULONG k = 0;

    Sanp_GetSel(il, &s);
    if (s.n == 0) return;
    Sanp_ClipClear();
    sanp_clip.paths = AllocVec(sizeof(STRPTR) * s.n, MEMF_CLEAR | MEMF_PUBLIC);
    if (!sanp_clip.paths) return;
    for (;;)
    {
        DoMethod(il, MUIM_IconList_NextIcon, MUIV_IconList_NextIcon_Selected, (IPTR)&e);
        if ((IPTR)e == MUIV_IconList_NextIcon_End) break;
        if (e->type == ST_ROOT || e->type == ST_LINKDIR || e->type == ST_LINKFILE || e->type == ILE_TYPE_APPICON)
            continue;
        if (k < s.n && (sanp_clip.paths[k] = Sanp_Dup(e->ile_IconEntry->ie_IconNode.ln_Name)))
            k++;
    }
    sanp_clip.count = k;
    sanp_clip.mode = mode;
}

static void Sanp_DoPaste(Object *il)
{
    struct Sanp_Sel s;
    struct IconList_Drop_Event *ev;
    struct IconList_Drop_SourceEntry *se;
    STRPTR target;
    ULONG i, added = 0;

    if (!sanp_clip.count) return;
    Sanp_GetSel(il, &s);
    if (!(target = Sanp_PasteTarget(il, &s))) return;
    if (!(ev = AllocMem(sizeof(struct IconList_Drop_Event), MEMF_CLEAR | MEMF_PUBLIC)))
    {
        FreeVec(target);
        return;
    }
    NEWLIST(&ev->drop_SourceList);
    for (i = 0; i < sanp_clip.count; i++)
    {
        if (!(se = AllocMem(sizeof(struct IconList_Drop_SourceEntry), MEMF_CLEAR | MEMF_PUBLIC))) continue;
        if (!(se->dropse_Node.ln_Name = Sanp_Dup(sanp_clip.paths[i])))
        {
            FreeMem(se, sizeof(struct IconList_Drop_SourceEntry));
            continue;
        }
        AddTail(&ev->drop_SourceList, &se->dropse_Node);
        added++;
    }
    if (!added)
    {
        FreeVec(target);
        FreeMem(ev, sizeof(struct IconList_Drop_Event));
        return;
    }
    ev->drop_TargetObj  = il;
    ev->drop_SourceObj  = il;
    ev->drop_TargetPath = target;
    ev->drop_Mode       = (sanp_clip.mode == 1) ? DROP_MODE_MOVE : DROP_MODE_COPY;

    if (CreateNewProcTags(NP_Entry, (IPTR)Wanderer__Func_CopyDropEntries,
                          NP_Name, (IPTR)wand_copyprocnamestr,
                          NP_Synchronous, FALSE,
                          NP_UserData, (IPTR)ev,
                          NP_StackSize, 40000,
                          TAG_DONE) == NULL)
    {
        while ((se = (struct IconList_Drop_SourceEntry *)RemTail(&ev->drop_SourceList)))
        {
            FreeVec(se->dropse_Node.ln_Name);
            FreeMem(se, sizeof(struct IconList_Drop_SourceEntry));
        }
        FreeVec(target);
        FreeMem(ev, sizeof(struct IconList_Drop_Event));
        return;
    }
    if (sanp_clip.mode == 1) Sanp_ClipClear();   /* a cut can only be pasted once */
}

static void Sanp_MkItem(ULONG id, CONST_STRPTR title)
{
    sanp_ctx_items[id] = MenuitemObject, MUIA_Menuitem_Title, (IPTR)title, MUIA_UserData, (IPTR)id, End;
}

static void Sanp_BuildStrip(void)
{
    static const struct { ULONG id; CONST_STRPTR title; } tab[] =
    {
        { SCM_EXECUTE,  "Execute" },
        { SCM_EXECWITH, "Execute with..." },
        { SCM_OPENCLI,  "Open in CLine" },
        { 0, NULL },
        { SCM_CUT,      "Cut" },
        { SCM_COPY,     "Copy" },
        { SCM_PASTE,    "Paste" },
        { 0, NULL },
        { SCM_PUTSHORT, "Put shortcut on Workbench" },
        { SCM_REMSHORT, "Remove shortcut from Workbench" },
        { 0, NULL },
        { SCM_INFO,     "Info" },
        { SCM_SNAP,     "Snapshot" },
        { SCM_RENAME,   "Rename" },
        { SCM_ERASE,    "Erase" },
    };
    Object *menu, *it;
    ULONG i;

    sanp_ctx_strip = MenustripObject, End;
    menu = MenuObject, MUIA_Menu_Title, (IPTR)"SanpOS", End;
    if (!sanp_ctx_strip || !menu) return;
    for (i = 0; i < sizeof(tab) / sizeof(tab[0]); i++)
    {
        if (tab[i].id == 0)
            it = MenuitemObject, MUIA_Menuitem_Title, (IPTR)~0, End;
        else
        {
            Sanp_MkItem(tab[i].id, tab[i].title);
            it = sanp_ctx_items[tab[i].id];
        }
        if (it) DoMethod(menu, MUIM_Family_AddTail, (IPTR)it);
    }
    DoMethod(sanp_ctx_strip, MUIM_Family_AddTail, (IPTR)menu);
}

#define SANP_EN(id, cond) do { if (sanp_ctx_items[id]) SetAttrs(sanp_ctx_items[id], MUIA_Menuitem_Enabled, (cond) ? TRUE : FALSE, TAG_DONE); } while (0)

Object *Sanp_ContextBuild(Class *cl, Object *self, LONG mx, LONG my)
{
    struct Sanp_Sel sel;
    struct IntuiMessage im;
    STRPTR pt;
    IPTR isRoot;
    BOOL has, canPaste;

    /* Right-click selects the icon under the pointer (unless several icons are already selected). */
    Sanp_GetSel(self, &sel);
    if (sel.n <= 1)
    {
        memset(&im, 0, sizeof(im));
        im.Class = IDCMP_MOUSEBUTTONS;
        im.Code = SELECTDOWN;
        im.MouseX = mx;
        im.MouseY = my;
        im.IDCMPWindow = _window(self);
        DoSuperMethod(cl, self, MUIM_HandleEvent, (IPTR)&im, 0);
        im.Code = SELECTUP;
        DoSuperMethod(cl, self, MUIM_HandleEvent, (IPTR)&im, 0);
        Sanp_GetSel(self, &sel);
    }

    if (!sanp_ctx_strip) Sanp_BuildStrip();
    if (!sanp_ctx_strip) return NULL;

    isRoot = XGET(_win(self), MUIA_IconWindow_IsRoot);
    has = (sel.n > 0);
    pt = Sanp_PasteTarget(self, &sel);
    canPaste = (pt != NULL) && sanp_clip.count > 0;
    if (pt) FreeVec(pt);

    SANP_EN(SCM_EXECUTE,  has && sel.drawers == 0 && sel.apps == 0);
    SANP_EN(SCM_EXECWITH, has && sel.drawers == 0 && sel.apps == 0);
    SANP_EN(SCM_OPENCLI,  sel.n == 1 && sel.drawers == 1 && !sel.apps);
    SANP_EN(SCM_CUT,      has && !sel.roots && !sel.links && !sel.apps);
    SANP_EN(SCM_COPY,     has && !sel.roots && !sel.links && !sel.apps);
    SANP_EN(SCM_PASTE,    canPaste);
    SANP_EN(SCM_PUTSHORT, has && !isRoot && !sel.roots && !sel.apps);
    SANP_EN(SCM_REMSHORT, has && isRoot && sel.links == sel.n);
    SANP_EN(SCM_INFO,     has);
    SANP_EN(SCM_SNAP,     has);
    SANP_EN(SCM_RENAME,   has && !sel.links && !sel.apps);
    SANP_EN(SCM_ERASE,    has && !sel.roots && !sel.links && !sel.apps);

    return sanp_ctx_strip;
}

static void Sanp_Perform(IPTR *p)
{
    IPTR id = p[0];
    Object *il = (Object *)p[1];
    static IPTR snapTrue = TRUE;
    struct Sanp_Sel sel;

    if (!il) return;
    SET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow, (IPTR)_win(il));

    switch (id)
    {
        case SCM_EXECUTE:  wanderer_menufunc_icon_open(); break;
        case SCM_EXECWITH:
            Sanp_GetSel(il, &sel);
            if (sel.first && sel.first->ile_IconEntry)
            {
                STRPTR name = sel.first->ile_IconEntry->ie_IconNode.ln_Name;
                BPTR l = Lock(name, ACCESS_READ);
                BPTR par = l ? ParentDir(l) : (BPTR)NULL;
                if (l) UnLock(l);
                execute_open_with_command(par, FilePart(name));
                if (par) UnLock(par);
            }
            break;
        case SCM_OPENCLI:
            Sanp_GetSel(il, &sel);
            if (sel.first && sel.first->ile_IconEntry)
            {
                BPTR dl = Lock(sel.first->ile_IconEntry->ie_IconNode.ln_Name, ACCESS_READ);
                if (dl)
                {
                    BPTR nin = Open("NIL:", MODE_OLDFILE), nout = Open("NIL:", MODE_NEWFILE);
                    static const char * const cl_cand[] = { "SanpOS:Programs/CLine", "SYS:Programs/CLine", "SYS:Tools/CLine", NULL };
                    CONST_STRPTR cl_cmd = "NewShell \"CON:0/20/700/350/Shell/CLOSE\"";
                    ULONG ci;
                    for (ci = 0; cl_cand[ci]; ci++)
                    {
                        BPTR cl = Lock(cl_cand[ci], ACCESS_READ);
                        if (cl) { UnLock(cl); cl_cmd = cl_cand[ci]; break; }
                    }
                    if (SystemTags(cl_cmd, SYS_Asynch, TRUE,
                                   SYS_Input, (IPTR)nin, SYS_Output, (IPTR)nout,
                                   NP_CurrentDir, (IPTR)dl, NP_StackSize, 65536, TAG_DONE) == -1)
                    {
                        UnLock(dl);
                        if (nin) Close(nin);
                        if (nout) Close(nout);
                    }
                }
            }
            break;
        case SCM_CUT:      Sanp_ClipSet(il, 1); break;
        case SCM_COPY:     Sanp_ClipSet(il, 2); break;
        case SCM_PASTE:    Sanp_DoPaste(il); break;
        case SCM_PUTSHORT: wanderer_menufunc_icon_leaveout(); break;
        case SCM_INFO:     wanderer_menufunc_icon_information(); break;
        case SCM_SNAP:     wanderer_menufunc_icon_snapshot(&snapTrue); break;
        case SCM_ERASE:    wanderer_menufunc_icon_delete(); break;
        case SCM_REMSHORT: wanderer_menufunc_icon_putaway(); break;
        case SCM_RENAME:   wanderer_menufunc_icon_rename(); break;
    }
}

void Sanp_ContextChoice(Object *self, Object *item)
{
    IPTR id;

    if (!item) return;
    id = XGET(item, MUIA_UserData);
    if (id == 0) return;
    DoMethod(_app(self), MUIM_Application_PushMethod, (IPTR)_app(self), 5, MUIM_CallHook,
             (IPTR)&_WandererIntern_hook_standard, (IPTR)Sanp_Perform, (IPTR)id, (IPTR)self);
}
/* ---- end SanpOS context menu ---- */

CEOF
WD_DIR=$SRC/workbench/system/Wanderer
W=$WD_DIR/wanderer.c
for f in wanderer.c iconwindow_iconlist.h iconwindow_drawerlist.c iconwindow_volumelist.c; do
  [ -f "$WD_DIR/$f.orig_sanp" ] || cp "$WD_DIR/$f" "$WD_DIR/$f.orig_sanp"
done
for f in wanderer.c iconwindow_iconlist.h iconwindow_drawerlist.c iconwindow_volumelist.c; do
  cp "$WD_DIR/$f.orig_sanp" "$WD_DIR/$f"      # always patch from the pristine copy
done
python3 /tmp/patch_wanderer.py "$W" || exit 1
python3 /tmp/patch_ctx.py "$WD_DIR" /tmp/ctx_code.c || exit 1

cd "$BUILD"
for T in workbench-system-wanderer; do
  echo "== make $T"; make $T-quick 2>&1 | tail -6
done
WD="$BIN/System/Wanderer/Wanderer"
[ -f "$WD" ] || { echo "NOT BUILT: $WD"; exit 1; }
[ "$WD" -nt "$W" ] || { echo "Wanderer was not rebuilt (older than wanderer.c) - send me the make output above"; exit 1; }

ST=$(mktemp -d); mkdir -p "$ST/Files/System/Wanderer"
cp "$WD" "$ST/Files/System/Wanderer/"
cat > "$ST/InstallWB" <<'EOF'
.KEY dummy
; Backs up the original Wanderer as Wanderer.sanp_orig (first run only), then installs the new one.
IF NOT EXISTS SYS:System/Wanderer/Wanderer.sanp_orig
  Copy SYS:System/Wanderer/Wanderer SYS:System/Wanderer/Wanderer.sanp_orig
ENDIF
Copy SANPWB:Files/System/Wanderer/Wanderer SYS:System/Wanderer/Wanderer
Echo "Done. Reboot SanpOS."
EOF
xorriso -as mkisofs -V SANPWB -J -r -o "$OUT" "$ST" 2>&1 | tail -2
rm -rf "$ST"; echo; echo "Done: $OUT"

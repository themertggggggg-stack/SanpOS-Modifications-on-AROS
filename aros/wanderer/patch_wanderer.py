#!/usr/bin/env python3
# New right-click (menu) layout for Wanderer: no key-shortcut logo; adds Open With, Cut, Copy, Paste,
# Shortcut on Desktop / Remove Shortcut, Selected Information, View: Icons/List. Apply to ORIGINAL wanderer.c.
import re, sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_MENU' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

# 1. no shortcuts => no key logo in the menus
s = re.sub(r'_\(MSG_MEN_SC_\w+\)', 'NULL', s)

# 2. labels
def relabel(msg, text):
    global s
    s, n = re.subn(r'(\{NM_(?:ITEM|SUB),\s+)_\(%s\)' % msg, r'\1"%s"' % text, s)
    if n == 0: print("PATCH FAILED: label", msg); sys.exit(1)
relabel('MSG_MEN_INFO', 'Selected Information')
relabel('MSG_MEN_LEAVE_OUT', 'Shortcut on Desktop')
relabel('MSG_MEN_PUT_AWAY', 'Remove Shortcut from Desktop')
relabel('MSG_MEN_ICVIEW', 'View as Icons')
relabel('MSG_MEN_DCVIEW', 'View as List')

# 3. drop Snapshot/Unsnapshot (positions are saved automatically now)
s, n = re.subn(r'[ \t]*\{NM_ITEM,[^\n]*MEN_ICON_(?:UN)?SNAPSHOT \},\n', '', s)
if n != 4: print("PATCH FAILED: snapshot items", n); sys.exit(1)

# 4. new items after "Open"
NEW = '''                {NM_ITEM,       "Open With...",         NULL                    , 0                                     , 0, (APTR) MEN_ICON_OPENWITH },
                {NM_ITEM,       NM_BARLABEL },
                {NM_ITEM,       "Cut",                  NULL                    , 0                                     , 0, (APTR) MEN_ICON_CUT },
                {NM_ITEM,       "Copy",                 NULL                    , 0                                     , 0, (APTR) MEN_ICON_COPY },
                {NM_ITEM,       "Paste",                NULL                    , 0                                     , 0, (APTR) MEN_ICON_PASTE },
                {NM_ITEM,       NM_BARLABEL },
'''
s, n = re.subn(r'([ \t]*\{NM_ITEM,\s+_\(MSG_MEN_OPEN\),[^\n]*MEN_ICON_OPEN \},\n)', lambda m: m.group(1) + NEW, s)
if n != 2: print("PATCH FAILED: open item", n); sys.exit(1)

rep1("                                wanderer_menufunc_icon_leaveout, NULL);", "                                sanp_leaveout_refresh, NULL);")
rep1("                                wanderer_menufunc_icon_putaway, NULL);", "                                sanp_putaway_refresh, NULL);")
rep1("    MEN_ICON_EMPTYTRASH\n};", "    MEN_ICON_EMPTYTRASH,\n    MEN_ICON_OPENWITH,   /* SANP_MENU */\n    MEN_ICON_CUT,\n    MEN_ICON_COPY,\n    MEN_ICON_PASTE\n};")
rep1("#include <proto/workbench.h>", "#include <proto/workbench.h>\n#include <proto/asl.h>")

HANDLERS = r'''/* SANP_MENU: new menu actions */
extern void sanp_clipboard_op(Object *window, int op);

void wanderer_menufunc_icon_copy(void)  { sanp_clipboard_op((Object *)XGET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow), 0); }
void wanderer_menufunc_icon_cut(void)   { sanp_clipboard_op((Object *)XGET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow), 1); }
void wanderer_menufunc_icon_paste(void) { sanp_clipboard_op((Object *)XGET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow), 2); }

/* desktop icons: refresh + remember positions right after Leave Out / Put Away */
static void sanp_refresh_desktop(void)
{
    Object *rootwindow = (Object *) XGET(_WandererIntern_AppObj, MUIA_Wanderer_WorkbenchWindow);
    Object *rooticonList = rootwindow ? (Object *) XGET(rootwindow, MUIA_IconWindow_IconList) : NULL;
    if (!rooticonList) return;
    DoMethod(rooticonList, MUIM_IconList_Update);
    DoMethod(rooticonList, MUIM_IconList_Sort);
    DoMethod(rootwindow, MUIM_IconWindow_Snapshot, (IPTR)TRUE);
}
void sanp_leaveout_refresh(void) { wanderer_menufunc_icon_leaveout(); sanp_refresh_desktop(); }
void sanp_putaway_refresh(void)  { wanderer_menufunc_icon_putaway();  sanp_refresh_desktop(); }

void wanderer_menufunc_icon_openwith(void)
{
    Object                *window   = (Object *) XGET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow);
    Object                *iconList = (Object *) XGET(window, MUIA_IconWindow_IconList);
    struct IconList_Entry *entry    = (APTR)(IPTR)MUIV_IconList_NextIcon_Start;
    char                   path[512], dir[512], prog[512];
    struct FileRequester  *fr;

    DoMethod(iconList, MUIM_IconList_NextIcon, MUIV_IconList_NextIcon_Selected, (IPTR)&entry);
    if ((IPTR)entry == MUIV_IconList_NextIcon_End || entry->type == ST_ROOT || !entry->ile_IconEntry ||
        !entry->ile_IconEntry->ie_IconNode.ln_Name)
        return;
    strncpy(path, entry->ile_IconEntry->ie_IconNode.ln_Name, sizeof(path) - 1);
    path[sizeof(path) - 1] = 0;

    if ((fr = AllocAslRequestTags(ASL_FileRequest,
                ASLFR_TitleText, (IPTR)"Open with... choose a program",
                ASLFR_InitialDrawer, (IPTR)"SYS:",
                ASLFR_DoPatterns, FALSE,
                TAG_DONE)))
    {
        if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0])
        {
            BPTR lock;
            strncpy(prog, fr->fr_Drawer ? (char *)fr->fr_Drawer : "", sizeof(prog) - 1);
            prog[sizeof(prog) - 1] = 0;
            AddPart(prog, fr->fr_File, sizeof(prog));
            strcpy(dir, path);
            *PathPart(dir) = 0;
            if ((lock = Lock(dir, SHARED_LOCK)))
            {
                OpenWorkbenchObject(prog, WBOPENA_ArgLock, (IPTR)lock, WBOPENA_ArgName, (IPTR)FilePart(path), TAG_DONE);
                UnLock(lock);
            }
        }
        FreeAslRequest(fr);
    }
}

'''
rep1("///DoMenuNotify()", HANDLERS + "///DoMenuNotify()")
rep1("""    DoMenuNotify(strip, MEN_ICON_EMPTYTRASH, MUIA_Menuitem_Trigger,
                                wanderer_menufunc_icon_emptytrash, NULL);""", """    DoMenuNotify(strip, MEN_ICON_EMPTYTRASH, MUIA_Menuitem_Trigger,
                                wanderer_menufunc_icon_emptytrash, NULL);
    DoMenuNotify(strip, MEN_ICON_OPENWITH, MUIA_Menuitem_Trigger, wanderer_menufunc_icon_openwith, NULL);
    DoMenuNotify(strip, MEN_ICON_CUT,      MUIA_Menuitem_Trigger, wanderer_menufunc_icon_cut,      NULL);
    DoMenuNotify(strip, MEN_ICON_COPY,     MUIA_Menuitem_Trigger, wanderer_menufunc_icon_copy,     NULL);
    DoMenuNotify(strip, MEN_ICON_PASTE,    MUIA_Menuitem_Trigger, wanderer_menufunc_icon_paste,    NULL);""")
open(p, 'w').write(s); print("patched OK")

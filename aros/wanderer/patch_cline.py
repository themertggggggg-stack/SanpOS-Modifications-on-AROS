#!/usr/bin/env python3
# Wanderer: "Shell" menu item -> "CLine Terminal"; Icon menu gets "Open With CLine Terminal".  Apply AFTER patch_wanderer.py.
import re, sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_CLINE' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

# 1. headers
rep1("#include <proto/asl.h>", "#include <proto/asl.h>\n#include <dos/dostags.h>")

# 2. menu labels: Shell -> CLine Terminal (both the desktop and the drawer-window menus)
s, n = re.subn(r'_\(MSG_MEN_SHELL\)', '"CLine Terminal"', s)
if n != 2: print("PATCH FAILED: shell labels", n); sys.exit(1)

# 3. new menu id + menu item after "Open With..."
rep1("    MEN_ICON_OPENWITH,   /* SANP_MENU */", "    MEN_ICON_OPENWITH,   /* SANP_MENU */\n    MEN_ICON_OPENCLINE,  /* SANP_CLINE */")
s, n = re.subn(r'([ \t]*\{NM_ITEM,\s+"Open With\.\.\.",[^\n]*\n)',
    lambda m: m.group(1) + '                {NM_ITEM,       "Open With CLine Terminal", NULL        , 0                                     , 0, (APTR) MEN_ICON_OPENCLINE },\n', s)
if n != 2: print("PATCH FAILED: open-with items", n); sys.exit(1)

# 4. launcher + shell handler now starts CLine in the current drawer
LAUNCH = r'''/* SANP_CLINE: start CLine Terminal (SYS:Utilities/CLine) in a directory */
static void sanp_run_cline(const char *dir)
{
    char cmd[700];
    BPTR in, out;
    snprintf(cmd, sizeof(cmd), "SYS:Utilities/CLine \"%s\"", (dir && dir[0]) ? dir : "SYS:");
    in  = Open("NIL:", MODE_OLDFILE);
    out = Open("NIL:", MODE_NEWFILE);
    if (SystemTags(cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, SYS_Asynch, TRUE, TAG_DONE) == -1)
    {
        if (in)  Close(in);
        if (out) Close(out);
    }
}

'''
rep1("///wanderer_menufunc_wanderer_shell()", LAUNCH + "///wanderer_menufunc_wanderer_shell()")
rep1('    Execute("", BNULL, BNULL);', '    sanp_run_cline(dr);')

# 5. "Open With CLine Terminal" for the selected icon
HANDLER = r'''void wanderer_menufunc_icon_openwithcline(void)
{
    Object                *window   = (Object *) XGET(_WandererIntern_AppObj, MUIA_Wanderer_ActiveWindow);
    Object                *iconList = window ? (Object *) XGET(window, MUIA_IconWindow_IconList) : NULL;
    struct IconList_Entry *entry    = (APTR)(IPTR)MUIV_IconList_NextIcon_Start;
    char                   path[512];

    path[0] = 0;
    if (iconList)
    {
        DoMethod(iconList, MUIM_IconList_NextIcon, MUIV_IconList_NextIcon_Selected, (IPTR)&entry);
        if ((IPTR)entry != MUIV_IconList_NextIcon_End && entry && entry->ile_IconEntry && entry->ile_IconEntry->ie_IconNode.ln_Name)
        {
            BPTR lock;
            strncpy(path, entry->ile_IconEntry->ie_IconNode.ln_Name, sizeof(path) - 1);
            path[sizeof(path) - 1] = 0;
            if ((lock = Lock(path, SHARED_LOCK)))
            {
                struct FileInfoBlock *fib = (struct FileInfoBlock *) AllocDosObject(DOS_FIB, NULL);
                int isdir = 0;
                if (fib) { if (Examine(lock, fib) && fib->fib_DirEntryType > 0) isdir = 1; FreeDosObject(DOS_FIB, fib); }
                UnLock(lock);
                if (!isdir) *PathPart(path) = 0;              /* a file: open CLine in its folder */
            }
        }
        else
        {
            STRPTR loc = (STRPTR) XGET(window, MUIA_IconWindow_Location);   /* nothing selected: this window's drawer */
            if (loc) { strncpy(path, (char *)loc, sizeof(path) - 1); path[sizeof(path) - 1] = 0; }
        }
    }
    sanp_run_cline(path);
}

'''
rep1("void wanderer_menufunc_icon_openwith(void)\n{", HANDLER + "void wanderer_menufunc_icon_openwith(void)\n{")
rep1("    DoMenuNotify(strip, MEN_ICON_OPENWITH, MUIA_Menuitem_Trigger, wanderer_menufunc_icon_openwith, NULL);",
     "    DoMenuNotify(strip, MEN_ICON_OPENWITH, MUIA_Menuitem_Trigger, wanderer_menufunc_icon_openwith, NULL);\n    DoMenuNotify(strip, MEN_ICON_OPENCLINE, MUIA_Menuitem_Trigger, wanderer_menufunc_icon_openwithcline, NULL);")
open(p, 'w').write(s); print("cline patch OK")

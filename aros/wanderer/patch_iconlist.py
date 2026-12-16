#!/usr/bin/env python3
# Auto re-arrange when the view size / screen resolution changes (iconlist.c + iconlist_private.h). Apply to ORIGINAL files.
import sys
cfile, hfile = sys.argv[1], sys.argv[2]
c = open(cfile).read(); h = open(hfile).read()
if 'SANP_ARRANGE' in c:
    print("already patched"); sys.exit(0)
def rep(txt, old, new):
    if txt.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (txt.count(old), old[:200])); sys.exit(1)
    return txt.replace(old, new)

h = rep(h, "    UBYTE                         mouse_pressed;\n};",
           "    UBYTE                         mouse_pressed;\n    ULONG                         sanp_ArrW, sanp_ArrH;  /* SANP_ARRANGE */\n    BOOL                          sanp_Once;\n};")

c = rep(c, '#include "iconlist_private.h"', '#include "iconlist_private.h"\n#include "../iconwindow_attributes.h"')

c = rep(c, """    data->icld_ViewWidth = _mwidth(obj);
    data->icld_ViewHeight = _mheight(obj);

    return rc;""", """    data->icld_ViewWidth = _mwidth(obj);
    data->icld_ViewHeight = _mheight(obj);

    /* SANP_ARRANGE: view size changed (window resized / new screen resolution) -> lay the icons out again */
    if (data->icld_ViewWidth > 0 && data->icld_ViewHeight > 0)
    {
        if (data->sanp_ArrW == 0)
        {
            data->sanp_ArrW = data->icld_ViewWidth;
            data->sanp_ArrH = data->icld_ViewHeight;
        }
        else
        {
            LONG dw = (LONG)data->icld_ViewWidth  - (LONG)data->sanp_ArrW;
            LONG dh = (LONG)data->icld_ViewHeight - (LONG)data->sanp_ArrH;
            if (dw < 0) dw = -dw;
            if (dh < 0) dh = -dh;
            if ((dw >= 24 || dh >= 24) && !(data->icld_DisplayFlags & ICONLIST_DISP_MODELIST) && _app(obj))
            {
                data->sanp_ArrW = data->icld_ViewWidth;
                data->sanp_ArrH = data->icld_ViewHeight;
                data->sanp_Once = TRUE;
                DoMethod(_app(obj), MUIM_Application_PushMethod, (IPTR)obj, 1, MUIM_IconList_Sort);
            }
        }
    }

    return rc;""")

c = rep(c, "///IconList__MUIM_IconList_PositionIcons()", r'''/* SANP_ARRANGE: is any placed icon outside the visible area? (only meaningful on the desktop) */
static BOOL sanp_offscreen(struct IconList_DATA *data, Object *obj)
{
    struct IconEntry *entry;
    if (!_win(obj) || data->icld_ViewWidth == 0 || data->icld_ViewHeight == 0) return FALSE;
    if (!XGET(_win(obj), MUIA_IconWindow_IsRoot)) return FALSE;
    entry = (struct IconEntry *)GetHead(&data->icld_IconList);
    while (entry != NULL)
    {
        if ((entry->ie_Flags & ICONENTRY_FLAG_VISIBLE) &&
            ((entry->ie_IconX >= (LONG)data->icld_ViewWidth - 8) || (entry->ie_IconY >= (LONG)data->icld_ViewHeight - 8)) &&
            entry->ie_IconX >= 0 && entry->ie_IconY >= 0)
            return TRUE;
        entry = (struct IconEntry *)GetSucc(&entry->ie_IconNode);
    }
    return FALSE;
}

///IconList__MUIM_IconList_PositionIcons()''')

c = rep(c, """    if ((data->icld_SortFlags & MUIV_IconList_Sort_AutoSort) == 0)
    {
        IconList_Layout_PartialAutoLayout(CLASS, obj);
    }
    else""", """    if ((data->icld_SortFlags & MUIV_IconList_Sort_AutoSort) == 0 && !data->sanp_Once)
    {
        IconList_Layout_PartialAutoLayout(CLASS, obj);
        if (sanp_offscreen(data, obj))
            IconList_Layout_FullAutoLayout(CLASS, obj);
    }
    else""")
c = rep(c, """    entry = (struct IconEntry *)GetHead(&data->icld_IconList);
    while (entry != NULL)
    {
        if (entry->ie_Flags & ICONENTRY_FLAG_VISIBLE)
            DoMethod(obj, MUIM_IconList_PropagateEntryPos, entry);""", """    data->sanp_Once = FALSE;
    entry = (struct IconEntry *)GetHead(&data->icld_IconList);
    while (entry != NULL)
    {
        if (entry->ie_Flags & ICONENTRY_FLAG_VISIBLE)
            DoMethod(obj, MUIM_IconList_PropagateEntryPos, entry);""")
open(cfile, 'w').write(c); open(hfile, 'w').write(h)
print("patched OK")

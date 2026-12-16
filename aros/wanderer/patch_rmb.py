#!/usr/bin/env python3
# Right-click selection for the Workbench / drawer icon list (Classes/iconlist.c).
#   - right-click on an UNSELECTED icon  -> selects it (and unselects the others), then the menu opens for it
#   - right-click on a SELECTED icon     -> keeps the selection (a multi-selection stays)
#   - right-click on empty space         -> unselects everything
# Done in IDCMP_MENUVERIFY (before Intuition opens the menu, so the menu items are enabled for the right icons);
# MENUDOWN does the same as a fallback.  Safe to run twice (marker SANP_RMB).
import sys
p = sys.argv[1]
c = open(p, newline='').read()
if 'SANP_RMB' in c:
    print('already patched (SANP_RMB)'); sys.exit(0)
crlf = '\r\n' in c
c = c.replace('\r\n', '\n')

def rep1(c, a, b):
    n = c.count(a)
    if n != 1:
        print('PATCH FAILED: anchor found %d times: %r' % (n, a[:70])); sys.exit(1)
    return c.replace(a, b)

helper = r'''/* SANP_RMB: right-click selection.  Icon (or list row) under (mx,my), relative to the list area. */
static struct IconEntry *IconList_SanpNodeAt(struct IconList_DATA *data, LONG mx, LONG my, BOOL *header)
{
    struct IconEntry *node = NULL;

    *header = FALSE;
    if ((data->icld_DisplayFlags & ICONLIST_DISP_MODELIST) == ICONLIST_DISP_MODELIST)
    {
        LONG current = 0, index;

        if (((data->icld_LVMAttribs->lvma_Flags & LVMAF_NOHEADER) == 0) && (my <= data->icld_LVMAttribs->lmva_HeaderHeight))
        {
            *header = TRUE;
            return NULL;
        }
        index = (my - data->icld_LVMAttribs->lmva_HeaderHeight + data->icld_ViewY) / data->icld_LVMAttribs->lmva_RowHeight;
        ForeachNode(&data->icld_IconList, node)
        {
            if (node->ie_Flags & ICONENTRY_FLAG_VISIBLE)
            {
                if (current == index) return node;
                current++;
            }
        }
        return NULL;
    }
    else
    {
        struct Rectangle rect;

        ForeachNode(&data->icld_IconList, node)
        {
            if (node->ie_Flags & ICONENTRY_FLAG_VISIBLE)
            {
                rect.MinX = node->ie_IconX;
                rect.MaxX = node->ie_IconX + node->ie_AreaWidth - 1;
                rect.MinY = node->ie_IconY;
                rect.MaxY = node->ie_IconY + node->ie_AreaHeight - 1;

                if ((data->icld__Option_IconListMode == ICON_LISTMODE_GRID) &&
                    (node->ie_AreaWidth < data->icld_IconAreaLargestWidth))
                {
                    rect.MinX += ((data->icld_IconAreaLargestWidth - node->ie_AreaWidth)/2);
                    rect.MaxX += ((data->icld_IconAreaLargestWidth - node->ie_AreaWidth)/2);
                }

                if ((((mx + data->icld_ViewX) >= rect.MinX) && ((mx + data->icld_ViewX) <= rect.MaxX )) &&
                    (((my + data->icld_ViewY) >= rect.MinY) && ((my + data->icld_ViewY) <= rect.MaxY )))
                    return node;
            }
        }
    }
    return NULL;
}

static void IconList_SanpRmbSelect(struct IClass *CLASS, Object *obj, struct MUIP_HandleEvent *message)
{
    struct IconList_DATA    *data = INST_DATA(CLASS, obj);
    LONG                    mx = message->imsg->MouseX - _mleft(obj);
    LONG                    my = message->imsg->MouseY - _mtop(obj);
    struct IconEntry        *hit;
    BOOL                    header = FALSE;

    if (mx < 0 || mx >= _width(obj) || my < 0 || my >= _height(obj)) return;

    hit = IconList_SanpNodeAt(data, mx, my, &header);
    if (header) return;

    if (hit)
    {
        if (!(hit->ie_Flags & ICONENTRY_FLAG_SELECTED))
        {
            /* unselected icon: unselect the others, select this one (the same as a plain left click) */
            BOOL doubleclicked = FALSE;
            ULONG secs = data->last_secs, mics = data->last_mics;

            data->last_secs = 0; data->last_mics = 0;          /* a right click is never a double click */
            IconList_HandleNewIconSelection(CLASS, obj, message, hit, &doubleclicked);
            data->last_secs = secs; data->last_mics = mics;

            data->icld_SelectionLastClicked = hit;
            SET(obj, MUIA_IconList_SelectionChanged, TRUE);
        }
        /* selected icon: keep the selection exactly as it is */
    }
    else
    {
        /* empty space: unselect everything */
        if (GetHead(&data->icld_SelectionList) != NULL)
        {
            DoMethod(obj, MUIM_IconList_UnselectAll);
            SET(obj, MUIA_IconList_SelectionChanged, TRUE);
        }
    }
}

static BOOL isMovementKeyEvent(UWORD code) {'''
c = rep1(c, 'static BOOL isMovementKeyEvent(UWORD code) {', helper)

c = rep1(c, '                else if (message->imsg->Code == MIDDLEDOWN)\n',
 '                else if (message->imsg->Code == MENUDOWN)\n'
 '                {\n'
 '                    /* SANP_RMB: fallback when no MENUVERIFY arrived; the event is not eaten, the menu still opens */\n'
 '                    IconList_SanpRmbSelect(CLASS, obj, message);\n'
 '                }\n'
 '                else if (message->imsg->Code == MIDDLEDOWN)\n')

c = rep1(c, '''                    if (NullifyLasso(data, obj, FALSE)) {
                        SET(obj, MUIA_IconList_SelectionChanged, TRUE);
                    }
                }
                break;
        }''', '''                    if (NullifyLasso(data, obj, FALSE)) {
                        SET(obj, MUIA_IconList_SelectionChanged, TRUE);
                    }
                }
                /* SANP_RMB: select what is under the pointer BEFORE the menu opens */
                IconList_SanpRmbSelect(CLASS, obj, message);
                break;
        }''')
if crlf: c = c.replace('\n', '\r\n')
open(p, 'w', newline='').write(c)
print('patched', p)

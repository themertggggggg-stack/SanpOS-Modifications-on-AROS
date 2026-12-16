#!/usr/bin/env python3
# Window frame: rounded BOTTOM corners (like the top) + optional flat "BorderColor" so the side/bottom walls blend in.
# Apply to ORIGINAL workbench/c/Decoration/windowdecorclass.c
import sys
p = sys.argv[1]; s = open(p).read()
if 'SANP_DECOR' in s:
    print("already patched"); sys.exit(0)
def rep1(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

rep1("#include <proto/exec.h>\n#include <string.h>", "#include <proto/exec.h>\n#include <proto/dos.h>\n#include <string.h>\n#include <stdio.h>")
rep1("struct windecor_data\n{\n    struct DecorConfig * dc;\n", "struct windecor_data\n{\n    struct DecorConfig * dc;\n    ULONG sanp_bc; BOOL sanp_bc_set, sanp_bc_read;  /* SANP_DECOR */\n")

HELP = r'''/* SANP_DECOR: cut the two bottom corners out of a window shape (same steps as the top corners) */
static void sanp_round_bottom(struct Region *r, LONG w, LONG h)
{
    static const UBYTE inset[10] = { 9, 6, 4, 3, 2, 2, 1, 1, 1, 0 };
    LONG dy;
    if (!r || w < 40 || h < 40) return;
    for (dy = 0; dy < 9; dy++)
    {
        struct Rectangle rc;
        rc.MinY = rc.MaxY = h - 1 - dy;
        rc.MinX = 0;          rc.MaxX = inset[dy] - 1;      ClearRectRegion(r, &rc);
        rc.MinX = w - inset[dy]; rc.MaxX = w - 1;           ClearRectRegion(r, &rc);
    }
}

/* SANP_DECOR: optional "BorderColor = RRGGBB" line in the theme's System/Config */
static void sanp_read_bordercolor(struct windecor_data *data)
{
    char path[512], line[256];
    BPTR f;
    data->sanp_bc_read = TRUE;
    if (!data->dc || !data->dc->ThemePath) return;
    snprintf(path, sizeof(path), "%s", data->dc->ThemePath);
    AddPart(path, "System/Config", sizeof(path));
    if ((f = Open(path, MODE_OLDFILE)))
    {
        while (FGets(f, line, sizeof(line)))
        {
            if (strncmp(line, "BorderColor", 11) == 0)
            {
                char *c = strchr(line, '=');
                unsigned int v;
                if (c && sscanf(c + 1, "%x", &v) == 1) { data->sanp_bc = v & 0xffffff; data->sanp_bc_set = TRUE; }
            }
        }
        Close(f);
    }
}

'''
rep1("static IPTR windecor_draw_winborder(Class *cl, Object *obj, struct wdpDrawWinBorder *msg)", HELP + "static IPTR windecor_draw_winborder(Class *cl, Object *obj, struct wdpDrawWinBorder *msg)")

# masked-titlebar path
rep1("        /* Make a copy of region and return it */\n        return (IPTR)CopyRegion(wd->tbarshape.shape);",
     "        /* Make a copy of region and return it */\n        {\n            struct Region *sanp_r = CopyRegion(wd->tbarshape.shape);\n            sanp_round_bottom(sanp_r, msg->wdp_Width, msg->wdp_Height);\n            return (IPTR)sanp_r;\n        }")

# BarRounded path: mirror the corner steps at the bottom
a = s.index("static IPTR windecor_windowshape")
b = s.index("static IPTR windecor_initwindow")
body = s[a:b]
steps = [0, 1, 2, 3, 4, 6, 9]
parts = body.split("rect.MaxY = y2;")
if len(parts) != 8:
    print("PATCH FAILED: BarRounded rects", len(parts) - 1); sys.exit(1)
out = parts[0]
for i, st in enumerate(steps):
    out += "rect.MaxY = y2 - %d;" % st + parts[i + 1]
s = s[:a] + out + s[b:]

# flat border colour
rep1("        FreeVec(buf);\n    }\n    return TRUE;", """        FreeVec(buf);

        /* SANP_DECOR: flat border colour (theme System/Config: BorderColor = RRGGBB) */
        if (!data->sanp_bc_read) sanp_read_bordercolor(data);
        if (data->sanp_bc_set && wd->truecolor)
        {
            if (window->BorderLeft > 0)
                FillPixelArray(rp, 0, window->BorderTop, window->BorderLeft, window->Height - window->BorderTop, data->sanp_bc);
            if (window->BorderRight > 0)
                FillPixelArray(rp, window->Width - window->BorderRight, window->BorderTop, window->BorderRight, window->Height - window->BorderTop, data->sanp_bc);
            if (window->BorderBottom > 0)
                FillPixelArray(rp, 0, window->Height - window->BorderBottom, window->Width, window->BorderBottom, data->sanp_bc);
        }
    }
    return TRUE;""")
open(p, 'w').write(s); print("patched OK")

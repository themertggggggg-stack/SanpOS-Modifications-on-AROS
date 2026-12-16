#!/usr/bin/env python3
# Makes the drawer list honour the toolbar's search box (variable ENV:SYS/Wanderer/sanp_search = "<drawer>|<text>").
# usage: python3 patch_drawerlist.py /path/to/AROS/workbench/system/Wanderer/Classes/icondrawerlist.c   (apply to the ORIGINAL file)
import sys
p = sys.argv[1]
s = open(p).read()
if 'SANP_SEARCH' in s:
    print("already patched"); sys.exit(0)
def rep(old, new):
    global s
    if s.count(old) != 1:
        print("PATCH FAILED: anchor found %d times:\n%s" % (s.count(old), old[:200])); sys.exit(1)
    s = s.replace(old, new)

rep("#include <string.h>\n#include <stdlib.h>", "#include <string.h>\n#include <stdlib.h>\nstatic int sanp_contains(const char *name, const char *text); /* SANP_SEARCH */")
# helper (case-insensitive substring), placed before the first function that scans the folder
rep("///OM_NEW()", r'''/* SANP_SEARCH: case-insensitive "name contains text" */
static int sanp_contains(const char *name, const char *text)
{
    int nl = strlen(name), tl = strlen(text), i, j;
    if (tl == 0) return 1;
    for (i = 0; i + tl <= nl; i++)
    {
        for (j = 0; j < tl; j++)
        {
            char a = name[i + j], b = text[j];
            if (a >= 'A' && a <= 'Z') a += 32;
            if (b >= 'A' && b <= 'Z') b += 32;
            if (a != b) break;
        }
        if (j == tl) return 1;
    }
    return 0;
}

///OM_NEW()''')

rep("                while(ExNext(lock, fib))", r'''                char sanp_filter[300];                       /* SANP_SEARCH */
                sanp_filter[0] = 0;
                {
                    char sanp_var[1100];
                    if (GetVar("SYS/Wanderer/sanp_search", sanp_var, sizeof(sanp_var), GVF_GLOBAL_ONLY) > 0)
                    {
                        char *bar = strrchr(sanp_var, '|');
                        if (bar)
                        {
                            *bar = 0;
                            if (data->drawer && Stricmp(sanp_var, data->drawer) == 0)
                                strncpy(sanp_filter, bar + 1, sizeof(sanp_filter) - 1), sanp_filter[sizeof(sanp_filter) - 1] = 0;
                        }
                    }
                }
                while(ExNext(lock, fib))''')

rep("""                    D(bug("[IconDrawerList] %s: Registering file '%s'\\n", __PRETTY_FUNCTION__, filename));""",
    """                    if (sanp_filter[0] && !sanp_contains(filename, sanp_filter))
                        continue;                              /* SANP_SEARCH */

                    D(bug("[IconDrawerList] %s: Registering file '%s'\\n", __PRETTY_FUNCTION__, filename));""")
open(p, 'w').write(s)
print("patched OK:", p)

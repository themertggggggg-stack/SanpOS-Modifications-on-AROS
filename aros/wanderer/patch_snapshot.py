#!/usr/bin/env python3
# Snapshot fix: icons you "Leave Out" on the desktop (and any entry without its own .info yet) were never saved,
# because Wanderer's snapshot skips entries that lack the HASICON flag, and OnlyUpdatePosition cannot create a missing .info.
# usage: patch_snapshot.py iconwindow.c iconwindow_volumelist.c   (apply to ORIGINAL files)
import sys
def patch(path, old, new):
    s = open(path).read()
    if 'SANP_SNAPFIX' in s:
        print(path, "already patched"); return
    if s.count(old) != 1:
        print("PATCH FAILED in", path, "- anchor found", s.count(old), "times"); sys.exit(1)
    open(path, 'w').write(s.replace(old, new)); print(path, "patched OK")

patch(sys.argv[1],
"""                        PutIconTagList(icon_entry->ile_IconEntry->ie_IconNode.ln_Name, node->ie_DiskObj, icon_tags);""",
"""                        /* SANP_SNAPFIX: update the position; if the icon has no .info file yet, create it */
                        if (!PutIconTagList(icon_entry->ile_IconEntry->ie_IconNode.ln_Name, node->ie_DiskObj, icon_tags))
                            PutIconTagList(icon_entry->ile_IconEntry->ie_IconNode.ln_Name, node->ie_DiskObj, NULL);""")

patch(sys.argv[2],
"""                                    this_entry->ie_IconNode.ln_Pri = 1;""",
"""                                    this_entry->ie_IconNode.ln_Pri = 1;
                                    this_entry->ie_Flags |= ICONENTRY_FLAG_HASICON; /* SANP_SNAPFIX: left-out icons can be snapshotted */""")

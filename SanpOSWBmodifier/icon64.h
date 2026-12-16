#ifndef ICON64_H
#define ICON64_H
#include <exec/types.h>
#include <intuition/intuition.h>
#include <graphics/rastport.h>
#include <workbench/workbench.h>

/* RGBA (box x box) of the icon in state 0 = normal, 1 = selected; free with Icon64_Free.  NULL if it cannot be read. */
unsigned char *Icon64_Make(struct DiskObject *d, struct Screen *scr, int state, int box);
void Icon64_Free(unsigned char *p);
/* blend it at (x,y) onto what is already in the rastport */
void Icon64_Blit(struct RastPort *rp, const unsigned char *px, LONG x, LONG y, int box);
#endif

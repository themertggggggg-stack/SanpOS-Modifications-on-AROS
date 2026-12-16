/* editmode - "Add or remove programs" for the SanpOS Bar and the side launcher:
   a little x on every icon, a + tile at the end to add one, and the prefs file changes that go with it. */
#ifndef EDITMODE_H
#define EDITMODE_H
#include <exec/types.h>
#include <intuition/intuition.h>

unsigned char *Edit_PlusTile(int box, int state);                 /* RGBA box x box (state 1 = hovered / selected); free with Icon64_Free */
void Edit_Badge(unsigned char *px, int box);                      /* paint the x badge into the top right of an RGBA icon picture */
int  Edit_BadgeHit(int dx, int dy, int box);                      /* 1 if (dx,dy), relative to the icon's top left, is on the x */
BOOL Edit_PickProgram(struct Screen *scr, char *out, int size);   /* file requester: a program */
BOOL Edit_PickDrawer(struct Screen *scr, char *out, int size);    /* file requester: a drawer or a volume */
BOOL Edit_PrefsRemove(const char *envFile, const char *arcFile, const char *path, int drawer);   /* drop the line of a program (or the @DRAWER line) */
BOOL Edit_PrefsAdd(const char *envFile, const char *arcFile, const char *line);                    /* add a line unless it is there already */
ULONG Edit_Tenths(void);                                          /* a clock in tenths of a second */
#endif

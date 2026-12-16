#ifndef TOPBAR_H
#define TOPBAR_H
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/datetime.h>
#include <dos/notify.h>
#include <devices/timer.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/regions.h>
#include <libraries/asl.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/asl.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "glass.h"

#define MAXITEMS 32
#define LBL 40
#define CMDL 256

struct Cfg {
    LONG  blur, tint, corner, height, anim, speed, clock, hour24, light, menu, noblur;
    ULONG color;
};
struct Item { char label[LBL]; char cmd[CMDL]; };

extern struct Cfg C;
extern struct Screen *scr;
extern struct ColorMap *cm;
extern LONG BW, BH, FH;
extern struct Item items[MAXITEMS];
extern int nitems;
extern LONG btnsize;                    /* 0 small, 1 medium, 2 large program tiles */

LONG  Clamp(LONG v, LONG lo, LONG hi);
void  LoadItems(void);
void  SaveItems(void);
void  RunCmd(const char *cmd);
BOOL  AddProgram(void);
LONG  GetPen(UBYTE r, UBYTE g, UBYTE b);
float SdfRR(float x, float y, float cx, float cy, float hw, float hh, float r);
void  ShadeRings(UBYTE *px, LONG w, LONG h, const UBYTE *inside, const UBYTE *ring1);
void  DrawLogo(UBYTE *buf, LONG stride, LONG x, LONG y, LONG w, LONG h, int shade);

void  Panel_Run(void);                  /* the slide-in menu; returns when it has closed */
void  Panel_InitVolume(void);           /* re-apply the saved volume at start-up */
void  Panel_Cleanup(void);
#endif

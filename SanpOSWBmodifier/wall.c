/* wall.c - the BARE Workbench wallpaper, rendered from Wanderer's own settings (ENV:SYS/Wanderer/global.prefs) instead of copied from the screen.
   The bars, the side launcher, Quick Search and the widgets blur / draw over this picture, so desktop icons and windows never end up inside their glass.
   Wall_Read() returns FALSE if the wallpaper cannot be rebuilt (the caller then falls back to copying the screen). */
#include <exec/types.h>
#include <exec/memory.h>
#include <exec/semaphores.h>
#include <dos/dos.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>
#include <datatypes/datatypes.h>
#include <datatypes/pictureclass.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#define DataTypesBase WallDTBase
#include <proto/datatypes.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "wbmod.h"

#define PREFS_ENV  "ENV:SYS/Wanderer/global.prefs"
#define PREFS_ARC  "ENVARC:SYS/Wanderer/global.prefs"
#define TAG_RENDERMODE 0x9F100001UL      /* MUIA_IconWindowExt_ImageBackFill_BGRenderMode: 1 tiled, 2 scaled to the screen */
#define TAG_XOFFSET    0x9F100003UL
#define TAG_YOFFSET    0x9F100004UL

static struct SignalSemaphore sem;
static BOOL semInit = FALSE;
static UBYTE *wall;                 /* sw * sh * 3 */
static LONG ww, wh;
static LONG stampKey = -1;
static BOOL tried = FALSE;
struct Library *WallDTBase = NULL;

static unsigned long be32(const UBYTE *p) { return ((unsigned long)p[0] << 24) | ((unsigned long)p[1] << 16) | ((unsigned long)p[2] << 8) | p[3]; }
static unsigned long le32(const UBYTE *p) { return ((unsigned long)p[3] << 24) | ((unsigned long)p[2] << 16) | ((unsigned long)p[1] << 8) | p[0]; }
static long PadOff(long slen) { long l = slen + 1; return (l % 4 == 0) ? l : ((l / 4) + 1) * 4; }

static LONG PrefsStamp(void)
{
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL); BPTR l; LONG k = 0;
    if (!fib) return 0;
    if ((l = Lock((CONST_STRPTR)PREFS_ENV, ACCESS_READ)) || (l = Lock((CONST_STRPTR)PREFS_ARC, ACCESS_READ)))
    { if (Examine(l, fib)) k = fib->fib_Date.ds_Days * 1440L + fib->fib_Date.ds_Minute * 1L + fib->fib_Date.ds_Tick / 50 + fib->fib_Size; UnLock(l); }
    FreeDosObject(DOS_FIB, fib);
    return k;
}

static UBYTE *ReadFile(const char *name, long *len)
{
    BPTR f = Open((CONST_STRPTR)name, MODE_OLDFILE); UBYTE *b = NULL; LONG got; struct FileInfoBlock *fib;
    if (!f) return NULL;
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (fib && ExamineFH(f, fib) && fib->fib_Size > 0 && fib->fib_Size < 1000000)
    {
        b = (UBYTE *)AllocVec((ULONG)fib->fib_Size + 8, MEMF_CLEAR);
        if (b) { got = Read(f, b, fib->fib_Size); if (got != fib->fib_Size) { FreeVec(b); b = NULL; } else *len = got; }
    }
    if (fib) FreeDosObject(DOS_FIB, fib);
    Close(f);
    return b;
}

/* finds the Workbench background spec ("5:path" or "2:rRRRRRRRR,GGGGGGGG,BBBBBBBB") and the options after it */
static BOOL ReadSpec(char *spec, int max, long *mode, long *xoff, long *yoff)
{
    long len = 0, p; UBYTE *b = ReadFile(PREFS_ENV, &len); BOOL found = FALSE, pending = FALSE;
    if (!b) b = ReadFile(PREFS_ARC, &len);
    if (!b) return FALSE;
    *mode = 1; *xoff = 0; *yoff = 0;
    if (len < 20 || memcmp(b, "FORM", 4)) { FreeVec(b); return FALSE; }
    p = 12;
    while (p + 8 <= len && !found)
    {
        unsigned long sz = be32(b + p + 4); long adv = 8 + (long)sz + (long)(sz & 1); UBYTE *d = b + p + 8;
        if (p + adv > len) break;
        if (pending)
        {
            long sl = 0, off, t;
            while (sl < (long)sz && d[sl]) sl++;
            snprintf(spec, max, "%.*s", sl < max - 1 ? (int)sl : max - 1, (const char *)d);
            off = PadOff(sl);
            for (t = off; t + 8 <= (long)sz; t += 8)
            {
                unsigned long tag = le32(d + t), val = le32(d + t + 4);
                if (tag == TAG_RENDERMODE) *mode = (long)val; else if (tag == TAG_XOFFSET) *xoff = (long)val; else if (tag == TAG_YOFFSET) *yoff = (long)val;
            }
            found = TRUE;
        }
        else if (sz == 104 && !strncmp((const char *)d, "wanderer:viewsettings.Workbench", 31) && d[31] == 0) pending = TRUE;
        p += adv;
    }
    FreeVec(b);
    return found;
}

static int HexPair(const char *s) { int v = 0, i; for (i = 0; i < 2; i++) { char c = s[i]; v <<= 4; if (c >= '0' && c <= '9') v |= c - '0'; else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10; else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10; else return -1; } return v; }

/* picture -> RGB at its own size */
static UBYTE *LoadPicture(const char *path, LONG *iw, LONG *ih)
{
    Object *dt; struct BitMapHeader *bmh = NULL; UBYTE *px = NULL;
    dt = NewDTObject((APTR)path, DTA_GroupID, GID_PICTURE, PDTA_Remap, FALSE, PDTA_DestMode, PMODE_V43, TAG_END);
    if (!dt) return NULL;
    DoDTMethod(dt, NULL, NULL, DTM_PROCLAYOUT, NULL, DTSIF_NEWSIZE);
    GetDTAttrs(dt, PDTA_BitMapHeader, (IPTR)&bmh, TAG_END);
    if (bmh && bmh->bmh_Width > 0 && bmh->bmh_Height > 0 && (long)bmh->bmh_Width * bmh->bmh_Height < 40000000L)
    {
        LONG w = bmh->bmh_Width, h = bmh->bmh_Height;
        px = (UBYTE *)AllocVec((ULONG)(w * h * 3), MEMF_ANY);
        if (px)
        {
            struct pdtBlitPixelArray pa;
            pa.MethodID = PDTM_READPIXELARRAY; pa.pbpa_PixelData = px; pa.pbpa_PixelFormat = PBPAFMT_RGB; pa.pbpa_PixelArrayMod = (ULONG)(w * 3);
            pa.pbpa_Left = 0; pa.pbpa_Top = 0; pa.pbpa_Width = (ULONG)w; pa.pbpa_Height = (ULONG)h;
            if (DoMethodA(dt, (Msg)&pa) == 0 && FALSE) { }          /* the method returns nothing useful; the pixels are in px */
            *iw = w; *ih = h;
        }
    }
    DisposeDTObject(dt);
    return px;
}

static void ScaleInto(UBYTE *dst, LONG dw, LONG dh, LONG dx0, LONG dy0, LONG rw, LONG rh, const UBYTE *src, LONG sw_, LONG sh_)   /* bilinear, into the rect (dx0,dy0,rw,rh) */
{
    LONG x, y;
    for (y = 0; y < rh; y++)
    {
        long fy = (long)(((long long)y * 2 + 1) * sh_ * 32768LL / rh) - 32768; LONG y0, y1, wy;
        if (fy < 0) fy = 0; y0 = (LONG)(fy >> 16); wy = (LONG)((fy >> 8) & 255); if (y0 >= sh_ - 1) { y0 = sh_ - 1; wy = 0; } y1 = y0 + 1 < sh_ ? y0 + 1 : y0;
        for (x = 0; x < rw; x++)
        {
            long fx = (long)(((long long)x * 2 + 1) * sw_ * 32768LL / rw) - 32768; LONG x0, x1, wx; int k; UBYTE *o;
            if (fx < 0) fx = 0; x0 = (LONG)(fx >> 16); wx = (LONG)((fx >> 8) & 255); if (x0 >= sw_ - 1) { x0 = sw_ - 1; wx = 0; } x1 = x0 + 1 < sw_ ? x0 + 1 : x0;
            o = dst + ((size_t)(dy0 + y) * dw + dx0 + x) * 3;
            if (dy0 + y < 0 || dy0 + y >= dh) continue;
            for (k = 0; k < 3; k++)
            {
                int a = src[((size_t)y0 * sw_ + x0) * 3 + k], b = src[((size_t)y0 * sw_ + x1) * 3 + k], c = src[((size_t)y1 * sw_ + x0) * 3 + k], d = src[((size_t)y1 * sw_ + x1) * 3 + k];
                int top = a * (256 - wx) + b * wx, bot = c * (256 - wx) + d * wx;
                o[k] = (UBYTE)((top * (256 - wy) + bot * wy) >> 16);
            }
        }
    }
}

static BOOL Build(struct Screen *scr)
{
    char spec[400]; long mode, xo, yo; LONG sw_ = scr->Width, sh_ = scr->Height, barTop = scr->BarHeight + 1, x, y;
    UBYTE *nw;
    if (!WallDTBase) WallDTBase = OpenLibrary((CONST_STRPTR)"datatypes.library", 0);
    if (!ReadSpec(spec, sizeof spec, &mode, &xo, &yo)) return FALSE;
    nw = (UBYTE *)AllocVec((ULONG)(sw_ * sh_ * 3), MEMF_ANY);
    if (!nw) return FALSE;
    if (spec[0] == '2' && spec[1] == ':' && spec[2] == 'r')
    {
        int r = HexPair(spec + 3), g = HexPair(spec + 12), b = HexPair(spec + 21);
        if (r < 0 || g < 0 || b < 0) { FreeVec(nw); return FALSE; }
        for (y = 0; y < sh_; y++) for (x = 0; x < sw_; x++) { UBYTE *o = nw + ((size_t)y * sw_ + x) * 3; o[0] = (UBYTE)r; o[1] = (UBYTE)g; o[2] = (UBYTE)b; }
    }
    else if (spec[0] == '5' && spec[1] == ':')
    {
        LONG iw = 0, ih = 0; UBYTE *pic = LoadPicture(spec + 2, &iw, &ih);
        if (!pic) { FreeVec(nw); return FALSE; }
        /* Wanderer first stretches the picture to the whole screen (PDTM_SCALE to Width x Height), whatever the mode */
        if (iw != sw_ || ih != sh_)
        {
            UBYTE *full = (UBYTE *)AllocVec((ULONG)(sw_ * sh_ * 3), MEMF_ANY);
            if (!full) { FreeVec(pic); FreeVec(nw); return FALSE; }
            ScaleInto(full, sw_, sh_, 0, 0, sw_, sh_, pic, iw, ih);
            FreeVec(pic); pic = full; iw = sw_; ih = sh_;
        }
        if (mode == 2)                                           /* "scaled": that picture squeezed into the desktop area below the screen bar */
        {
            LONG dh = sh_ - barTop; if (dh < 8) dh = sh_;
            ScaleInto(nw, sw_, sh_, 0, barTop, sw_, dh, pic, iw, ih);
        }
        else                                                     /* tiled: that picture, starting at the top-left of the desktop area */
        {
            for (y = 0; y < sh_; y++)
            {
                long sy = ((long)(y - barTop) - yo) % ih; if (sy < 0) sy += ih;
                for (x = 0; x < sw_; x++)
                {
                    long sx = ((long)x - xo) % iw; if (sx < 0) sx += iw;
                    memcpy(nw + ((size_t)y * sw_ + x) * 3, pic + ((size_t)sy * iw + sx) * 3, 3);
                }
            }
        }
        /* the strip under the screen bar has no wallpaper: mirror the rows just below it so the glass joins up with the desktop */
        for (y = 0; y < barTop && y < sh_; y++)
        {
            LONG sy = 2 * barTop - 1 - y; if (sy >= sh_) sy = sh_ - 1;
            memcpy(nw + (size_t)y * sw_ * 3, nw + (size_t)sy * sw_ * 3, (size_t)sw_ * 3);
        }
        FreeVec(pic);
    }
    else { FreeVec(nw); return FALSE; }
    if (wall) FreeVec(wall);
    wall = nw; ww = sw_; wh = sh_;
    return TRUE;
}

BOOL Wall_Read(UBYTE *dst, struct Screen *scr, LONG x, LONG y, LONG w, LONG h)
{
    LONG key, r; BOOL ok = FALSE;
    if (!dst || !scr || w <= 0 || h <= 0) return FALSE;
    if (!semInit) { InitSemaphore(&sem); semInit = TRUE; }
    ObtainSemaphore(&sem);
    key = PrefsStamp();
    if (!wall || ww != scr->Width || wh != scr->Height || key != stampKey)
    {
        if (!tried || key != stampKey || ww != scr->Width || wh != scr->Height)
        {
            tried = TRUE; stampKey = key;
            if (!Build(scr)) { if (wall) { FreeVec(wall); wall = NULL; } }
        }
    }
    if (wall)
    {
        for (r = 0; r < h; r++)
        {
            LONG sy = y + r; UBYTE *o = dst + (size_t)r * w * 3;
            if (sy < 0) sy = 0; if (sy >= wh) sy = wh - 1;
            if (x >= 0 && x + w <= ww) memcpy(o, wall + ((size_t)sy * ww + x) * 3, (size_t)w * 3);
            else { LONG c; for (c = 0; c < w; c++) { LONG sx = x + c; if (sx < 0) sx = 0; if (sx >= ww) sx = ww - 1; memcpy(o + (size_t)c * 3, wall + ((size_t)sy * ww + sx) * 3, 3); } }
        }
        ok = TRUE;
    }
    ReleaseSemaphore(&sem);
    return ok;
}

LONG Wall_Stamp(void) { return PrefsStamp(); }   /* changes whenever Wanderer's settings (the wallpaper) are saved */

void Wall_Invalidate(void) { if (!semInit) { InitSemaphore(&sem); semInit = TRUE; } ObtainSemaphore(&sem); stampKey = -1; tried = FALSE; ReleaseSemaphore(&sem); }

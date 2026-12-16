/* editmode.c - see editmode.h */
#include <exec/types.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/asl.h>
#include <libraries/asl.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>
#include "editmode.h"

/* ---------------------------------------------------------------- pictures
   Drawn on a 64 x 64 canvas in 1/16 pixel units, 4 x 4 samples per pixel, scaled to any box size. */
struct Px { int r, g, b, a; };

static void Over(struct Px *dst, int r, int g, int b, int a)          /* layer (r,g,b,a) over dst, both straight alpha 0..255 */
{
    int oa;
    if (a <= 0) return;
    oa = a + dst->a * (255 - a) / 255;
    if (oa <= 0) return;
    dst->r = (r * a + dst->r * dst->a * (255 - a) / 255) / oa;
    dst->g = (g * a + dst->g * dst->a * (255 - a) / 255) / oa;
    dst->b = (b * a + dst->b * dst->a * (255 - a) / 255) / oa;
    dst->a = oa;
}
static int IAbs(int v) { return v < 0 ? -v : v; }
static int RRIn(int x, int y, int cx, int cy, int hw, int hh, int rad)   /* inside a rounded rectangle (units) */
{
    int qx = IAbs(x - cx) - (hw - rad), qy = IAbs(y - cy) - (hh - rad);
    if (qx < 0) qx = 0;
    if (qy < 0) qy = 0;
    return qx * qx + qy * qy <= rad * rad;
}

unsigned char *Edit_PlusTile(int box, int state)
{
    unsigned char *o; int px, py;
    if (box < 8) return NULL;
    o = (unsigned char *)AllocVec((ULONG)(box * box * 4), MEMF_ANY | MEMF_CLEAR);
    if (!o) return NULL;
    for (py = 0; py < box; py++)
        for (px = 0; px < box; px++)
        {
            int sx, sy, sr = 0, sg = 0, sb = 0, sa = 0;
            for (sy = 0; sy < 4; sy++)
                for (sx = 0; sx < 4; sx++)
                {
                    int X = ((px * 4 + sx) * 2 + 1) * 64 * 16 / (box * 8), Y = ((py * 4 + sy) * 2 + 1) * 64 * 16 / (box * 8);
                    struct Px c = { 0, 0, 0, 0 };
                    if (RRIn(X, Y, 512, 512, 384, 384, 192)) Over(&c, 255, 255, 255, state ? 120 : 70);                       /* frosted tile */
                    if (RRIn(X, Y, 512, 512, 384, 384, 192) && !RRIn(X, Y, 512, 512, 360, 360, 168)) Over(&c, 255, 255, 255, 175);   /* ring */
                    if ((IAbs(Y - 512) <= 40 && IAbs(X - 512) <= 176) || (IAbs(X - 512) <= 40 && IAbs(Y - 512) <= 176)) Over(&c, 255, 255, 255, 240);   /* the + */
                    sr += c.r * c.a; sg += c.g * c.a; sb += c.b * c.a; sa += c.a;
                }
            {
                unsigned char *d = o + ((size_t)py * box + px) * 4;
                if (sa > 0) { d[0] = (unsigned char)(sr / sa); d[1] = (unsigned char)(sg / sa); d[2] = (unsigned char)(sb / sa); d[3] = (unsigned char)(sa / 16); }
            }
        }
    return o;
}

void Edit_Badge(unsigned char *px, int box)
{
    int x, y, x0 = box * 29 / 64, y1 = box * 27 / 64;                    /* only the top right corner changes */
    if (!px || box < 8) return;
    for (y = 0; y < y1; y++)
        for (x = x0; x < box; x++)
        {
            int sx, sy, sr = 0, sg = 0, sb = 0, sa = 0;
            unsigned char *d = px + ((size_t)y * box + x) * 4;
            for (sy = 0; sy < 4; sy++)
                for (sx = 0; sx < 4; sx++)
                {
                    int X = ((x * 4 + sx) * 2 + 1) * 64 * 16 / (box * 8) - 832, Y = ((y * 4 + sy) * 2 + 1) * 64 * 16 / (box * 8) - 192;   /* relative to the badge centre (52,12) */
                    struct Px c = { 0, 0, 0, 0 };
                    if (X * X + Y * Y <= 160 * 160) Over(&c, 24, 24, 30, 238);                                          /* dark disc */
                    if (X * X + Y * Y <= 160 * 160 && X * X + Y * Y >= 136 * 136) Over(&c, 255, 255, 255, 215);          /* white ring */
                    if (IAbs(X) <= 64 && IAbs(Y) <= 64 && (IAbs(X - Y) <= 23 || IAbs(X + Y) <= 23)) Over(&c, 255, 255, 255, 255);     /* the x */
                    sr += c.r * c.a; sg += c.g * c.a; sb += c.b * c.a; sa += c.a;
                }
            if (sa > 0)
            {
                struct Px dst, lay; int la = sa / 16;
                dst.r = d[0]; dst.g = d[1]; dst.b = d[2]; dst.a = d[3];
                lay.r = sr / sa; lay.g = sg / sa; lay.b = sb / sa; lay.a = la;
                Over(&dst, lay.r, lay.g, lay.b, lay.a);
                d[0] = (unsigned char)dst.r; d[1] = (unsigned char)dst.g; d[2] = (unsigned char)dst.b; d[3] = (unsigned char)dst.a;
            }
        }
}

int Edit_BadgeHit(int dx, int dy, int box)
{
    return dx >= box * 36 / 64 && dx < box + 2 && dy >= -2 && dy <= box * 26 / 64;
}

/* ---------------------------------------------------------------- pickers */
BOOL Edit_PickProgram(struct Screen *scr, char *out, int size)
{
    struct FileRequester *fr; BOOL ok = FALSE;
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (IPTR)"Choose a program to add", ASLFR_InitialDrawer, (IPTR)"SYS:", ASLFR_DoPatterns, FALSE,
        scr ? ASLFR_Screen : TAG_IGNORE, (IPTR)scr, TAG_DONE);
    if (!fr) return FALSE;
    if (AslRequest(fr, NULL) && fr->fr_File && fr->fr_File[0])
    {
        strncpy(out, (char *)fr->fr_Drawer, size - 1); out[size - 1] = 0;
        ok = AddPart((STRPTR)out, fr->fr_File, (ULONG)size) ? TRUE : FALSE;
    }
    FreeAslRequest(fr);
    return ok;
}

BOOL Edit_PickDrawer(struct Screen *scr, char *out, int size)
{
    struct FileRequester *fr; BOOL ok = FALSE;
    fr = (struct FileRequester *)AllocAslRequestTags(ASL_FileRequest,
        ASLFR_TitleText, (IPTR)"Choose a drawer to add", ASLFR_InitialDrawer, (IPTR)"SYS:", ASLFR_DrawersOnly, TRUE,
        scr ? ASLFR_Screen : TAG_IGNORE, (IPTR)scr, TAG_DONE);
    if (!fr) return FALSE;
    if (AslRequest(fr, NULL) && fr->fr_Drawer && fr->fr_Drawer[0])
    {
        int len;
        strncpy(out, (char *)fr->fr_Drawer, size - 1); out[size - 1] = 0;
        len = (int)strlen(out);
        while (len > 1 && out[len - 1] == '/') out[--len] = 0;
        ok = TRUE;
    }
    FreeAslRequest(fr);
    return ok;
}

/* ---------------------------------------------------------------- the prefs file */
#define PREFS_MAX 65536
static char *ReadAll(const char *name, LONG *len)
{
    BPTR f = Open((STRPTR)name, MODE_OLDFILE); char *b; LONG n;
    if (!f) return NULL;
    b = (char *)AllocVec(PREFS_MAX + 2, MEMF_ANY);
    if (!b) { Close(f); return NULL; }
    n = Read(f, b, PREFS_MAX); Close(f);
    if (n < 0) n = 0;
    b[n] = 0; *len = n; return b;
}
static BOOL WriteBoth(const char *env, const char *arc, const char *buf, LONG len)
{
    int i; BOOL any = FALSE;
    for (i = 0; i < 2; i++)
    {
        BPTR f = Open((STRPTR)(i ? arc : env), MODE_NEWFILE);
        if (!f) continue;
        if (len <= 0 || Write(f, (APTR)buf, len) == len) any = TRUE;
        Close(f);
    }
    return any;
}
static void NormPath(const char *in, char *out, int size)               /* the path part of a line, without ;label and a trailing / */
{
    int n; char *semi;
    strncpy(out, in, size - 1); out[size - 1] = 0;
    semi = strchr(out, ';'); if (semi) *semi = 0;
    n = (int)strlen(out);
    while (n > 0 && (out[n - 1] == ' ' || out[n - 1] == '\r')) out[--n] = 0;
    while (n > 1 && out[n - 1] == '/') out[--n] = 0;
}

BOOL Edit_PrefsRemove(const char *env, const char *arc, const char *path, int drawer)
{
    LONG len = 0, ro = 0; char *b = ReadAll(env, &len), *o, *p; char want[300]; BOOL done = FALSE, ok;
    if (!b) b = ReadAll(arc, &len);
    if (!b) return FALSE;
    o = (char *)AllocVec((ULONG)len + 4, MEMF_ANY);
    if (!o) { FreeVec(b); return FALSE; }
    NormPath(path, want, sizeof want);
    for (p = b; *p; )
    {
        char *e = strchr(p, '\n'), line[300], cmp[300]; size_t k = e ? (size_t)(e - p) : strlen(p); int match = 0;
        if (k < sizeof line)
        {
            memcpy(line, p, k); line[k] = 0;
            if (!done)
            {
                if (drawer) { if (!strncmp(line, "@DRAWER=", 8)) { NormPath(line + 8, cmp, sizeof cmp); match = !strcasecmp(cmp, want); } }
                else if (line[0] && line[0] != '@' && line[0] != ';') { NormPath(line, cmp, sizeof cmp); match = !strcasecmp(cmp, want); }
            }
        }
        if (match) done = TRUE;
        else { memcpy(o + ro, p, k); ro += (LONG)k; if (e) o[ro++] = '\n'; }
        if (!e) break;
        p = e + 1;
    }
    ok = done ? WriteBoth(env, arc, o, ro) : FALSE;
    FreeVec(o); FreeVec(b);
    return ok;
}

BOOL Edit_PrefsAdd(const char *env, const char *arc, const char *line)
{
    LONG len = 0; char *b = ReadAll(env, &len), *o, *p; BOOL ok; size_t ll = strlen(line);
    if (!b) b = ReadAll(arc, &len);
    if (!b)                                                              /* no file yet: start one with the header */
    {
        b = (char *)AllocVec(PREFS_MAX + 2, MEMF_ANY);
        if (!b) return FALSE;
        strcpy(b, "BOING_PREFS\n"); len = (LONG)strlen(b);
    }
    for (p = b; *p; )
    {
        char *e = strchr(p, '\n'); size_t k = e ? (size_t)(e - p) : strlen(p);
        if (k > 0 && p[k - 1] == '\r') k--;
        if (k == ll && !strncasecmp(p, line, k)) { FreeVec(b); return TRUE; }          /* already there */
        if (!e) break;
        p = e + 1;
    }
    o = (char *)AllocVec((ULONG)len + (ULONG)ll + 4, MEMF_ANY);
    if (!o) { FreeVec(b); return FALSE; }
    memcpy(o, b, (size_t)len);
    if (len > 0 && o[len - 1] != '\n') o[len++] = '\n';
    memcpy(o + len, line, ll); len += (LONG)ll; o[len++] = '\n';
    ok = WriteBoth(env, arc, o, len);
    FreeVec(o); FreeVec(b);
    return ok;
}

ULONG Edit_Tenths(void)
{
    ULONG s = 0, m = 0;
    CurrentTime(&s, &m);
    return s * 10 + m / 100000;
}

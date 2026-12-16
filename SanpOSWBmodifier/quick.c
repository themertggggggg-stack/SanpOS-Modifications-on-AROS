/*
 * quick.c - SanpOS Quick Search.
 *
 * Ctrl+Space (or "Quick search" in the SanpOS menu) opens a glass card in the middle of the screen with a blue glow.
 * Type to find programs, drawers and files that have an icon, or a sum ("12*7" -> 84); Up/Down choose, Return opens,
 * Esc closes.  Two processes of SanpOSWBmodifier:
 *   quick_hot_main  - a Commodities broker that only waits for the hot key (ENV:Quick.hotkey, default "ctrl space")
 *   quick_main      - the card itself (starts, shows the card, ends)
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dostags.h>
#include <dos/dosextens.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <devices/inputevent.h>
#include <utility/tagitem.h>
#include <libraries/commodities.h>
#include <workbench/workbench.h>
#include <workbench/icon.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/icon.h>
/* the top bar's settings (defined in topbar.c; must match struct Cfg in topbar.h) */
struct Cfg { LONG blur, tint, corner, height, anim, speed, clock, hour24, light, menu, noblur; ULONG color; };
extern struct Cfg C;
#include <proto/workbench.h>
#include <proto/commodities.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "wbmod.h"
#include "glass.h"
#include "icon64.h"
#include "qs_font.h"

#define MAXENT 3000
#define MAXROWS 7
#define PATHL 200
#define NAMEL 56
#define ROWH 52
#define INPUTH 72
#define CARDW 680
#define MARG 56                                    /* room around the card for the glow */
#define ICON 36
#define CONFA 148
#define MAXALL 64
#define MAXWIDE 8000

struct Ent { char path[PATHL]; char name[NAMEL]; char lname[NAMEL]; char kind; };   /* kind: 'A' app, 'D' drawer, 'F' file */
static struct Ent *ents = NULL;
static int nEnts = 0;

/* ---------------------------------------------------------------- the index */
static BOOL Exists(const char *p)
{
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    if (!l) return FALSE;
    UnLock(l);
    return TRUE;
}

static BOOL EndsInfo(const char *s)
{
    size_t n = strlen(s);
    return n > 5 && !strcasecmp(s + n - 5, ".info");
}

static void AddEnt(const char *path, const char *name, char kind)
{
    int i;
    char *q;
    if (nEnts >= MAXENT) return;
    for (i = 0; i < nEnts; i++) if (!strcasecmp(ents[i].path, path)) return;
    strncpy(ents[nEnts].path, path, PATHL - 1); ents[nEnts].path[PATHL - 1] = 0;
    strncpy(ents[nEnts].name, name, NAMEL - 1); ents[nEnts].name[NAMEL - 1] = 0;
    for (q = ents[nEnts].name; *q; q++) if (*q == '_') *q = ' ';
    for (i = 0; ents[nEnts].name[i]; i++) ents[nEnts].lname[i] = (char)tolower((unsigned char)ents[nEnts].name[i]);
    ents[nEnts].lname[i] = 0;
    ents[nEnts].kind = kind;
    nEnts++;
}

static void ScanDir(const char *dir, int depth, char fileKind)
{
    BPTR l = Lock((STRPTR)dir, SHARED_LOCK);
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!l || !fib) { if (l) UnLock(l); if (fib) FreeDosObject(DOS_FIB, fib); return; }
    if (Examine(l, fib) && fib->fib_DirEntryType > 0)
    {
        while (ExNext(l, fib) && nEnts < MAXENT)
        {
            char full[PATHL], inf[PATHL + 8];
            BOOL isdir = fib->fib_DirEntryType > 0, has;
            if (EndsInfo((char *)fib->fib_FileName) || !strcasecmp((char *)fib->fib_FileName, "Disk")) continue;
            strncpy(full, dir, PATHL - 1); full[PATHL - 1] = 0;
            if (!AddPart((STRPTR)full, fib->fib_FileName, PATHL)) continue;
            snprintf(inf, sizeof inf, "%s.info", full);
            has = Exists(inf);
            if (isdir)
            {
                if (has) AddEnt(full, (char *)fib->fib_FileName, 'D');
                if (depth > 0) ScanDir(full, depth - 1, fileKind);
            }
            else if (has) AddEnt(full, (char *)fib->fib_FileName, fileKind);
        }
    }
    FreeDosObject(DOS_FIB, fib);
    UnLock(l);
}

static void AddLauncherLists(void)                  /* whatever is on the launchers is worth finding */
{
    static const char *files[] = { "ENV:Iconbar.prefs", "ENV:Iconbar2.prefs", "ENVARC:Iconbar.prefs", NULL };
    int f;
    for (f = 0; files[f]; f++)
    {
        BPTR fh = Open((STRPTR)files[f], MODE_OLDFILE);
        char line[PATHL + 64];
        if (!fh) continue;
        if (FGets(fh, (STRPTR)line, sizeof line))
            while (FGets(fh, (STRPTR)line, sizeof line))
            {
                char *semi, *nl = line + strlen(line);
                while (nl > line && (nl[-1] == '\n' || nl[-1] == '\r' || nl[-1] == ' ')) *--nl = 0;
                if (!line[0] || line[0] == '@') continue;
                semi = strchr(line, ';');
                if (semi) *semi = 0;
                if (Exists(line)) AddEnt(line, semi && semi[1] ? semi + 1 : (char *)FilePart((STRPTR)line), strchr(line, ':') && line[strlen(line) - 1] == ':' ? 'D' : 'A');
            }
        Close(fh);
    }
}

static void BuildIndex(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR oldWin = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;                    /* no "Please insert volume..." requesters for drives that are not there */
    static const char *progs[] = { "SYS:Utilities", "SYS:System", "SYS:Tools", "SYS:Prefs", "SYS:Programs", "SYS:Games", "SYS:Extras", "SYS:Apps", NULL };
    int i;
    if (!ents) ents = (struct Ent *)AllocVec(sizeof(struct Ent) * MAXENT, MEMF_CLEAR);
    nEnts = 0;
    if (!ents) return;
    AddLauncherLists();
    for (i = 0; progs[i]; i++) ScanDir(progs[i], 1, 'A');
    ScanDir("SYS:", 1, 'F');
    ScanDir("Work:", 2, 'F');
    me->pr_WindowPtr = oldWin;
}

/* ---------------------------------------------------------------- matching */
struct Hit { int idx; int score; };
static const struct Ent *cmpBase = NULL;

static int Score(const struct Ent *e, const char *q, int ql)
{
    const char *p = strstr(e->lname, q), *s;
    int qi = 0;
    if (p)
    {
        if (p == e->lname) return (int)strlen(e->lname) == ql ? 100 : 80;
        if (p[-1] == ' ' || p[-1] == '-') return 60;
        return 40 - (int)(p - e->lname > 20 ? 20 : p - e->lname);
    }
    for (s = e->lname; *s && qi < ql; s++) if (*s == q[qi]) qi++;     /* letters in order */
    return qi == ql && ql >= 3 ? 12 : 0;
}

static int HitCmp(const void *a, const void *b)
{
    const struct Hit *x = (const struct Hit *)a, *y = (const struct Hit *)b;
    if (x->score != y->score) return y->score - x->score;
    return strcmp(cmpBase[x->idx].lname, cmpBase[y->idx].lname);
}

/* ---------------------------------------------------------------- a small calculator: + - * / % ^ ( ) pi */
static const char *cp;
static int cerr;
static double CExpr(void);
static void CSkip(void) { while (*cp == ' ') cp++; }
static double CPrim(void)
{
    double v = 0;
    CSkip();
    if (*cp == '(') { cp++; v = CExpr(); CSkip(); if (*cp == ')') cp++; else cerr = 1; return v; }
    if (!strncasecmp(cp, "pi", 2)) { cp += 2; return 3.14159265358979; }
    if (isdigit((unsigned char)*cp) || *cp == '.') { char *e; v = strtod(cp, &e); cp = e; return v; }
    cerr = 1;
    return 0;
}
static double CUn(void) { CSkip(); if (*cp == '-') { cp++; return -CUn(); } if (*cp == '+') { cp++; return CUn(); } return CPrim(); }
static double CPow(void) { double b = CUn(); CSkip(); if (*cp == '^') { cp++; return pow(b, CPow()); } return b; }
static double CTerm(void)
{
    double v = CPow();
    for (;;)
    {
        CSkip();
        if (*cp == '*' || *cp == 'x' || *cp == 'X') { cp++; v *= CPow(); }
        else if (*cp == '/') { double d; cp++; d = CPow(); if (d == 0) cerr = 1; else v /= d; }
        else if (*cp == '%') { double d; cp++; d = CPow(); if (d == 0) cerr = 1; else v = fmod(v, d); }
        else return v;
    }
}
static double CExpr(void)
{
    double v = CTerm();
    for (;;)
    {
        CSkip();
        if (*cp == '+') { cp++; v += CTerm(); }
        else if (*cp == '-') { cp++; v -= CTerm(); }
        else return v;
    }
}
static BOOL Calc(const char *q, char *out, size_t n)
{
    double v;
    const char *s;
    BOOL op = FALSE, dig = FALSE;
    for (s = q; *s; s++)
    {
        if (isdigit((unsigned char)*s)) dig = TRUE;
        if (strchr("+-*/%^(x", *s) && s != q) op = TRUE;
    }
    if (!dig || !op) return FALSE;
    cp = q; cerr = 0;
    v = CExpr(); CSkip();
    if (cerr || *cp) return FALSE;
    if (fabs(v) < 1e15 && v == floor(v)) snprintf(out, n, "= %.0f", v);
    else snprintf(out, n, "= %.10g", v);
    return TRUE;
}

/* ---------------------------------------------------------------- drawing */
static float sdf(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - r;
}
static float cl01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

static LONG RW, RH, rX, rY;                         /* the captured region on the screen */
static LONG cardX, cardY, cardH;                    /* the card inside the region */
static UBYTE *clean = NULL, *blurred = NULL, *work = NULL;

static UBYTE cTx[3] = { 244, 246, 252 }, cDim[3] = { 150, 160, 182 };
/* the accent colours; they follow the wallpaper (Accent_FromWallpaper), blue when the wallpaper has no colour */
static UBYTE cBlue[3] = { 56, 140, 255 }, cBlueHi[3] = { 120, 185, 255 }, cSel[3] = { 30, 82, 190 }, cBlueBtn[3] = { 46, 112, 236 }, cGlowC[3] = { 70, 150, 255 };
static UBYTE tintR = 10, tintG = 26, tintB = 66;

static const QsGlyph *Glyph(int face, unsigned char ch)
{
    int i = (ch >= 32 && ch <= 126) ? ch - 32 : ((ch >= 160) ? 95 + (ch - 160) : -1);
    if (i < 0 || i >= QSFACES[face].count) i = '?' - 32;
    return &QSFACES[face].g[i];
}
static LONG TextW(int face, const char *s)
{
    LONG a = 0;
    for (; *s; s++) a += Glyph(face, (unsigned char)*s)->adv16;
    return a / 16;
}
static float gA = 1.0f;
static LONG clipB = 100000;
static LONG DrawS(UBYTE *buf, int face, LONG x, LONG baseY, const char *s, const UBYTE *c, LONG maxw, float alpha)
{
    const QsFace *f = &QSFACES[face];
    char tmp[PATHL];
    LONG pen16 = 0;
    const char *p;
    strncpy(tmp, s, sizeof(tmp) - 4); tmp[sizeof(tmp) - 4] = 0;
    if (maxw > 0 && TextW(face, tmp) > maxw)
    {
        size_t n = strlen(tmp);
        while (n > 1 && TextW(face, tmp) + TextW(face, "...") > maxw) tmp[--n] = 0;
        strcat(tmp, "...");
    }
    for (p = tmp; *p; p++)
    {
        const QsGlyph *g = Glyph(face, (unsigned char)*p);
        LONG gx = x + pen16 / 16 + g->bx, gy = baseY + g->by, xx, yy;
        for (yy = 0; yy < g->h; yy++)
        {
            LONG py = gy + yy;
            if (py < 0 || py >= RH || py >= clipB) continue;
            for (xx = 0; xx < g->w; xx++)
            {
                LONG px = gx + xx;
                int a = (int)(f->bits[g->off + (size_t)yy * g->w + xx] * alpha * gA);
                UBYTE *d; int k;
                if (!a || px < 0 || px >= RW) continue;
                d = buf + ((size_t)py * RW + px) * 3;
                for (k = 0; k < 3; k++) d[k] = (UBYTE)((d[k] * (255 - a) + c[k] * a) / 255);
            }
        }
        pen16 += g->adv16;
    }
    return pen16 / 16;
}

static void Blend(UBYTE *buf, LONG x, LONG y, const UBYTE *c, float a)
{
    UBYTE *p; int k;
    a *= gA;
    if (a <= 0 || x < 0 || y < 0 || x >= RW || y >= RH || y >= clipB) return;
    p = buf + ((size_t)y * RW + x) * 3;
    for (k = 0; k < 3; k++) p[k] = (UBYTE)(p[k] + (c[k] - p[k]) * a + 0.5f);
}
static void RRect(UBYTE *buf, float x0, float y0, float w, float h, float r, const UBYTE *c, float alpha)
{
    LONG xx, yy;
    float cx = x0 + w / 2, cy = y0 + h / 2;
    for (yy = (LONG)y0 - 1; yy < (LONG)(y0 + h) + 2; yy++)
        for (xx = (LONG)x0 - 1; xx < (LONG)(x0 + w) + 2; xx++)
            Blend(buf, xx, yy, c, alpha * cl01(0.5f - sdf(xx + 0.5f, yy + 0.5f, cx, cy, w / 2, h / 2, r)));
}
static void Seg(UBYTE *buf, float ax, float ay, float bx, float by, float th, const UBYTE *c)
{
    LONG xx, yy, x0 = (LONG)(ax < bx ? ax : bx) - 3, x1 = (LONG)(ax > bx ? ax : bx) + 3, y0 = (LONG)(ay < by ? ay : by) - 3, y1 = (LONG)(ay > by ? ay : by) + 3;
    float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
    for (yy = y0; yy <= y1; yy++)
        for (xx = x0; xx <= x1; xx++)
        {
            float px = xx + 0.5f - ax, py = yy + 0.5f - ay, t = l2 > 0 ? (px * dx + py * dy) / l2 : 0, d;
            t = cl01(t);
            d = sqrtf((px - t * dx) * (px - t * dx) + (py - t * dy) * (py - t * dy)) - th / 2;
            Blend(buf, xx, yy, c, cl01(0.5f - d));
        }
}
static void Ring(UBYTE *buf, float cx, float cy, float r, float th, const UBYTE *c)
{
    LONG xx, yy;
    for (yy = (LONG)(cy - r - th) - 1; yy <= (LONG)(cy + r + th) + 1; yy++)
        for (xx = (LONG)(cx - r - th) - 1; xx <= (LONG)(cx + r + th) + 1; xx++)
        {
            float d = fabsf(sqrtf((xx + 0.5f - cx) * (xx + 0.5f - cx) + (yy + 0.5f - cy) * (yy + 0.5f - cy)) - r) - th / 2;
            Blend(buf, xx, yy, c, cl01(0.5f - d));
        }
}

/* ---------------------------------------------------------------- rows: everything the list can show */
enum { R_OPEN, R_CALC, R_URL, R_ACT, R_SYS, R_WEB, R_HINT };
enum { V_NONE, V_DELETE, V_ZIP, V_UNZIP, V_RENAME, V_COPY, V_OPENV, V_EDIT, V_WEB, V_SHUT, V_REBOOT };
enum { G_NONE, G_X, G_ZIP, G_UNZIP, G_PEN, G_COPY, G_GLOBE, G_POWER, G_EQ, G_INFO, G_CHECK, G_FILE, G_DIR };
enum { M_SEARCH, M_CONFIRM, M_TOAST };

struct Row {
    int type, verb, glyph, ent;
    BOOL red, ovr;
    char kind;                      /* 'A' app, 'D' drawer, 'F' file */
    char vt[16];                    /* verb word, drawn in colour */
    char name[PATHL];
    char sub[PATHL];                /* second line (small) */
    char path[PATHL];               /* the target */
    char arg[PATHL];                /* destination, url, or the program that opens it */
    char op[28];                    /* "Opens with ..." label */
    char title[PATHL], btn[24], warn[48];
};
static struct Row rows[MAXALL];
static int nRows = 0, sel = 0, topRow = 0, moreCount = 0;
static int qlen = 0, caretOn = 1, mode = M_SEARCH, btnSel = 0, toastTicks = 0;
static char query[80];
static BOOL toastErr = FALSE, gDone = FALSE, gLaunchStyle = FALSE;
static struct Row pend;
static int postKind = 0;            /* 1 open with Workbench, 2 browser, 3 shut down, 4 restart, 5 program + file */
static char postA[PATHL], postB[PATHL];
static char toastMsg[PATHL];
static float animH = INPUTH;
static unsigned char *rowIcon[MAXROWS + 1];
static int rowIconFor[MAXROWS + 1];
static struct Screen *scr = NULL;
static struct Window *curWin = NULL;
static UBYTE *amask = NULL, *disp = NULL;
static LONG gx0, gy0, gx1, gy1;

static void Cpy(char *d, const char *s, size_t n) { strncpy(d, s, n - 1); d[n - 1] = 0; }
static struct Row *NewRow(int type)
{
    struct Row *r;
    if (nRows >= MAXALL) { moreCount++; return NULL; }
    r = &rows[nRows++];
    memset(r, 0, sizeof *r);
    r->type = type; r->ent = -1;
    return r;
}
static int VisRows(void) { int v = nRows - topRow; return v > MAXROWS ? MAXROWS : (v < 0 ? 0 : v); }

static void FreeRowIcons(void)
{
    int i;
    for (i = 0; i <= MAXROWS; i++) { Icon64_Free(rowIcon[i]); rowIcon[i] = NULL; rowIconFor[i] = -2; }
}

/* ---------------------------------------------------------------- small file helpers */
static BOOL IsDir(const char *p)
{
    BOOL d = FALSE;
    BPTR l = Lock((STRPTR)p, SHARED_LOCK);
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (l && fib && Examine(l, fib)) d = fib->fib_DirEntryType > 0;
    if (fib) FreeDosObject(DOS_FIB, fib);
    if (l) UnLock(l);
    return d;
}
static BOOL IsFile(const char *p) { return Exists(p) && !IsDir(p); }

static const char *Ext(const char *name)            /* "png" of "a.PNG", else "" */
{
    const char *d = strrchr(name, '.');
    return d && d[1] ? d + 1 : "";
}
static BOOL HasExt(const char *name, const char *ext)
{
    const char *e = Ext(name);
    return *e && !strcasecmp(e, ext);
}

/* ---------------------------------------------------------------- the wide index (any file, no icon needed): built when a command needs it */
static struct Ent *wide = NULL;
static int nWide = 0;
static BOOL wideBuilt = FALSE;

static void AddWide(const char *path, const char *name, char kind)
{
    int i;
    if (nWide >= MAXWIDE) return;
    Cpy(wide[nWide].path, path, PATHL); Cpy(wide[nWide].name, name, NAMEL);
    for (i = 0; wide[nWide].name[i]; i++) wide[nWide].lname[i] = (char)tolower((unsigned char)wide[nWide].name[i]);
    wide[nWide].lname[i] = 0;
    wide[nWide].kind = kind;
    nWide++;
}
static BOOL SysSkip(const char *n)
{
    static const char *s[] = { "C", "Libs", "Devs", "Classes", "L", "S", "Fonts", "Storage", "Locale", "Rexxc", "Kickstart", NULL };
    int i;
    for (i = 0; s[i]; i++) if (!strcasecmp(s[i], n)) return TRUE;
    return FALSE;
}
static void ScanWideDir(const char *dir, int depth, BOOL top)
{
    BPTR l = Lock((STRPTR)dir, SHARED_LOCK);
    struct FileInfoBlock *fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!l || !fib) { if (l) UnLock(l); if (fib) FreeDosObject(DOS_FIB, fib); return; }
    if (Examine(l, fib) && fib->fib_DirEntryType > 0)
        while (ExNext(l, fib) && nWide < MAXWIDE)
        {
            char full[PATHL];
            BOOL isdir = fib->fib_DirEntryType > 0;
            if (EndsInfo((char *)fib->fib_FileName) || !strcasecmp((char *)fib->fib_FileName, "Disk")) continue;
            if (top && isdir && SysSkip((char *)fib->fib_FileName)) continue;
            Cpy(full, dir, PATHL);
            if (!AddPart((STRPTR)full, fib->fib_FileName, PATHL)) continue;
            AddWide(full, (char *)fib->fib_FileName, isdir ? 'D' : 'F');
            if (isdir && depth > 0) ScanWideDir(full, depth - 1, FALSE);
        }
    FreeDosObject(DOS_FIB, fib);
    UnLock(l);
}
static void SetBusy(BOOL on)
{
    struct TagItem t[2];
    if (!curWin) return;
    t[0].ti_Tag = on ? WA_BusyPointer : TAG_DONE; t[0].ti_Data = on ? TRUE : 0;
    t[1].ti_Tag = TAG_DONE; t[1].ti_Data = 0;
    SetWindowPointerA(curWin, t);
}
static void EnsureWide(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR oldWin = me->pr_WindowPtr;
    if (wideBuilt) return;
    wideBuilt = TRUE;
    if (!wide) wide = (struct Ent *)AllocVec(sizeof(struct Ent) * MAXWIDE, MEMF_CLEAR);
    if (!wide) return;
    SetBusy(TRUE);
    me->pr_WindowPtr = (APTR)-1;
    nWide = 0;
    ScanWideDir("Work:", 3, FALSE);
    ScanWideDir("RAM:", 2, FALSE);
    ScanWideDir("SYS:", 3, TRUE);
    me->pr_WindowPtr = oldWin;
    SetBusy(FALSE);
}

/* every file on the disks, scanned once per card and kept ("find .png" filters this on every key, so typing never rescans) */
#define MAXXC 12000
static struct Ent *xc = NULL;
static int nXc = 0, extScanned = 0;
static BOOL xcBuilt = FALSE;
static void ExtDir(const char *dir, int depth, BOOL top)
{
    BPTR l;
    struct FileInfoBlock *fib;
    if (extScanned > 40000 || nXc >= MAXXC) return;
    l = Lock((STRPTR)dir, SHARED_LOCK);
    fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
    if (!l || !fib) { if (l) UnLock(l); if (fib) FreeDosObject(DOS_FIB, fib); return; }
    if (Examine(l, fib) && fib->fib_DirEntryType > 0)
        while (ExNext(l, fib) && extScanned < 40000 && nXc < MAXXC)
        {
            char full[PATHL];
            BOOL isdir = fib->fib_DirEntryType > 0;
            extScanned++;
            if (EndsInfo((char *)fib->fib_FileName)) continue;
            if (top && isdir && SysSkip((char *)fib->fib_FileName)) continue;
            Cpy(full, dir, PATHL);
            if (!AddPart((STRPTR)full, fib->fib_FileName, PATHL)) continue;
            if (isdir) { if (depth > 0) ExtDir(full, depth - 1, FALSE); }
            else if (*Ext((char *)fib->fib_FileName))
            {
                int i;
                struct Ent *e = &xc[nXc++];
                Cpy(e->path, full, PATHL); Cpy(e->name, (char *)fib->fib_FileName, NAMEL);
                for (i = 0; e->name[i]; i++) e->lname[i] = (char)tolower((unsigned char)e->name[i]);
                e->lname[i] = 0; e->kind = 'F';
            }
        }
    FreeDosObject(DOS_FIB, fib);
    UnLock(l);
}
static void BuildExtCache(void)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR oldWin = me->pr_WindowPtr;
    if (xcBuilt) return;
    xcBuilt = TRUE;
    if (!xc) xc = (struct Ent *)AllocVec(sizeof(struct Ent) * MAXXC, MEMF_CLEAR);
    if (!xc) return;
    SetBusy(TRUE);
    me->pr_WindowPtr = (APTR)-1;
    extScanned = 0; nXc = 0;
    ExtDir("Work:", 8, FALSE);
    ExtDir("RAM:", 6, FALSE);
    ExtDir("SYS:", 6, TRUE);
    me->pr_WindowPtr = oldWin;
    SetBusy(FALSE);
}

/* ---------------------------------------------------------------- which program opens what */
static BOOL ExeOf(const struct Ent *e, char *out)       /* a program file, or the program inside an app drawer */
{
    char t[PATHL], nm[NAMEL];
    int i, j = 0;
    if (IsFile(e->path)) { Cpy(out, e->path, PATHL); return TRUE; }
    for (i = 0; e->name[i] && j < NAMEL - 1; i++) if (e->name[i] != ' ') nm[j++] = e->name[i];
    nm[j] = 0;
    Cpy(t, e->path, PATHL);
    if (AddPart((STRPTR)t, (STRPTR)nm, PATHL) && IsFile(t)) { Cpy(out, t, PATHL); return TRUE; }
    Cpy(t, e->path, PATHL);
    if (AddPart((STRPTR)t, (STRPTR)e->name, PATHL) && IsFile(t)) { Cpy(out, t, PATHL); return TRUE; }
    return FALSE;
}
static BOOL FindApp(const char *k1, const char *k2, const char *k3, char *exe)
{
    int i;
    for (i = 0; i < nEnts; i++)
    {
        const struct Ent *e = &ents[i];
        if (e->kind == 'F') continue;
        if ((k1 && strstr(e->lname, k1)) || (k2 && strstr(e->lname, k2)) || (k3 && strstr(e->lname, k3)))
            if (ExeOf(e, exe)) return TRUE;
    }
    return FALSE;
}
static BOOL InWords(const char *list, const char *w)
{
    size_t n = strlen(w);
    const char *p = list;
    while ((p = strstr(p, w)))
    {
        if ((p == list || p[-1] == ' ') && (p[n] == ' ' || p[n] == 0)) return TRUE;
        p += n;
    }
    return FALSE;
}
/* fills label + program for a path; FALSE = open it the normal Workbench way */
static BOOL OpenerFor(const char *path, char kind, BOOL edit, char *label, char *exe)
{
    char ext[12];
    const char *e;
    int i;
    if (kind == 'D')
    {
        if (FindApp("directory surfer", "directorysurfer", "dirsurfer", exe)) { strcpy(label, "Directory Surfer"); return TRUE; }
        return FALSE;
    }
    e = Ext(FilePart((STRPTR)path));
    if (!*e || strlen(e) > 8) return FALSE;
    for (i = 0; e[i]; i++) ext[i] = (char)tolower((unsigned char)e[i]);
    ext[i] = 0;
    if (InWords("png jpg jpeg gif bmp webp tga ico ppm pnm tif tiff", ext))
    {
        if (edit && FindApp("photocraft", "photo craft", NULL, exe)) { strcpy(label, "PhotoCraft"); return TRUE; }
        if (FindApp("media player", "mediaplayer", "sanpos media", exe)) { strcpy(label, "Media Player"); return TRUE; }
        if (FindApp("photocraft", "photo craft", NULL, exe)) { strcpy(label, "PhotoCraft"); return TRUE; }
        return FALSE;
    }
    if (InWords("mp3 wav ogg flac aac m4a wma mp4 mkv avi webm mov mpg mpeg m4v mid midi", ext))
    { if (FindApp("media player", "mediaplayer", "sanpos media", exe)) { strcpy(label, "Media Player"); return TRUE; } return FALSE; }
    if (InWords("docx doc rtf odt", ext))
    { if (FindApp("wordcraft", "word craft", NULL, exe)) { strcpy(label, "WordCraft"); return TRUE; } return FALSE; }
    if (InWords("xlsx xls csv ods", ext))
    { if (FindApp("gridcraft", "grid craft", NULL, exe)) { strcpy(label, "GridCraft"); return TRUE; } return FALSE; }
    if (InWords("pptx ppt odp", ext))
    { if (FindApp("deckcraft", "deck craft", NULL, exe)) { strcpy(label, "DeckCraft"); return TRUE; } return FALSE; }
    if (!strcmp(ext, "pdf"))
    { if (FindApp("pdfcraft", "pdf craft", NULL, exe)) { strcpy(label, "PdfCraft"); return TRUE; } return FALSE; }
    return FALSE;
}
static BOOL FindBrowser(char *out)
{
    static const char *cand[] = { "SYS:Tools/OWB/OWB", "SYS:Programs/OWB/OWB", "SYS:Extras/Internet/OWB/OWB", "SYS:Extras/Web/OWB/OWB", "SYS:Utilities/OWB/OWB",
        "SYS:Programs/Meridian/Meridian", "SYS:Programs/OWB", "SYS:Extras/Internet/OWB", NULL };
    BPTR f = Open((STRPTR)"ENV:Quick.browser", MODE_OLDFILE);
    int i;
    if (!f) f = Open((STRPTR)"ENVARC:Quick.browser", MODE_OLDFILE);
    if (f)
    {
        char line[PATHL];
        BOOL ok = FALSE;
        if (FGets(f, (STRPTR)line, sizeof line))
        {
            char *nl = line + strlen(line);
            while (nl > line && (nl[-1] == '\n' || nl[-1] == '\r' || nl[-1] == ' ')) *--nl = 0;
            if (IsFile(line)) { Cpy(out, line, PATHL); ok = TRUE; }
        }
        Close(f);
        if (ok) return TRUE;
    }
    for (i = 0; cand[i]; i++) if (IsFile(cand[i])) { Cpy(out, cand[i], PATHL); return TRUE; }
    return FindApp("owb", "odyssey", "meridian web", out);
}

/* ---------------------------------------------------------------- reading what the user typed */
#define MAXW 12
static char W[MAXW][80];
static int nW;
static void Tokenize(const char *q)
{
    nW = 0;
    while (*q && nW < MAXW)
    {
        int n = 0;
        while (*q == ' ') q++;
        if (!*q) break;
        while (*q && *q != ' ' && n < 79) W[nW][n++] = *q++;
        W[nW][n] = 0; nW++;
    }
}
static BOOL InList(const char **l, const char *s) { for (; *l; l++) if (!strcasecmp(*l, s)) return TRUE; return FALSE; }
static void Join(int a, int b, char *out, size_t n)
{
    int i;
    out[0] = 0;
    for (i = a; i < b; i++) { if (i > a) strncat(out, " ", n - strlen(out) - 1); strncat(out, W[i], n - strlen(out) - 1); }
}
static const char *fillers[] = { "please", "pls", "plz", "can", "you", "could", "would", "hey", "quick", "just", "now", "and", "then", NULL };
static const char *articles[] = { "the", "my", "a", "an", "this", "that", "some", "all", NULL };
static const char *nouns[] = { "folder", "drawer", "directory", "dir", "file", "app", "program", "named", "called", NULL };

static int VerbOf(const char *w)
{
    static const struct { const char *w; int v; } t[] = {
        { "delete", V_DELETE }, { "del", V_DELETE }, { "remove", V_DELETE }, { "rm", V_DELETE }, { "trash", V_DELETE }, { "erase", V_DELETE },
        { "zip", V_ZIP }, { "compress", V_ZIP }, { "archive", V_ZIP }, { "pack", V_ZIP },
        { "unzip", V_UNZIP }, { "extract", V_UNZIP }, { "unpack", V_UNZIP }, { "decompress", V_UNZIP }, { "unarchive", V_UNZIP },
        { "rename", V_RENAME }, { "ren", V_RENAME },
        { "copy", V_COPY }, { "cp", V_COPY }, { "duplicate", V_COPY }, { "clone", V_COPY },
        { "open", V_OPENV }, { "launch", V_OPENV }, { "start", V_OPENV }, { "run", V_OPENV }, { "go", V_OPENV }, { "visit", V_OPENV },
        { "browse", V_OPENV }, { "find", V_OPENV }, { "play", V_OPENV }, { "view", V_OPENV }, { "watch", V_OPENV }, { "listen", V_OPENV },
        { "edit", V_EDIT },
        { "google", V_WEB }, { "web", V_WEB },
        { NULL, 0 } };
    int i;
    for (i = 0; t[i].w; i++) if (!strcasecmp(t[i].w, w)) return t[i].v;
    return V_NONE;
}

static BOOL IsUrl(const char *t, char *url, size_t n)
{
    static const char *tlds[] = { "com", "net", "org", "io", "dev", "app", "edu", "gov", "co", "uk", "de", "fr", "tr", "ru", "jp", "cn", "tv", "me", "ai",
        "xyz", "us", "ca", "au", "eu", "nl", "gg", NULL };
    const char *hend, *p, *lastdot = NULL;
    char tld[12];
    size_t len = strlen(t), tl;
    int i;
    if (len < 4 || strchr(t, '"')) return FALSE;
    if (!strncasecmp(t, "http://", 7) || !strncasecmp(t, "https://", 8)) { Cpy(url, t, n); return TRUE; }
    if (!strncasecmp(t, "www.", 4) && len > 5) { snprintf(url, n, "https://%s", t); return TRUE; }
    for (hend = t; *hend && *hend != '/' && *hend != ':' && *hend != '?'; hend++) ;
    for (p = t; p < hend; p++)
    {
        if (*p == '.') lastdot = p;
        else if (!isalnum((unsigned char)*p) && *p != '-') return FALSE;
    }
    if (!lastdot || lastdot == t) return FALSE;
    tl = (size_t)(hend - lastdot - 1);
    if (tl < 2 || tl > 10) return FALSE;
    for (i = 0; i < (int)tl; i++) tld[i] = (char)tolower((unsigned char)lastdot[1 + i]);
    tld[tl] = 0;
    for (i = 0; tlds[i]; i++) if (!strcmp(tlds[i], tld)) { snprintf(url, n, "https://%s", t); return TRUE; }
    return FALSE;
}
static void Encode(const char *s, char *o, size_t n)
{
    size_t k = 0;
    for (; *s && k + 4 < n; s++)
    {
        if (isalnum((unsigned char)*s) || *s == '-' || *s == '_' || *s == '.') o[k++] = *s;
        else if (*s == ' ') o[k++] = '+';
        else { snprintf(o + k, 4, "%%%02X", (unsigned char)*s); k += 3; }
    }
    o[k] = 0;
}

/* ---------------------------------------------------------------- building the rows */
static void HintRow(const char *text)
{
    struct Row *r = NewRow(R_HINT);
    if (!r) return;
    r->glyph = G_INFO; Cpy(r->name, text, PATHL);
}
static void SysRow(BOOL restart)
{
    struct Row *r = NewRow(R_SYS);
    if (!r) return;
    r->verb = restart ? V_REBOOT : V_SHUT; r->glyph = G_POWER; r->red = TRUE;
    Cpy(r->vt, restart ? "Restart" : "Shut down", 16);
    Cpy(r->name, "SanpOS", PATHL); Cpy(r->sub, "Open apps are checked first", PATHL);
    Cpy(r->title, restart ? "Restart SanpOS?" : "Shut down SanpOS?", PATHL);
    Cpy(r->btn, restart ? "Restart" : "Shut down", 24);
    Cpy(r->warn, "Open apps are listed first.", 48);
    Cpy(r->path, "SanpOS", PATHL);
}
static void UrlRow(const char *shown, const char *url, const char *vt, const char *sub)
{
    struct Row *r = NewRow(R_URL);
    if (!r) return;
    r->glyph = G_GLOBE; Cpy(r->vt, vt, 16); Cpy(r->name, shown, PATHL); Cpy(r->sub, sub, PATHL); Cpy(r->arg, url, PATHL);
}
static void WebRow(const char *terms)
{
    char enc[240], url[300];
    struct Row *r = NewRow(R_WEB);
    if (!r) return;
    Encode(terms, enc, sizeof enc);
    snprintf(url, sizeof url, "https://www.google.com/search?q=%s", enc);
    r->glyph = G_GLOBE; Cpy(r->vt, "Google", 16); Cpy(r->name, terms, PATHL); Cpy(r->sub, "Search the web", PATHL); Cpy(r->arg, url, PATHL);
}
static void SetOpener(struct Row *r, BOOL edit)
{
    char lab[28], exe[PATHL];
    if (OpenerFor(r->path, r->kind, edit, lab, exe)) { Cpy(r->op, lab, 28); Cpy(r->arg, exe, PATHL); }
}

static void AppRows(const char *q, BOOL useWide)
{
    static struct Hit all[MAXENT];
    static struct Hit wall[MAXWIDE];
    char lq[80];
    int i, n = 0, nw = 0, ql = (int)strlen(q);
    if (ql == 0 || ql > 78) return;
    for (i = 0; i < ql; i++) lq[i] = (char)tolower((unsigned char)q[i]);
    lq[ql] = 0;
    for (i = 0; i < nEnts; i++)
    {
        int s = Score(&ents[i], lq, ql);
        if (s > 0)
        {
            s += ents[i].kind == 'A' ? 14 : (ents[i].kind == 'D' ? -6 : 0);          /* apps before drawers */
            if (s < 1) s = 1;
            all[n].idx = i; all[n].score = s; n++;
        }
    }
    cmpBase = ents; qsort(all, (size_t)n, sizeof all[0], HitCmp);
    for (i = 0; i < n && nRows < MAXROWS; i++)
    {
        struct Row *r = NewRow(R_OPEN);
        if (!r) break;
        r->ent = all[i].idx; r->kind = ents[all[i].idx].kind;
        Cpy(r->name, ents[all[i].idx].name, PATHL); Cpy(r->path, ents[all[i].idx].path, PATHL);
        if (r->kind != 'A') SetOpener(r, FALSE);
    }
    if (useWide && wide)
    {
        for (i = 0; i < nWide; i++)
        {
            int s = Score(&wide[i], lq, ql);
            if (s > 0 && !(wide[i].kind == 'D' && s < 60)) { wall[nw].idx = i; wall[nw].score = s + (wide[i].kind == 'F' ? 2 : 0); nw++; }
        }
        cmpBase = wide; qsort(wall, (size_t)nw, sizeof wall[0], HitCmp);
        for (i = 0; i < nw && nRows < MAXROWS; i++)
        {
            struct Row *r;
            int k;
            BOOL dup = FALSE;
            for (k = 0; k < nRows; k++) if (!strcasecmp(rows[k].path, wide[wall[i].idx].path)) dup = TRUE;
            if (dup) continue;
            r = NewRow(R_OPEN);
            if (!r) break;
            r->kind = wide[wall[i].idx].kind;
            r->glyph = r->kind == 'D' ? G_DIR : G_FILE;
            Cpy(r->name, wide[wall[i].idx].name, PATHL); Cpy(r->path, wide[wall[i].idx].path, PATHL);
            { char par[PATHL]; Cpy(par, r->path, PATHL); *PathPart((STRPTR)par) = 0; Cpy(r->sub, par, PATHL); }
            SetOpener(r, FALSE);
        }
    }
}

/* the verbs that act on something: delete, zip, unzip, rename, copy */
static void ZipNames(const char *path, BOOL isdir, char *out)
{
    char base[PATHL];
    char *dot;
    Cpy(base, FilePart((STRPTR)path), PATHL);
    dot = strrchr(base, '.');
    if (!isdir && dot && dot != base) *dot = 0;
    Cpy(out, path, PATHL); *PathPart((STRPTR)out) = 0;
    strncat(base, ".zip", sizeof base - strlen(base) - 1);
    AddPart((STRPTR)out, (STRPTR)base, PATHL);
}
static void UnzipName(const char *path, char *out)
{
    char base[PATHL];
    char *dot;
    Cpy(base, FilePart((STRPTR)path), PATHL);
    dot = strrchr(base, '.');
    if (dot && dot != base) *dot = 0; else strncat(base, "_files", sizeof base - strlen(base) - 1);
    Cpy(out, path, PATHL); *PathPart((STRPTR)out) = 0;
    AddPart((STRPTR)out, (STRPTR)base, PATHL);
}
static BOOL ResolveDrawer(const char *want, char *out)
{
    static struct Hit dh[MAXWIDE];
    char lq[80];
    int i, n = 0, ql = (int)strlen(want);
    if (strchr(want, ':') && IsDir(want)) { Cpy(out, want, PATHL); return TRUE; }
    for (i = 0; i < ql && i < 78; i++) lq[i] = (char)tolower((unsigned char)want[i]);
    lq[i < 78 ? i : 78] = 0; ql = (int)strlen(lq);
    for (i = 0; i < nWide; i++)
        if (wide[i].kind == 'D')
        {
            int s = Score(&wide[i], lq, ql);
            if (s > 0) { dh[n].idx = i; dh[n].score = s; n++; }
        }
    if (!n) return FALSE;
    cmpBase = wide; qsort(dh, (size_t)n, sizeof dh[0], HitCmp);
    Cpy(out, wide[dh[0].idx].path, PATHL);
    return TRUE;
}
static void VerbRows(int verb, const char *target, int bias, const char *dest)
{
    static struct Hit vh[MAXWIDE];
    char lq[80], newdir[PATHL];
    int i, n = 0, ql, shown = 0;
    EnsureWide();
    ql = (int)strlen(target);
    if (ql > 78) ql = 78;
    for (i = 0; i < ql; i++) lq[i] = (char)tolower((unsigned char)target[i]);
    lq[ql] = 0;
    if (verb == V_RENAME && !dest[0]) { HintRow("Rename: say the new name, like  rename notes to ideas"); return; }
    if (verb == V_COPY)
    {
        if (!dest[0]) { HintRow("Copy: say where, like  copy notes to Work:Projects"); return; }
        if (!ResolveDrawer(dest, newdir)) { char m[PATHL]; snprintf(m, sizeof m, "No drawer called \"%s\" found", dest); HintRow(m); return; }
    }
    for (i = 0; i < nWide; i++)
    {
        int s = Score(&wide[i], lq, ql);
        if (s <= 0) continue;
        if (bias == 'D' && wide[i].kind == 'D') s += 30;
        if (bias == 'F' && wide[i].kind == 'F') s += 30;
        if (verb == V_UNZIP && HasExt(wide[i].name, "zip")) s += 25;
        vh[n].idx = i; vh[n].score = s; n++;
    }
    cmpBase = wide; qsort(vh, (size_t)n, sizeof vh[0], HitCmp);
    for (i = 0; i < n && shown < 3; i++)
    {
        const struct Ent *e = &wide[vh[i].idx];
        struct Row *r = NewRow(R_ACT);
        char out[PATHL];
        BOOL isdir = e->kind == 'D';
        if (!r) break;
        shown++;
        r->verb = verb; r->kind = e->kind;
        Cpy(r->name, e->name, PATHL); Cpy(r->path, e->path, PATHL);
        switch (verb)
        {
        case V_DELETE:
            r->glyph = G_X; r->red = TRUE; Cpy(r->vt, "Delete", 16); Cpy(r->sub, e->path, PATHL);
            snprintf(r->title, sizeof r->title, "Delete \"%s\"?", e->name); Cpy(r->btn, "Delete", 24); Cpy(r->warn, "This can't be undone.", 48);
            break;
        case V_ZIP:
            ZipNames(e->path, isdir, out);
            r->glyph = G_ZIP; Cpy(r->vt, "Zip", 16); Cpy(r->arg, out, PATHL);
            snprintf(r->sub, sizeof r->sub, "-> %s", FilePart((STRPTR)out));
            if (Exists(out)) { r->ovr = TRUE; r->red = TRUE; snprintf(r->title, sizeof r->title, "Replace \"%s\"?", FilePart((STRPTR)out)); Cpy(r->btn, "Replace", 24); Cpy(r->warn, "That archive already exists.", 48); }
            break;
        case V_UNZIP:
            UnzipName(e->path, out);
            r->glyph = G_UNZIP; Cpy(r->vt, "Extract", 16); Cpy(r->arg, out, PATHL);
            snprintf(r->sub, sizeof r->sub, "-> %s", FilePart((STRPTR)out));
            if (Exists(out)) { r->ovr = TRUE; r->red = TRUE; snprintf(r->title, sizeof r->title, "Extract into \"%s\"?", FilePart((STRPTR)out)); Cpy(r->btn, "Extract", 24); Cpy(r->warn, "Files may be overwritten.", 48); }
            break;
        case V_RENAME:
            Cpy(out, e->path, PATHL); *PathPart((STRPTR)out) = 0; AddPart((STRPTR)out, (STRPTR)dest, PATHL);
            r->glyph = G_PEN; Cpy(r->vt, "Rename", 16); Cpy(r->arg, out, PATHL);
            snprintf(r->sub, sizeof r->sub, "-> %s", dest);
            if (Exists(out)) { r->ovr = TRUE; r->red = TRUE; snprintf(r->title, sizeof r->title, "\"%s\" already exists", dest); Cpy(r->btn, "Cancel", 24); Cpy(r->warn, "Pick another name.", 48); }
            break;
        case V_COPY:
            Cpy(out, newdir, PATHL); AddPart((STRPTR)out, (STRPTR)e->name, PATHL);
            r->glyph = G_COPY; Cpy(r->vt, "Copy", 16); Cpy(r->arg, out, PATHL);
            snprintf(r->sub, sizeof r->sub, "-> %s", newdir);
            if (Exists(out)) { r->ovr = TRUE; r->red = TRUE; snprintf(r->title, sizeof r->title, "Replace \"%s\"?", e->name); Cpy(r->btn, "Replace", 24); Cpy(r->warn, "It already exists there.", 48); }
            break;
        }
    }
    if (!shown) { char m[PATHL]; snprintf(m, sizeof m, "Nothing called \"%s\" found", target); HintRow(m); }
}

static void Search(void)
{
    int i, ql = qlen, first = 0, verb = V_NONE, bias = 0, a, b, t;
    char lq[80], tgt[PATHL], dst[PATHL], url[300], comp[80];
    nRows = 0; sel = 0; topRow = 0; moreCount = 0;
    for (i = 0; i < ql; i++) lq[i] = (char)tolower((unsigned char)query[i]);
    lq[ql] = 0;
    if (ql == 0) return;

    if (Calc(query, tgt, sizeof tgt))                   /* a sum */
    {
        struct Row *r = NewRow(R_CALC);
        if (r) { r->glyph = G_EQ; Cpy(r->name, tgt, PATHL); }
        return;
    }
    {   /* ".png" or "*.png": every file of that kind */
        const char *e = lq[0] == '*' ? lq + 1 : lq;
        if (e[0] == '.' && strlen(e) >= 2 && strlen(e) <= 8 && !strchr(e + 1, '.') && !strchr(e, ' '))
        {
            BuildExtCache();
            for (i = 0; xc && i < nXc; i++)
                if (HasExt(xc[i].name, e + 1))
                {
                    struct Row *r = NewRow(R_OPEN);
                    char par[PATHL];
                    if (!r) continue;
                    r->kind = 'F'; r->glyph = G_FILE;
                    Cpy(r->name, xc[i].name, PATHL); Cpy(r->path, xc[i].path, PATHL);
                    Cpy(par, xc[i].path, PATHL); *PathPart((STRPTR)par) = 0; Cpy(r->sub, par, PATHL);
                }
            if (!nRows) { char m[PATHL]; snprintf(m, sizeof m, "No %s files found", e); HintRow(m); }
            else for (i = 0; i < nRows; i++) SetOpener(&rows[i], FALSE);
            return;
        }
    }

    Tokenize(query);
    while (first < nW && InList(fillers, W[first])) first++;
    if (first >= nW) first = 0;

    {   /* power */
        int e = nW;
        comp[0] = 0;
        while (e > first + 1 && (!strcasecmp(W[e - 1], "now") || !strcasecmp(W[e - 1], "computer") || !strcasecmp(W[e - 1], "system") ||
               !strcasecmp(W[e - 1], "sanpos") || !strcasecmp(W[e - 1], "pc") || !strcasecmp(W[e - 1], "please"))) e--;
        for (i = first; i < e; i++) strncat(comp, W[i], sizeof comp - strlen(comp) - 1);
        for (i = 0; comp[i]; i++) comp[i] = (char)tolower((unsigned char)comp[i]);
        if (!strcmp(comp, "shutdown") || !strcmp(comp, "poweroff") || !strcmp(comp, "turnoff") || !strcmp(comp, "shutoff")) { SysRow(FALSE); return; }
        if (!strcmp(comp, "restart") || !strcmp(comp, "reboot")) { SysRow(TRUE); return; }
    }

    verb = VerbOf(W[first]);
    if (verb == V_DELETE || verb == V_ZIP || verb == V_UNZIP || verb == V_RENAME || verb == V_COPY)
    {
        a = first + 1; b = nW; t = -1;
        for (i = a; i < nW; i++)
            if (!strcasecmp(W[i], "to") || !strcasecmp(W[i], "into") || !strcasecmp(W[i], "->") || !strcasecmp(W[i], "as")) { t = i; break; }
        if (t >= 0 && (verb == V_RENAME || verb == V_COPY)) { b = t; Join(t + 1, nW, dst, sizeof dst); } else dst[0] = 0;
        while (a < b && (InList(articles, W[a]) || InList(nouns, W[a]))) { if (!strcasecmp(W[a], "drawer") || !strcasecmp(W[a], "folder") || !strcasecmp(W[a], "dir") || !strcasecmp(W[a], "directory")) bias = 'D'; else if (!strcasecmp(W[a], "file")) bias = 'F'; a++; }
        while (b > a && (InList(nouns, W[b - 1]) || InList(articles, W[b - 1]))) { if (!strcasecmp(W[b - 1], "drawer") || !strcasecmp(W[b - 1], "folder") || !strcasecmp(W[b - 1], "dir") || !strcasecmp(W[b - 1], "directory")) bias = 'D'; else if (!strcasecmp(W[b - 1], "file")) bias = 'F'; b--; }
        if (a >= b)
        {
            static const char *vn[] = { "", "Delete", "Zip", "Unzip", "Rename", "Copy" };
            char m[PATHL];
            snprintf(m, sizeof m, "%s what? Type a name, like  %s notes", vn[verb], vn[verb]);
            HintRow(m);
            AppRows(lq, FALSE);
            return;
        }
        Join(a, b, tgt, sizeof tgt);
        VerbRows(verb, tgt, bias, dst);
        return;
    }
    if (verb == V_WEB)
    {
        Join(first + 1, nW, tgt, sizeof tgt);
        if (tgt[0]) WebRow(tgt); else HintRow("Google what? Type something after it");
        return;
    }
    if (verb == V_OPENV || verb == V_EDIT)
    {
        a = first + 1;
        while (a < nW && (InList(articles, W[a]) || InList(nouns, W[a]) || !strcasecmp(W[a], "to") || !strcasecmp(W[a], "up"))) a++;
        if (a < nW)
        {
            Join(a, nW, tgt, sizeof tgt);
            if (a == nW - 1 && IsUrl(W[a], url, sizeof url)) { UrlRow(W[a], url, "Open", "in your web browser"); }
            EnsureWide();
            AppRows(tgt, TRUE);
            if (verb == V_EDIT) for (i = 0; i < nRows; i++) if (rows[i].type == R_OPEN && rows[i].kind == 'F') SetOpener(&rows[i], TRUE);
            if (!nRows) { char m[PATHL]; snprintf(m, sizeof m, "Nothing called \"%s\" found", tgt); HintRow(m); }
            return;
        }
    }

    if (nW - first == 1 && IsUrl(W[first], url, sizeof url)) UrlRow(W[first], url, "Open", "in your web browser");
    {
        const char *e = Ext(query);
        BOOL wantWide = (wideBuilt && wide) && (*e || qlen >= 3);
        AppRows(lq, wantWide);
        if (strlen(comp) >= 4)
        {
            static const char *pw[] = { "shutdown", "poweroff", "restart", "reboot", NULL };
            for (i = 0; pw[i]; i++)
                if (!strncmp(pw[i], comp, strlen(comp))) { SysRow(i >= 2); break; }
        }
    }
    if (!nRows && ql >= 3) WebRow(query);
}



static unsigned char *IconFor(int slot)
{
    const struct Row *r = &rows[topRow + slot];
    if (r->type != R_OPEN || r->ent < 0) return NULL;
    if (rowIconFor[slot] != r->ent)
    {
        struct DiskObject *d;
        Icon64_Free(rowIcon[slot]); rowIcon[slot] = NULL;
        rowIconFor[slot] = r->ent;
        d = GetIconTags((STRPTR)ents[r->ent].path, ICONGETA_RemapIcon, FALSE, TAG_DONE);
        if (d)
        {
            IconControl(d, ICONCTRLA_SetNewIconsSupport, TRUE, TAG_END);
            LayoutIcon(d, scr, NULL);
            rowIcon[slot] = Icon64_Make(d, scr, 0, ICON);
            FreeDiskObject(d);
        }
    }
    return rowIcon[slot];
}

/* ---------------------------------------------------------------- doing things */
static LONG RunWait(const char *cmd, const char *dir)
{
    BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE), out = Open((STRPTR)"NIL:", MODE_NEWFILE), dl = 0;
    LONG rc;
    if (dir) dl = Lock((STRPTR)dir, SHARED_LOCK);
    if (dl) rc = SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, NP_CurrentDir, (IPTR)dl, NP_StackSize, 131072, TAG_DONE);
    else rc = SystemTags((STRPTR)cmd, SYS_Input, (IPTR)in, SYS_Output, (IPTR)out, NP_StackSize, 131072, TAG_DONE);
    if (rc == -1 && dl) UnLock(dl);
    if (in) Close(in);
    if (out) Close(out);
    return rc;
}
static void RunAsync(const char *cmd)
{
    char buf[PATHL * 2 + 80];
    snprintf(buf, sizeof buf, "Run >NIL: <NIL: %s", cmd);
    SystemTags((STRPTR)buf, NP_StackSize, 262144, TAG_DONE);
}
static BOOL HasQuote(const char *s) { return strchr(s, '"') != NULL; }

static BOOL Protected(const char *p)
{
    const char *c = strchr(p, ':');
    if (!c || !c[1] || !strcasecmp(c + 1, "/")) return TRUE;              /* a whole volume */
    if (!strncasecmp(p, "SYS:", 4) && !strchr(c + 1, '/')) return TRUE;   /* a top-level SYS: entry */
    return FALSE;
}
static void KillInfo(const char *path)
{
    char inf[PATHL + 8];
    snprintf(inf, sizeof inf, "%s.info", path);
    if (Exists(inf)) { SetProtection((STRPTR)inf, 0); DeleteFile((STRPTR)inf); }
}
static const char *DoDelete(const struct Row *r, char *ok)
{
    char cmd[PATHL + 40];
    BOOL dir;
    if (Protected(r->path)) return "That one is protected.";
    if (HasQuote(r->path)) return "Can't handle that name.";
    if (!Exists(r->path)) return "It's already gone.";
    dir = IsDir(r->path);
    SetProtection((STRPTR)r->path, 0);
    if (dir) { snprintf(cmd, sizeof cmd, "Delete \"%s\" ALL FORCE QUIET", r->path); RunWait(cmd, NULL); }
    else DeleteFile((STRPTR)r->path);
    KillInfo(r->path);
    if (Exists(r->path)) return "Couldn't delete it. Is it in use?";
    snprintf(ok, PATHL, "Deleted %s", r->name);
    return NULL;
}
static const char *DoZip(const struct Row *r, char *ok)
{
    char parent[PATHL], cmd[PATHL * 2 + 40];
    if (HasQuote(r->path) || HasQuote(r->arg)) return "Can't handle that name.";
    Cpy(parent, r->path, PATHL); *PathPart((STRPTR)parent) = 0;
    if (Exists(r->arg)) { SetProtection((STRPTR)r->arg, 0); DeleteFile((STRPTR)r->arg); }
    snprintf(cmd, sizeof cmd, "zip -r -q \"%s\" \"%s\"", FilePart((STRPTR)r->arg), FilePart((STRPTR)r->path));
    RunWait(cmd, parent);
    if (!Exists(r->arg)) return "Couldn't zip it. Is the zip tool installed?";
    snprintf(ok, PATHL, "Zipped to %s", FilePart((STRPTR)r->arg));
    return NULL;
}
static const char *DoUnzip(const struct Row *r, char *ok)
{
    char parent[PATHL], cmd[PATHL * 2 + 40];
    if (HasQuote(r->path) || HasQuote(r->arg)) return "Can't handle that name.";
    Cpy(parent, r->path, PATHL); *PathPart((STRPTR)parent) = 0;
    snprintf(cmd, sizeof cmd, "unzip -o -q \"%s\" -d \"%s\"", FilePart((STRPTR)r->path), FilePart((STRPTR)r->arg));
    RunWait(cmd, parent);
    if (!Exists(r->arg)) return "Couldn't extract it. Is the unzip tool installed?";
    snprintf(ok, PATHL, "Extracted to %s", FilePart((STRPTR)r->arg));
    return NULL;
}
static const char *DoRename(const struct Row *r, char *ok)
{
    char a[PATHL + 8], b[PATHL + 8];
    if (Protected(r->path)) return "That one is protected.";
    if (Exists(r->arg)) return "That name is taken.";
    if (!Rename((STRPTR)r->path, (STRPTR)r->arg)) return "Couldn't rename it.";
    snprintf(a, sizeof a, "%s.info", r->path); snprintf(b, sizeof b, "%s.info", r->arg);
    if (Exists(a)) Rename((STRPTR)a, (STRPTR)b);
    snprintf(ok, PATHL, "Renamed to %s", FilePart((STRPTR)r->arg));
    return NULL;
}
static const char *DoCopy(const struct Row *r, char *ok)
{
    char cmd[PATHL * 2 + 60], a[PATHL + 8], b[PATHL + 8];
    BOOL dir = IsDir(r->path);
    if (HasQuote(r->path) || HasQuote(r->arg)) return "Can't handle that name.";
    if (dir && !Exists(r->arg)) { BPTR l = CreateDir((STRPTR)r->arg); if (l) UnLock(l); }
    snprintf(cmd, sizeof cmd, "Copy \"%s\" TO \"%s\" %sCLONE QUIET", r->path, r->arg, dir ? "ALL " : "");
    RunWait(cmd, NULL);
    snprintf(a, sizeof a, "%s.info", r->path); snprintf(b, sizeof b, "%s.info", r->arg);
    if (Exists(a)) { snprintf(cmd, sizeof cmd, "Copy \"%s\" TO \"%s\" CLONE QUIET", a, b); RunWait(cmd, NULL); }
    if (!Exists(r->arg)) return "Couldn't copy it.";
    snprintf(ok, PATHL, "Copied %s", r->name);
    return NULL;
}

static void Toast(BOOL err, const char *msg)
{
    mode = M_TOAST; toastErr = err; Cpy(toastMsg, msg, PATHL); toastTicks = err ? 4 : 3; caretOn = 0;
}
static void DoAction(const struct Row *r)
{
    char ok[PATHL];
    const char *err = NULL;
    ok[0] = 0;
    SetBusy(TRUE);
    switch (r->verb)
    {
    case V_DELETE: err = DoDelete(r, ok); break;
    case V_ZIP:    err = DoZip(r, ok); break;
    case V_UNZIP:  err = DoUnzip(r, ok); break;
    case V_RENAME: err = DoRename(r, ok); break;
    case V_COPY:   err = DoCopy(r, ok); break;
    }
    SetBusy(FALSE);
    if (err) Toast(TRUE, err); else Toast(FALSE, ok);
}
static BOOL NeedsConfirm(const struct Row *r)
{
    return r->verb == V_DELETE || r->verb == V_SHUT || r->verb == V_REBOOT || r->ovr;
}
static void ActivateRow(int i)
{
    const struct Row *r;
    if (i < 0 || i >= nRows) return;
    r = &rows[i];
    switch (r->type)
    {
    case R_OPEN:
        if (r->arg[0]) { postKind = 5; Cpy(postA, r->path, PATHL); Cpy(postB, r->arg, PATHL); }
        else { postKind = 1; Cpy(postA, r->path, PATHL); }
        gLaunchStyle = TRUE; gDone = TRUE;
        break;
    case R_URL: case R_WEB:
    {
        char b[PATHL];
        if (!FindBrowser(b)) { Toast(TRUE, "No browser found. Put its path in ENV:Quick.browser"); break; }
        postKind = 2; Cpy(postA, r->arg, PATHL); Cpy(postB, b, PATHL);
        gLaunchStyle = TRUE; gDone = TRUE;
        break;
    }
    case R_SYS:
        pend = *r; mode = M_CONFIRM; btnSel = 0; caretOn = 0;
        break;
    case R_ACT:
        if (r->verb == V_RENAME && r->ovr) break;
        if (NeedsConfirm(r)) { pend = *r; mode = M_CONFIRM; btnSel = 0; caretOn = 0; }
        else DoAction(r);
        break;
    default: break;
    }
}
static void ConfirmGo(void)
{
    if (pend.verb == V_SHUT || pend.verb == V_REBOOT) { postKind = pend.verb == V_REBOOT ? 4 : 3; gLaunchStyle = FALSE; gDone = TRUE; }
    else DoAction(&pend);
}

static void Launch(const char *path)
{
    BPTR old = CurrentDir(0);
    OpenWorkbenchObject((STRPTR)path, TAG_DONE);
    CurrentDir(old);
}

/* ---------------------------------------------------------------- icons for the rows and buttons */
static UBYTE cRedHi[3] = { 255, 122, 132 };
static const UBYTE cRedBtn[3] = { 206, 56, 72 }, cGrey[3] = { 98, 110, 138 }, cGreen[3] = { 96, 218, 150 };

static void Box(UBYTE *buf, float x0, float y0, float x1, float y1, float th, const UBYTE *c)
{
    Seg(buf, x0, y0, x1, y0, th, c); Seg(buf, x1, y0, x1, y1, th, c); Seg(buf, x1, y1, x0, y1, th, c); Seg(buf, x0, y1, x0, y0, th, c);
}
static void GlyphDraw(UBYTE *buf, int g, float cx, float cy, float u, const UBYTE *c)
{
    float th = 2.4f * u;
    switch (g)
    {
    case G_X: Seg(buf, cx - 6 * u, cy - 6 * u, cx + 6 * u, cy + 6 * u, th, c); Seg(buf, cx + 6 * u, cy - 6 * u, cx - 6 * u, cy + 6 * u, th, c); break;
    case G_ZIP:
        Box(buf, cx - 7 * u, cy - 8 * u, cx + 7 * u, cy + 8 * u, 2.0f * u, c);
        { int k; for (k = 0; k < 4; k++) Seg(buf, cx, cy - 6 * u + k * 4 * u, cx, cy - 4.4f * u + k * 4 * u, 2.2f * u, c); }
        break;
    case G_UNZIP:
        Box(buf, cx - 8 * u, cy + 1 * u, cx + 8 * u, cy + 8 * u, 2.0f * u, c);
        Seg(buf, cx, cy + 3 * u, cx, cy - 8 * u, th, c); Seg(buf, cx, cy - 8 * u, cx - 4 * u, cy - 4 * u, th, c); Seg(buf, cx, cy - 8 * u, cx + 4 * u, cy - 4 * u, th, c);
        break;
    case G_PEN:
        Seg(buf, cx - 5 * u, cy + 5 * u, cx + 5 * u, cy - 5 * u, 3.6f * u, c);
        Seg(buf, cx - 8 * u, cy + 9 * u, cx + 8 * u, cy + 9 * u, 1.8f * u, c);
        break;
    case G_COPY: Box(buf, cx - 8 * u, cy - 8 * u, cx + 2 * u, cy + 2 * u, 2.0f * u, c); Box(buf, cx - 2 * u, cy - 2 * u, cx + 8 * u, cy + 8 * u, 2.0f * u, c); break;
    case G_GLOBE:
        Ring(buf, cx, cy, 8 * u, 2.0f * u, c); Seg(buf, cx - 8 * u, cy, cx + 8 * u, cy, 1.6f * u, c); Seg(buf, cx, cy - 8 * u, cx, cy + 8 * u, 1.6f * u, c);
        Ring(buf, cx, cy, 4 * u, 1.4f * u, c);
        break;
    case G_POWER: Ring(buf, cx, cy + 1 * u, 7 * u, 2.4f * u, c); Seg(buf, cx, cy - 9 * u, cx, cy - 1 * u, 2.8f * u, c); break;
    case G_EQ: Seg(buf, cx - 7 * u, cy - 3 * u, cx + 7 * u, cy - 3 * u, th, c); Seg(buf, cx - 7 * u, cy + 3 * u, cx + 7 * u, cy + 3 * u, th, c); break;
    case G_INFO: Seg(buf, cx, cy - 1 * u, cx, cy + 8 * u, 2.8f * u, c); Seg(buf, cx, cy - 7 * u, cx, cy - 6.4f * u, 3.4f * u, c); break;
    case G_CHECK: Seg(buf, cx - 7 * u, cy, cx - 2 * u, cy + 6 * u, 2.8f * u, c); Seg(buf, cx - 2 * u, cy + 6 * u, cx + 8 * u, cy - 6 * u, 2.8f * u, c); break;
    case G_FILE:
        Box(buf, cx - 6 * u, cy - 8 * u, cx + 6 * u, cy + 8 * u, 2.0f * u, c);
        Seg(buf, cx - 3 * u, cy - 2 * u, cx + 3 * u, cy - 2 * u, 1.6f * u, c); Seg(buf, cx - 3 * u, cy + 2 * u, cx + 3 * u, cy + 2 * u, 1.6f * u, c);
        break;
    case G_DIR:
        Box(buf, cx - 8 * u, cy - 5 * u, cx + 8 * u, cy + 7 * u, 2.0f * u, c); Seg(buf, cx - 8 * u, cy - 5 * u, cx - 4 * u, cy - 8 * u, 2.0f * u, c);
        Seg(buf, cx - 4 * u, cy - 8 * u, cx, cy - 8 * u, 2.0f * u, c);
        break;
    }
}
static void Badge(UBYTE *buf, float x, float y, float size, int glyph, const UBYTE *col, const UBYTE *hi)
{
    RRect(buf, x, y, size, size, size * 0.28f, col, 0.30f);
    GlyphDraw(buf, glyph, x + size / 2, y + size / 2, size / 36.0f, hi);
}

/* ---------------------------------------------------------------- drawing */
static LONG TargetH(void)
{
    if (mode == M_CONFIRM) return INPUTH + 8 + CONFA;
    if (mode == M_TOAST) return INPUTH + 8 + ROWH + 10;
    return INPUTH + (VisRows() > 0 ? 8 + VisRows() * ROWH + 10 : 0);
}
static void BtnRect(int which, float *x, float *y, float *w, float *h)
{
    float y0 = (float)(cardY + INPUTH + 8);
    *w = 150; *h = 42; *y = y0 + CONFA - 42 - 16;
    *x = which == 1 ? (float)(cardX + CARDW - 28) - 150 : (float)(cardX + CARDW - 28) - 150 * 2 - 12;
}
static void DrawBtn(int which, const char *label, BOOL primary, BOOL red)
{
    float x, y, w, h;
    BOOL focus = btnSel == which;
    const UBYTE *fill = primary ? (red ? cRedBtn : cBlueBtn) : cGrey;
    LONG tw = TextW(QS_ROWB, label);
    BtnRect(which, &x, &y, &w, &h);
    if (focus) RRect(work, x - 2.5f, y - 2.5f, w + 5, h + 5, h / 2 + 2.5f, red && primary ? cRedHi : cBlueHi, 0.8f);
    RRect(work, x, y, w, h, h / 2, fill, focus ? 0.98f : 0.55f);
    DrawS(work, QS_ROWB, (LONG)(x + (w - tw) / 2), (LONG)(y + (h - QSFACES[QS_ROWB].height) / 2 + QSFACES[QS_ROWB].ascent), label, cTx, (LONG)w - 14, 1.0f);
}
static void DrawConfirm(void)
{
    LONG y0 = cardY + INPUTH + 8, tx = cardX + 28 + 52 + 18;
    gA = cl01(((float)cardH - (INPUTH + 8)) / (CONFA * 0.75f));
    Badge(work, (float)(cardX + 28), (float)(y0 + 12), 52.0f, pend.glyph, pend.red ? cRedBtn : cBlueBtn, pend.red ? cRedHi : cBlueHi);
    DrawS(work, QS_ROWB, tx, y0 + 12 + 6 + QSFACES[QS_ROWB].ascent, pend.title, cTx, CARDW - (tx - cardX) - 28, 1.0f);
    DrawS(work, QS_SMALL, tx, y0 + 12 + 6 + QSFACES[QS_ROWB].height + QSFACES[QS_SMALL].ascent - 4, pend.sub[0] ? pend.sub : pend.path, cDim, CARDW - (tx - cardX) - 28, 1.0f);
    if (pend.warn[0])
    {
        float bx, by, bw, bh;
        BtnRect(0, &bx, &by, &bw, &bh);
        DrawS(work, QS_SMALL, cardX + 30, (LONG)(by + (bh - QSFACES[QS_SMALL].height) / 2 + QSFACES[QS_SMALL].ascent), pend.warn, pend.red ? cRedHi : cDim, 230, 1.0f);
    }
    DrawBtn(0, "Cancel", FALSE, FALSE);
    DrawBtn(1, pend.btn[0] ? pend.btn : "OK", TRUE, pend.red);
}
static void DrawToast(void)
{
    LONG y0 = cardY + INPUTH + 8;
    const UBYTE *col = toastErr ? cRedBtn : cGreen;
    gA = cl01(((float)cardH - (INPUTH + 8)) / (float)ROWH);
    RRect(work, (float)(cardX + 26), (float)(y0 + (ROWH - 36) / 2), 36.0f, 36.0f, 18.0f, col, 0.28f);
    GlyphDraw(work, toastErr ? G_X : G_CHECK, (float)(cardX + 44), (float)(y0 + ROWH / 2), 1.0f, toastErr ? cRedHi : cGreen);
    DrawS(work, QS_ROWB, cardX + 26 + 36 + 16, y0 + (ROWH - QSFACES[QS_ROWB].height) / 2 + QSFACES[QS_ROWB].ascent, toastMsg, cTx, CARDW - 26 - 36 - 16 - 28, 1.0f);
}

/* the card as a layer: colour in `work`, how solid it is in `amask`, so it can be scaled and faded as a whole */
static void Compose(void)
{
    LONG x, y, x0, y0, x1, y1, GL = 52, i, vis, ch = (LONG)(animH + 0.5f);
    float hw = CARDW / 2.0f, hh = ch / 2.0f, cx = cardX + hw, cy = cardY + hh;
    cardH = ch;
    memset(amask, 0, (size_t)RW * RH);
    x0 = cardX - GL; y0 = cardY - GL; x1 = cardX + CARDW + GL; y1 = cardY + ch + GL;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > RW) x1 = RW;
    if (y1 > RH) y1 = RH;
    gx0 = x0; gy0 = y0; gx1 = x1; gy1 = y1;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
        {
            float d = sdf(x + 0.5f, y + 0.5f, cx, cy, hw, hh, 26.0f), c, ga = 0, A, col[3];
            size_t o = ((size_t)y * RW + x) * 3, po = (size_t)y * RW + x;
            int k;
            if (d >= GL) continue;
            c = cl01(0.5f - d);
            if (c > 0)
            {
                for (k = 0; k < 3; k++)
                {
                    col[k] = blurred[o + k];                      /* plain glass, like the top bar: no shade, no glow */
                }
                if (d > -2.2f)
                {
                    float e = cl01(1.0f - fabsf(d + 1.0f) / 1.3f) * 0.28f;
                    for (k = 0; k < 3; k++) col[k] += (cBlueHi[k] - col[k]) * e;
                }
            }
            A = c + ga * (1.0f - c);
            if (A <= 0.001f) continue;
            for (k = 0; k < 3; k++)
            {
                float v = c > 0 ? (col[k] * c + cGlowC[k] * ga * (1.0f - c)) / A : (float)cGlowC[k];
                work[o + k] = (UBYTE)(v > 255 ? 255 : v);
            }
            amask[po] = (UBYTE)(A * 255.0f + 0.5f);
        }

    clipB = cardY + ch - 6; gA = 1.0f;
    {   /* the input row */
        BOOL live = mode == M_SEARCH;
        LONG tx = cardX + 74, base = cardY + (INPUTH - QSFACES[QS_INPUT].height) / 2 + QSFACES[QS_INPUT].ascent;
        float mx = (float)(cardX + 38), my = (float)(cardY + INPUTH / 2 - 2);
        Ring(work, mx, my, 9.0f, 2.6f, cBlueHi);
        Seg(work, mx + 6.5f, my + 6.5f, mx + 13.5f, my + 13.5f, 3.0f, cBlueHi);
        if (qlen == 0) DrawS(work, QS_INPUT, tx, base, "Search SanpOS", cDim, CARDW - 110, 0.8f);
        else
        {
            LONG w = DrawS(work, QS_INPUT, tx, base, query, live ? cTx : cDim, CARDW - 190, 1.0f);
            if (live && caretOn) RRect(work, (float)(tx + w + 2), (float)(cardY + 18), 2.5f, (float)(INPUTH - 36), 1.2f, cBlue, 1.0f);
        }
        if (qlen == 0 && live && caretOn) RRect(work, (float)(tx - 6), (float)(cardY + 18), 2.5f, (float)(INPUTH - 36), 1.2f, cBlue, 1.0f);
        if (live && nRows > MAXROWS)
        {
            char cnt[40];
            LONG w2;
            snprintf(cnt, sizeof cnt, "%d of %d%s", sel + 1, nRows, moreCount ? "+" : "");
            w2 = TextW(QS_SMALL, cnt);
            DrawS(work, QS_SMALL, cardX + CARDW - 28 - w2, cardY + (INPUTH - QSFACES[QS_SMALL].height) / 2 + QSFACES[QS_SMALL].ascent, cnt, cDim, 0, 1.0f);
        }
    }
    gA = cl01((float)(ch - INPUTH) / 18.0f);
    if (ch > INPUTH + 4 && (mode != M_SEARCH || nRows > 0))
    {
        UBYTE line[3] = { 58, 70, 96 };
        for (x = cardX + 22; x < cardX + CARDW - 22; x++) Blend(work, x, cardY + INPUTH, line, 0.9f);
    }
    gA = 1.0f;
    if (mode == M_CONFIRM) DrawConfirm();
    else if (mode == M_TOAST) DrawToast();
    else
    {
        LONG ry = cardY + INPUTH + 8;
        vis = VisRows();
        for (i = 0; i < vis; i++)
        {
            const struct Row *r = &rows[topRow + i];
            LONG rowY = ry + i * ROWH, ix = cardX + 26, tx = cardX + 26 + ICON + 16, tw = 0, right;
            BOOL isSel = (topRow + i) == sel, two = r->sub[0] != 0;
            const char *label;
            unsigned char *ic;
            const UBYTE *acc = r->red ? cRedHi : cBlueHi;
            gA = cl01((float)(ch - (INPUTH + 8 + i * ROWH)) / (float)ROWH);
            if (r->type == R_CALC)
            {
                DrawS(work, QS_INPUT, cardX + 38, rowY + (ROWH - QSFACES[QS_INPUT].height) / 2 + QSFACES[QS_INPUT].ascent - 1, r->name, cBlueHi, CARDW - 80, 1.0f);
                continue;
            }
            if (isSel && r->type != R_HINT) RRect(work, (float)(cardX + 12), (float)(rowY + 2), (float)(CARDW - 24), (float)(ROWH - 4), 14.0f, cSel, 0.9f);
            ic = r->type == R_OPEN ? IconFor((int)i) : NULL;
            if (ic)
            {
                LONG rr, cc;
                for (rr = 0; rr < ICON; rr++)
                    for (cc = 0; cc < ICON; cc++)
                    {
                        const unsigned char *s = ic + ((size_t)rr * ICON + cc) * 4;
                        UBYTE col[3];
                        col[0] = s[0]; col[1] = s[1]; col[2] = s[2];
                        Blend(work, ix + cc, rowY + (ROWH - ICON) / 2 + rr, col, s[3] / 255.0f);
                    }
            }
            else
            {
                int g = r->glyph ? r->glyph : (r->kind == 'D' ? G_DIR : G_FILE);
                Badge(work, (float)ix, (float)(rowY + (ROWH - ICON) / 2), (float)ICON, g, r->red ? cRedBtn : cBlueBtn, r->red ? cRedHi : cBlueHi);
            }
            label = r->op[0] ? r->op : (r->type == R_OPEN ? (r->kind == 'D' ? "Drawer" : (r->kind == 'A' ? "App" : "File")) :
                    (r->type == R_ACT ? "Action" : (r->type == R_URL || r->type == R_WEB ? "Web" : (r->type == R_SYS ? "System" : ""))));
            if (r->type == R_OPEN && r->op[0]) { static char tmp[40]; snprintf(tmp, sizeof tmp, "Opens in %s", r->op); label = tmp; }
            tw = label[0] ? TextW(QS_SMALL, label) : 0;
            right = cardX + CARDW - 28 - tw;
            if (label[0]) DrawS(work, QS_SMALL, right, rowY + (ROWH - QSFACES[QS_SMALL].height) / 2 + QSFACES[QS_SMALL].ascent, label, isSel ? cBlueHi : cDim, 0, 1.0f);
            {
                LONG maxw = right - 16 - tx, line1 = two ? rowY + 3 + QSFACES[QS_ROW].ascent : rowY + (ROWH - QSFACES[QS_ROW].height) / 2 + QSFACES[QS_ROW].ascent;
                LONG px = tx;
                if (r->vt[0])
                {
                    LONG vw = DrawS(work, QS_ROWB, px, line1, r->vt, acc, maxw, 1.0f);
                    px += vw + 8; maxw -= vw + 8;
                }
                DrawS(work, (isSel && !r->vt[0]) ? QS_ROWB : QS_ROW, px, line1, r->name, r->type == R_HINT ? cDim : cTx, maxw, 1.0f);
                if (two) DrawS(work, QS_SMALL, tx, rowY + 43, r->sub, cDim, right - 16 - tx, 1.0f);
            }
        }
        if (vis > 0 && nRows > MAXROWS)       /* a thin scroll bar */
        {
            float th = (float)(vis * ROWH), sh = th * vis / nRows, sy = (float)ry + (th - sh) * (float)topRow / (float)(nRows - MAXROWS);
            gA = 1.0f;
            RRect(work, (float)(cardX + CARDW - 9), sy, 3.0f, sh, 1.5f, cBlueHi, 0.6f);
        }
    }
    clipB = 100000; gA = 1.0f;
}

/* the layer onto the screen: scaled about the card centre, nudged by dy, faded by alpha */
static void ShowFx(struct Window *w, float s, float dy, float alpha)
{
    LONG x, y, bx0, by0, bx1, by1;
    float cx = cardX + CARDW / 2.0f, cy = cardY + cardH / 2.0f, inv = 1.0f / s;
    BOOL exact = (s == 1.0f && dy == 0.0f);
    memcpy(disp, clean, (size_t)RW * RH * 3);
    bx0 = gx0 - 40; bx1 = gx1 + 40; by0 = gy0 - 30 - (LONG)fabsf(dy); by1 = gy1 + 30 + (LONG)fabsf(dy);
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    if (bx1 > RW) bx1 = RW;
    if (by1 > RH) by1 = RH;
    for (y = by0; y < by1; y++)
    {
        float sy = exact ? (float)y : cy + ((y + 0.5f) - dy - cy) * inv - 0.5f;
        float sx = exact ? (float)bx0 : cx + ((bx0 + 0.5f) - cx) * inv - 0.5f;
        LONG iy = (LONG)floorf(sy);
        int wy = exact ? 0 : (int)((sy - iy) * 256.0f);
        if (iy < 0 || iy + 1 >= RH) continue;
        for (x = bx0; x < bx1; x++, sx += exact ? 1.0f : inv)
        {
            LONG ix = (LONG)floorf(sx);
            int wx = exact ? 0 : (int)((sx - ix) * 256.0f), k;
            unsigned int w00, w10, w01, w11, a00, a10, a01, a11, sumA;
            size_t p00, p10, p01, p11;
            float Aeff, sum[3];
            UBYTE *d;
            if (ix < 0 || ix + 1 >= RW) continue;
            p00 = (size_t)iy * RW + ix; p10 = p00 + 1; p01 = p00 + RW; p11 = p01 + 1;
            a00 = amask[p00]; a10 = amask[p10]; a01 = amask[p01]; a11 = amask[p11];
            w00 = (256 - wx) * (256 - wy); w10 = wx * (256 - wy); w01 = (256 - wx) * wy; w11 = wx * wy;
            sumA = w00 * a00 + w10 * a10 + w01 * a01 + w11 * a11;
            if (!sumA) continue;
            for (k = 0; k < 3; k++)
                sum[k] = (float)w00 * a00 * work[p00 * 3 + k] + (float)w10 * a10 * work[p10 * 3 + k] + (float)w01 * a01 * work[p01 * 3 + k] + (float)w11 * a11 * work[p11 * 3 + k];
            Aeff = (float)sumA / (65536.0f * 255.0f) * alpha;
            d = disp + ((size_t)y * RW + x) * 3;
            for (k = 0; k < 3; k++)
            {
                float avg = sum[k] / (float)sumA;
                d[k] = (UBYTE)(d[k] + (avg - d[k]) * Aeff + 0.5f);
            }
        }
    }
    WritePixelArray(disp, 0, 0, (UWORD)(RW * 3), w->RPort, 0, 0, (UWORD)RW, (UWORD)RH, RECTFMT_RGB);
}
static void Present(struct Window *w) { Compose(); ShowFx(w, 1.0f, 0.0f, 1.0f); }

static float EaseOut(float t) { t = 1.0f - t; return 1.0f - t * t * t; }
static float Back(float t) { float c1 = 1.25f, c3 = c1 + 1.0f; t -= 1.0f; return 1.0f + c3 * t * t * t + c1 * t * t; }

static void AnimOpen(struct Window *w)
{
    int i, N = 12;
    caretOn = 1;
    Compose();
    for (i = 1; i <= N; i++)
    {
        float t = (float)i / N;
        ShowFx(w, 0.86f + 0.14f * Back(t), 24.0f * (1.0f - EaseOut(t)), cl01(EaseOut(t) * 1.4f));
        WaitTOF();
    }
    ShowFx(w, 1.0f, 0.0f, 1.0f);
}
static void AnimClose(struct Window *w, BOOL launch)
{
    int i, N = launch ? 9 : 8;
    caretOn = 0;
    Compose();
    for (i = 1; i <= N; i++)
    {
        float t = (float)i / N, e = t * t;
        if (launch) ShowFx(w, 1.0f + 0.07f * EaseOut(t), 0.0f, 1.0f - t);          /* swells and dissolves into the app */
        else ShowFx(w, 1.0f - 0.07f * e, -14.0f * e, 1.0f - e);                    /* sinks away */
        WaitTOF();
    }
}


/* ---------------------------------------------------------------- the accent colour comes from the wallpaper */
static void HsvToRgb(float h, float s, float v, UBYTE *o)
{
    float r, g, b, f, p, q, t;
    int i;
    h = h - floorf(h); i = (int)(h * 6.0f); f = h * 6.0f - i;
    p = v * (1 - s); q = v * (1 - f * s); t = v * (1 - (1 - f) * s);
    switch (i % 6) { case 0: r = v; g = t; b = p; break; case 1: r = q; g = v; b = p; break; case 2: r = p; g = v; b = t; break;
                     case 3: r = p; g = q; b = v; break; case 4: r = t; g = p; b = v; break; default: r = v; g = p; b = q; break; }
    o[0] = (UBYTE)(r * 255 + 0.5f); o[1] = (UBYTE)(g * 255 + 0.5f); o[2] = (UBYTE)(b * 255 + 0.5f);
}
static void Accent_FromWallpaper(void)
{
    double sx = 0, sy = 0, wsum = 0, satsum = 0, cnt = 0;       /* hue as a vector, weighted by how colourful and bright each pixel is */
    LONG x, y;
    float hue, sat;
    for (y = 0; y < RH; y += 3)
        for (x = 0; x < RW; x += 3)
        {
            const UBYTE *p = clean + ((size_t)y * RW + x) * 3;
            float r = p[0] / 255.0f, g = p[1] / 255.0f, b = p[2] / 255.0f, mx = r > g ? (r > b ? r : b) : (g > b ? g : b), mn = r < g ? (r < b ? r : b) : (g < b ? g : b);
            float d = mx - mn, h, w;
            if (mx < 0.12f) { cnt++; continue; }
            if (d < 0.02f) { cnt++; continue; }
            if (mx == r) h = fmodf((g - b) / d, 6.0f); else if (mx == g) h = (b - r) / d + 2.0f; else h = (r - g) / d + 4.0f;
            if (h < 0) h += 6.0f;
            h /= 6.0f;
            w = (d / mx) * (d / mx) * mx;
            sx += cos(h * 6.2831853) * w; sy += sin(h * 6.2831853) * w; wsum += w; satsum += d / mx; cnt++;
        }
    if (wsum < 1e-3 || satsum / (cnt > 0 ? cnt : 1) < 0.10) return;        /* a grey wallpaper keeps the blue */
    hue = (float)(atan2(sy, sx) / 6.2831853); if (hue < 0) hue += 1.0f;
    sat = (float)(satsum / cnt) * 1.8f + 0.35f; if (sat > 0.85f) sat = 0.85f; if (sat < 0.5f) sat = 0.5f;
    HsvToRgb(hue, sat, 1.00f, cBlue);
    HsvToRgb(hue, sat * 0.55f, 1.00f, cBlueHi);
    HsvToRgb(hue, sat, 0.74f, cSel);
    HsvToRgb(hue, sat, 0.92f, cBlueBtn);
    HsvToRgb(hue, sat * 0.85f, 1.00f, cGlowC);
    { UBYTE t[3]; HsvToRgb(hue, 0.90f, 0.27f, t); tintR = t[0]; tintG = t[1]; tintB = t[2]; }
}
/* ---------------------------------------------------------------- the card */

static BOOL isLight = FALSE;
static void Mix(UBYTE *c, int to, int pct) { int k; for (k = 0; k < 3; k++) c[k] = (UBYTE)(c[k] + (to - c[k]) * pct / 100); }
/* SanpOS/mode: "dark" (default) or "light".  Light = a bright frosted card with dark text; the accents get darker so they stay readable. */
static void ApplyMode(BOOL lightText)
{
    isLight = !lightText;                           /* bright glass -> dark text, dark glass -> light text */
    if (isLight)
    {
        cTx[0] = 26; cTx[1] = 28; cTx[2] = 36;
        cDim[0] = 92; cDim[1] = 98; cDim[2] = 114;
        Mix(cBlueHi, 0, 38);                        /* accent text / icons: darker */
        { UBYTE t[3]; t[0] = cBlue[0]; t[1] = cBlue[1]; t[2] = cBlue[2]; Mix(t, 255, 78); cSel[0] = t[0]; cSel[1] = t[1]; cSel[2] = t[2]; }   /* selected row: pale accent */
        cRedHi[0] = 200; cRedHi[1] = 40; cRedHi[2] = 56;
    }
    else
    {
        cTx[0] = 244; cTx[1] = 246; cTx[2] = 252;
        cDim[0] = 150; cDim[1] = 160; cDim[2] = 182;
        cRedHi[0] = 255; cRedHi[1] = 122; cRedHi[2] = 132;
    }
}
static void Rearm(struct timerequest *treq, ULONG us)
{
    if (!treq) return;
    AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq);
    treq->tr_time.tv_secs = us / 1000000; treq->tr_time.tv_micro = us % 1000000;
    SendIO((struct IORequest *)treq);
}
static void KeepSelVisible(void)
{
    if (sel < topRow) topRow = sel;
    if (sel >= topRow + MAXROWS) topRow = sel - MAXROWS + 1;
    if (topRow < 0) topRow = 0;
}
static BOOL InCard(LONG mx, LONG my) { return mx >= cardX && mx < cardX + CARDW && my >= cardY && my < cardY + cardH; }

int quick_main(void)
{
    struct Window *win = NULL;
    struct MsgPort *tport = CreateMsgPort();
    struct timerequest *treq = NULL;
    ULONG tmask = 0, sigs;
    LONG W, H, depth;
    BOOL fast = FALSE;

    scr = LockPubScreen(NULL);
    if (!scr) return RETURN_FAIL;
    W = scr->Width; H = scr->Height;
    depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    if (depth < 15) { UnlockPubScreen(NULL, scr); return RETURN_FAIL; }

    RW = CARDW + 2 * MARG; RH = INPUTH + 8 + MAXROWS * ROWH + 10 + 2 * MARG;
    if (RW > W) RW = W;
    if (RH > H) RH = H;
    rX = (W - RW) / 2; rY = H * 22 / 100 - MARG; if (rY < 0) rY = 0;
    if (rY + RH > H) rY = H - RH;
    cardX = (RW - CARDW) / 2; cardY = MARG;
    qlen = 0; query[0] = 0; sel = 0; topRow = 0; nRows = 0; moreCount = 0; caretOn = 1; mode = M_SEARCH; btnSel = 0;
    gDone = FALSE; gLaunchStyle = FALSE; postKind = 0; animH = INPUTH; cardH = INPUTH;
    nWide = 0; wideBuilt = FALSE;
    FreeRowIcons();

    clean = (UBYTE *)AllocVec((ULONG)(RW * RH * 3), MEMF_ANY);
    blurred = (UBYTE *)AllocVec((ULONG)(RW * RH * 3), MEMF_ANY);
    work = (UBYTE *)AllocVec((ULONG)(RW * RH * 3), MEMF_CLEAR);
    disp = (UBYTE *)AllocVec((ULONG)(RW * RH * 3), MEMF_ANY);
    amask = (UBYTE *)AllocVec((ULONG)(RW * RH), MEMF_CLEAR);
    if (!clean || !blurred || !work || !disp || !amask) goto out;
    if (!Wall_Read(clean, scr, rX, rY, RW, RH)) ReadPixelArray(clean, 0, 0, (UWORD)(RW * 3), &scr->RastPort, rX, rY, (UWORD)RW, (UWORD)RH, RECTFMT_RGB);
    Accent_FromWallpaper();                         /* accent colour from the bare wallpaper */
    /* what is really on the screen behind the card (programs included): the area around the card must show exactly this, or the wallpaper leaks over the program underneath */
    ReadPixelArray(clean, 0, 0, (UWORD)(RW * 3), &scr->RastPort, rX, rY, (UWORD)RW, (UWORD)RH, RECTFMT_RGB);
    memcpy(blurred, clean, (size_t)RW * RH * 3);
    {   /* exactly the top bar's glass: its blur, tint, colour and light/dark rule (ENV:SanpOS/TopBar.cfg) */
        int bl = (int)C.blur, tn = (int)C.tint; ULONG col = C.color; ULONG sum = 0, cnt = 0, i; BOOL lightText;
        if (bl < 15) { bl = 22; tn = 10; col = 0xFFFFFF; }     /* top bar not running: its defaults */
        glass_set_tint((int)((col >> 16) & 0xFF), (int)((col >> 8) & 0xFF), (int)(col & 0xFF), tn);
        glass_blur_tint_rgb(blurred, (int)RW, (int)RH, bl);
        for (i = 0; i < (ULONG)(RW * RH); i += 16) { const UBYTE *q = blurred + (size_t)i * 3; sum += (q[0] * 30 + q[1] * 59 + q[2] * 11) / 100; cnt++; }
        lightText = (C.light == 0) ? ((cnt ? sum / cnt : 255) < 135) : (C.light == 2);
        ApplyMode(lightText);
    }
    glass_set_tint(255, 255, 255, 0);

    win = OpenWindowTags(NULL, WA_Left, rX, WA_Top, rY, WA_Width, RW, WA_Height, RH,
        WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_VANILLAKEY | IDCMP_RAWKEY | IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_INACTIVEWINDOW,
        WA_ReportMouse, TRUE, TAG_DONE);
    if (!win) goto out;
    curWin = win;

    AnimOpen(win);                                  /* the blue card rises and settles */

    SetBusy(TRUE);                                  /* the busy pointer while the index is built */
    { struct Process *me = (struct Process *)FindTask(NULL); APTR ow = me->pr_WindowPtr; me->pr_WindowPtr = (APTR)-1; BuildIndex(); me->pr_WindowPtr = ow; }
    SetBusy(FALSE);
    if (qlen > 0) Search();

    if (tport)
    {
        treq = (struct timerequest *)CreateIORequest(tport, sizeof(struct timerequest));
        if (treq && OpenDevice((STRPTR)"timer.device", UNIT_VBLANK, (struct IORequest *)treq, 0) == 0)
        {
            treq->tr_node.io_Command = TR_ADDREQUEST;
            treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = 520000;
            SendIO((struct IORequest *)treq);
            tmask = 1UL << tport->mp_SigBit;
        }
        else { if (treq) DeleteIORequest((struct IORequest *)treq); treq = NULL; }
    }
    Present(win);

    while (!gDone)
    {
        struct IntuiMessage *m;
        BOOL redraw = FALSE;
        sigs = Wait((1UL << win->UserPort->mp_SigBit) | tmask | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) break;
        if (tmask && (sigs & tmask) && GetMsg(tport))       /* only a real tick: a stale signal after Rearm must not resend a pending request */
        {
            LONG tgt = TargetH();
            while (GetMsg(tport)) ;
            if (fabsf(animH - (float)tgt) >= 0.6f)
            {
                animH += ((float)tgt - animH) * 0.38f;
                if (fabsf(animH - (float)tgt) < 1.0f) animH = (float)tgt;
                redraw = TRUE;
            }
            else
            {
                animH = (float)tgt;
                if (mode == M_TOAST) { if (--toastTicks <= 0) { gLaunchStyle = FALSE; gDone = TRUE; } }
                else if (mode == M_SEARCH) caretOn = !caretOn;
                redraw = TRUE; fast = FALSE;
            }
            treq->tr_time.tv_secs = 0; treq->tr_time.tv_micro = fast ? 22000 : 520000;
            SendIO((struct IORequest *)treq);
        }
        while ((m = (struct IntuiMessage *)GetMsg(win->UserPort)))
        {
            ULONG cl = m->Class; UWORD code = m->Code; LONG mx = m->MouseX, my = m->MouseY;
            ReplyMsg((struct Message *)m);
            if (cl == IDCMP_INACTIVEWINDOW) { gLaunchStyle = FALSE; gDone = TRUE; }
            else if (mode == M_TOAST) { if (cl == IDCMP_VANILLAKEY || (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP)) { gLaunchStyle = FALSE; gDone = TRUE; } }
            else if (cl == IDCMP_VANILLAKEY)
            {
                if (mode == M_CONFIRM)
                {
                    if (code == 27) { mode = M_SEARCH; caretOn = 1; redraw = TRUE; }
                    else if (code == 13) { if (btnSel == 1) ConfirmGo(); else { mode = M_SEARCH; caretOn = 1; } redraw = TRUE; }
                    else if (code == 9) { btnSel = !btnSel; redraw = TRUE; }
                }
                else if (code == 27) { gLaunchStyle = FALSE; gDone = TRUE; }
                else if (code == 13) { ActivateRow(sel); redraw = TRUE; }
                else if (code == 9) { if (nRows > 0) { sel = (sel + 1) % nRows; KeepSelVisible(); } redraw = TRUE; }
                else if (code == 8) { if (qlen > 0) { query[--qlen] = 0; Search(); } caretOn = 1; redraw = TRUE; }
                else if (code == 127) { qlen = 0; query[0] = 0; Search(); redraw = TRUE; }
                else if (code >= 32 && code < 256 && qlen < 70) { query[qlen++] = (char)code; query[qlen] = 0; Search(); caretOn = 1; redraw = TRUE; }
            }
            else if (cl == IDCMP_RAWKEY && !(code & 0x80))
            {
                if (mode == M_CONFIRM)
                {
                    if (code == 0x4F) { btnSel = 0; redraw = TRUE; }               /* Left */
                    else if (code == 0x4E) { btnSel = 1; redraw = TRUE; }          /* Right */
                }
                else if (code == 0x4C && nRows > 0) { sel = (sel + nRows - 1) % nRows; KeepSelVisible(); redraw = TRUE; }       /* Up */
                else if (code == 0x4D && nRows > 0) { sel = (sel + 1) % nRows; KeepSelVisible(); redraw = TRUE; }               /* Down */
            }
            else if (cl == IDCMP_MOUSEMOVE)
            {
                if (mode == M_CONFIRM)
                {
                    float bx, by, bw, bh; int k;
                    for (k = 0; k < 2; k++) { BtnRect(k, &bx, &by, &bw, &bh); if (mx >= bx && mx < bx + bw && my >= by && my < by + bh && btnSel != k) { btnSel = k; redraw = TRUE; } }
                }
                else if (nRows > 0)
                {
                    LONG r = (my - (cardY + INPUTH + 8)) / ROWH;
                    if (mx >= cardX && mx < cardX + CARDW && my >= cardY + INPUTH + 8 && r >= 0 && r < VisRows() && topRow + r != sel && rows[topRow + r].type != R_HINT) { sel = (int)(topRow + r); redraw = TRUE; }
                }
            }
            else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP)
            {
                if (mode == M_CONFIRM)
                {
                    float bx, by, bw, bh; int k;
                    BOOL hit = FALSE;
                    for (k = 0; k < 2; k++)
                    {
                        BtnRect(k, &bx, &by, &bw, &bh);
                        if (mx >= bx && mx < bx + bw && my >= by && my < by + bh) { hit = TRUE; if (k == 1) ConfirmGo(); else { mode = M_SEARCH; caretOn = 1; } redraw = TRUE; }
                    }
                    if (!hit && !InCard(mx, my)) { gLaunchStyle = FALSE; gDone = TRUE; }
                }
                else
                {
                    LONG r = (my - (cardY + INPUTH + 8)) / ROWH;
                    if (nRows > 0 && mx >= cardX && mx < cardX + CARDW && my >= cardY + INPUTH + 8 && r >= 0 && r < VisRows()) { sel = (int)(topRow + r); ActivateRow(sel); redraw = TRUE; }
                    else if (!InCard(mx, my)) { gLaunchStyle = FALSE; gDone = TRUE; }       /* a click outside closes */
                }
            }
        }
        if (!gDone && fabsf(animH - (float)TargetH()) >= 0.6f && !fast && treq) { fast = TRUE; Rearm(treq, 22000); }
        if (redraw && !gDone) Present(win);
    }

out:
    if (win)
    {
        AnimClose(win, gLaunchStyle);
        SetBusy(FALSE);
    }
    if (treq) { AbortIO((struct IORequest *)treq); WaitIO((struct IORequest *)treq); CloseDevice((struct IORequest *)treq); DeleteIORequest((struct IORequest *)treq); }
    if (tport) DeleteMsgPort(tport);
    if (win) CloseWindow(win);
    curWin = NULL;
    FreeRowIcons();
    if (clean) FreeVec(clean);
    if (blurred) FreeVec(blurred);
    if (work) FreeVec(work);
    if (disp) FreeVec(disp);
    if (amask) FreeVec(amask);
    clean = blurred = work = disp = amask = NULL;
    if (ents) { FreeVec(ents); ents = NULL; }
    if (wide) { FreeVec(wide); wide = NULL; }
    if (xc) { FreeVec(xc); xc = NULL; }
    nXc = 0; xcBuilt = FALSE;
    nWide = 0; wideBuilt = FALSE;
    UnlockPubScreen(NULL, scr); scr = NULL;

    if (postKind == 1) Launch(postA);
    else if (postKind == 2 || postKind == 5)
    {
        char cmd[PATHL * 2 + 16];
        snprintf(cmd, sizeof cmd, "\"%s\" \"%s\"", postB, postA);
        if (postKind == 2 || !HasQuote(postA)) RunAsync(cmd);
    }
    else if (postKind == 3 || postKind == 4)
    {
        Delay(10);
        if (Confirm_Apps(postKind == 4)) { Fade_Out(); RunAsync(postKind == 4 ? "C:Reboot" : "C:Shutdown"); }
    }
    return RETURN_OK;
}

/* ---------------------------------------------------------------- the hot key */
int quick_hot_main(void)
{
    struct MsgPort *port = CreateMsgPort();
    struct NewBroker nb;
    CxObj *broker = NULL, *filter;
    char key[64] = "ctrl space";
    BOOL run = TRUE;
    BPTR f;
    LONG err = 0;

    if (!port) return RETURN_FAIL;
    f = Open((STRPTR)"ENV:Quick.hotkey", MODE_OLDFILE);
    if (!f) f = Open((STRPTR)"ENVARC:Quick.hotkey", MODE_OLDFILE);
    if (f)
    {
        char line[64];
        if (FGets(f, (STRPTR)line, sizeof line))
        {
            char *nl = line + strlen(line);
            while (nl > line && (nl[-1] == '\n' || nl[-1] == '\r' || nl[-1] == ' ')) *--nl = 0;
            if (line[0]) strcpy(key, line);
        }
        Close(f);
    }
    memset(&nb, 0, sizeof nb);
    nb.nb_Version = NB_VERSION;
    nb.nb_Name = (STRPTR)"SanpOS Quick Search";
    nb.nb_Title = (STRPTR)"SanpOS Quick Search";
    nb.nb_Descr = (STRPTR)"Opens Quick Search with a hot key";
    nb.nb_Unique = NBU_UNIQUE | NBU_NOTIFY;
    nb.nb_Pri = 0;
    nb.nb_Port = port;
    broker = CxBroker(&nb, &err);
    if (!broker) { DeleteMsgPort(port); return RETURN_FAIL; }
    filter = CxFilter((STRPTR)key);
    if (filter)
    {
        AttachCxObj(filter, CxSender(port, 1));
        AttachCxObj(filter, CxTranslate(NULL));
        AttachCxObj(broker, filter);
    }
    ActivateCxObj(broker, TRUE);
    while (run)
    {
        CxMsg *msg;
        ULONG sigs = Wait((1UL << port->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) break;
        while ((msg = (CxMsg *)GetMsg(port)))
        {
            ULONG type = CxMsgType(msg), id = CxMsgID(msg);
            ReplyMsg((struct Message *)msg);
            if (type == CXM_IEVENT) { if (id == 1) App_Open(APP_QUICK); }
            else if (type == CXM_COMMAND)
            {
                if (id == CXCMD_DISABLE) ActivateCxObj(broker, FALSE);
                else if (id == CXCMD_ENABLE) ActivateCxObj(broker, TRUE);
                else if (id == CXCMD_KILL || id == CXCMD_UNIQUE) run = FALSE;
            }
        }
        if (wb_quit) break;
    }
    DeleteCxObjAll(broker);
    { struct Message *m; while ((m = GetMsg(port))) ReplyMsg(m); }
    DeleteMsgPort(port);
    return RETURN_OK;
}

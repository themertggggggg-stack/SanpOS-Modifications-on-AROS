/*
 * confirm.c - "apps are still open" check before Shut down / Restart.
 * Looks at the windows on the Workbench screen; system things (the bars, Wanderer, ClickToFront, Opaque, the SanpOS
 * Settings app, SanpOSWBmodifier's own windows) do not count.  If real apps are open it takes a picture of the whole
 * screen, blurs it, darkens it 20 % and shows a card listing them with  [Cancel]  and  [Shut down anyway].
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/gfx.h>
#include <graphics/rastport.h>
#include <graphics/text.h>
#include <graphics/rpattr.h>
#include <devices/inputevent.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include "wbmod.h"
#include "glass.h"

#include "cf_font.h"

#define MAXAPPS 24
#define NAMEL 64

/* ---------------------------------------------------------------- which windows are "apps" */
static BOOL HasWord(const char *s, const char *w)          /* case-insensitive substring */
{
    size_t n = strlen(w), i, m = strlen(s);
    if (!n || m < n) return FALSE;
    for (i = 0; i + n <= m; i++)
    {
        size_t k;
        for (k = 0; k < n && tolower((unsigned char)s[i + k]) == tolower((unsigned char)w[k]); k++) ;
        if (k == n) return TRUE;
    }
    return FALSE;
}

static BOOL IsSystem(const char *task, const char *title)
{
    static const char *sys[] = { "clicktofront", "opaque", "wanderer", "workbench", "wbmodifier", "sanposwb", "sanpos_settings",
                                 "sanpos settings", "sanpossettings", "input.device", "shutdown", "reboot", "intuition", NULL };
    int i;
    if (!strncmp(task, "SanpOS ", 7)) return TRUE;        /* the processes of SanpOSWBmodifier (their names have a space) */
    for (i = 0; sys[i]; i++) if (HasWord(task, sys[i]) || HasWord(title, sys[i])) return TRUE;
    return FALSE;
}

static int FindApps(struct Screen *scr, char names[][NAMEL])
{
    struct Window *w;
    struct Task *seen[MAXAPPS];
    int n = 0, i;
    ULONG il = LockIBase(0);
    for (w = scr->FirstWindow; w && n < MAXAPPS; w = w->NextWindow)
    {
        struct Task *t;
        const char *task, *title;
        BOOL dup = FALSE;
        if ((w->Flags & WFLG_BACKDROP) || !w->UserPort) continue;
        t = (struct Task *)w->UserPort->mp_SigTask;
        if (!t) continue;
        task = t->tc_Node.ln_Name ? t->tc_Node.ln_Name : "";
        title = (w->Title && w->Title[0]) ? (const char *)w->Title : "";
        if (IsSystem(task, title)) continue;
        if (!task[0] && !title[0]) continue;
        for (i = 0; i < n; i++) if (seen[i] == t) dup = TRUE;
        if (dup) continue;
        seen[n] = t;
        strncpy(names[n], title[0] ? title : task, NAMEL - 1);
        names[n][NAMEL - 1] = 0;
        n++;
    }
    UnlockIBase(il);
    return n;
}

/* ---------------------------------------------------------------- drawing helpers */
static float sdf(float x, float y, float cx, float cy, float hw, float hh, float r)
{
    float qx = fabsf(x - cx) - (hw - r), qy = fabsf(y - cy) - (hh - r);
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0, m = qx > qy ? qx : qy;
    return sqrtf(ox * ox + oy * oy) + (m < 0 ? m : 0) - r;
}
static float cl01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

static void rrect(UBYTE *buf, LONG w, LONG h, float x0, float y0, float rw, float rh, float r, const UBYTE *c, float alpha)
{
    LONG xx, yy;
    float cx = x0 + rw / 2, cy = y0 + rh / 2;
    for (yy = (LONG)y0 - 1; yy < (LONG)(y0 + rh) + 2; yy++)
        for (xx = (LONG)x0 - 1; xx < (LONG)(x0 + rw) + 2; xx++)
        {
            float a = alpha * cl01(0.5f - sdf(xx + 0.5f, yy + 0.5f, cx, cy, rw / 2, rh / 2, r));
            UBYTE *p; int k;
            if (a <= 0 || xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            p = buf + ((size_t)yy * w + xx) * 3;
            for (k = 0; k < 3; k++) p[k] = (UBYTE)(p[k] + (c[k] - p[k]) * a + 0.5f);
        }
}

static void shadow(UBYTE *buf, LONG w, LONG h, float x0, float y0, float rw, float rh, float r)
{
    /* a soft, minimal shadow: the card's shape shifted 3 px down, fading out over 16 px; pixels under the card itself
       (d <= 0) get the full value, so there is no unshaded band right below the card edge */
    LONG xx, yy;
    float cx = x0 + rw / 2, cy = y0 + rh / 2 + 3;
    for (yy = (LONG)y0 - 20; yy < (LONG)(y0 + rh) + 30; yy++)
        for (xx = (LONG)x0 - 20; xx < (LONG)(x0 + rw) + 20; xx++)
        {
            float d = sdf(xx + 0.5f, yy + 0.5f, cx, cy, rw / 2, rh / 2, r), a;
            UBYTE *p;
            if (d >= 16 || xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
            if (d < 0) d = 0;
            a = 1.0f - d / 16.0f; a = a * a * 0.22f;
            p = buf + ((size_t)yy * w + xx) * 3;
            p[0] = (UBYTE)(p[0] * (1.0f - a)); p[1] = (UBYTE)(p[1] * (1.0f - a)); p[2] = (UBYTE)(p[2] * (1.0f - a));
        }
}

static const UBYTE cBg[3] = { 38, 38, 42 }, cBtn[3] = { 62, 62, 70 }, cBtnHi[3] = { 84, 84, 94 }, cRed[3] = { 205, 54, 62 }, cRedHi[3] = { 230, 76, 84 };
static const UBYTE cTx[3] = { 246, 246, 249 }, cDim[3] = { 158, 158, 170 }, cDot[3] = { 120, 170, 255 };

/* ---------------------------------------------------------------- text: embedded Open Sans, anti-aliased, drawn into the RGB buffer */
static const CfGlyph *Glyph(int face, unsigned char ch)
{
    int i = (ch >= 32 && ch <= 126) ? ch - 32 : ((ch >= 160) ? 95 + (ch - 160) : -1);
    if (i < 0 || i >= CFFACES[face].count) i = '?' - 32;
    return &CFFACES[face].g[i];
}

static LONG TextW(int face, const char *s)
{
    LONG a16 = 0;
    for (; *s; s++) a16 += Glyph(face, (unsigned char)*s)->adv16;
    return a16 / 16;
}

/* draws s with its baseline at baseY; returns the width; stops (with "...") before maxw */
static LONG DrawS(UBYTE *buf, LONG W, LONG H, int face, LONG x, LONG baseY, const char *s, const UBYTE *c, LONG maxw)
{
    const CfFace *f = &CFFACES[face];
    char tmp[NAMEL + 8];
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
        const CfGlyph *g = Glyph(face, (unsigned char)*p);
        LONG gx = x + pen16 / 16 + g->bx, gy = baseY + g->by, xx, yy;
        for (yy = 0; yy < g->h; yy++)
        {
            LONG py = gy + yy;
            if (py < 0 || py >= H) continue;
            for (xx = 0; xx < g->w; xx++)
            {
                LONG px = gx + xx;
                int a = f->bits[g->off + (size_t)yy * g->w + xx];
                UBYTE *d; int k;
                if (!a || px < 0 || px >= W) continue;
                d = buf + ((size_t)py * W + px) * 3;
                for (k = 0; k < 3; k++) d[k] = (UBYTE)((d[k] * (255 - a) + c[k] * a) / 255);
            }
        }
        pen16 += g->adv16;
    }
    return pen16 / 16;
}

static void Disc(UBYTE *buf, LONG W, LONG H, float cx, float cy, float r, const UBYTE *c)
{
    LONG xx, yy;
    for (yy = (LONG)(cy - r) - 1; yy <= (LONG)(cy + r) + 1; yy++)
        for (xx = (LONG)(cx - r) - 1; xx <= (LONG)(cx + r) + 1; xx++)
        {
            float d = sqrtf((xx + 0.5f - cx) * (xx + 0.5f - cx) + (yy + 0.5f - cy) * (yy + 0.5f - cy)) - r, a = cl01(0.5f - d);
            UBYTE *p; int k;
            if (a <= 0 || xx < 0 || yy < 0 || xx >= W || yy >= H) continue;
            p = buf + ((size_t)yy * W + xx) * 3;
            for (k = 0; k < 3; k++) p[k] = (UBYTE)(p[k] + (c[k] - p[k]) * a + 0.5f);
        }
}

/* ---------------------------------------------------------------- the dialog */
static LONG gW, gH, gcx, gcy, gcw, gch, gbx0, gbx1, gby, gbw, gbh;
static int gn, gshown;
static char gnames[MAXAPPS][NAMEL], glbl1[32], glbl2[32], gtitle[64], gsub[96];

static void DrawButtons(UBYTE *buf, int hover)
{
    LONG tw, by = gby;
    rrect(buf, gW, gH, (float)gbx0, (float)by, (float)gbw, (float)gbh, 14.0f, hover == 0 ? cBtnHi : cBtn, 1.0f);
    rrect(buf, gW, gH, (float)gbx1, (float)by, (float)gbw, (float)gbh, 14.0f, hover == 1 ? cRedHi : cRed, 1.0f);
    tw = TextW(CF_BTN, glbl1);
    DrawS(buf, gW, gH, CF_BTN, gbx0 + (gbw - tw) / 2, by + (gbh - CFFACES[CF_BTN].height) / 2 + CFFACES[CF_BTN].ascent, glbl1, cTx, gbw - 16);
    tw = TextW(CF_BTN, glbl2);
    DrawS(buf, gW, gH, CF_BTN, gbx1 + (gbw - tw) / 2, by + (gbh - CFFACES[CF_BTN].height) / 2 + CFFACES[CF_BTN].ascent, glbl2, cTx, gbw - 16);
}

/* returns TRUE = go on (no apps open, or "anyway"), FALSE = cancelled */
BOOL Confirm_Apps(BOOL restart)
{
    struct Screen *scr = LockPubScreen(NULL);
    int n, i, hover = -1, choice = 0;
    LONG depth, pad = 32, rowH, y;
    UBYTE *buf = NULL;
    struct Window *win = NULL;
    struct RastPort *rp;
    BOOL ok = TRUE;
    const CfFace *ft = &CFFACES[CF_TITLE], *fb = &CFFACES[CF_BODY];

    if (!scr) return TRUE;
    n = FindApps(scr, gnames);
    if (n == 0) { UnlockPubScreen(NULL, scr); return TRUE; }                 /* nothing open: just go on */
    gn = n;
    gW = scr->Width; gH = scr->Height;
    depth = GetBitMapAttr(scr->RastPort.BitMap, BMA_DEPTH);
    if (depth < 15) { UnlockPubScreen(NULL, scr); return TRUE; }

    /* the picture of the whole screen, blurred and 20 % dark */
    buf = (UBYTE *)AllocVec((ULONG)(gW * gH * 3), MEMF_ANY);
    if (!buf) { UnlockPubScreen(NULL, scr); return TRUE; }
    ReadPixelArray(buf, 0, 0, (UWORD)(gW * 3), &scr->RastPort, 0, 0, (UWORD)gW, (UWORD)gH, RECTFMT_RGB);
    glass_set_tint(0, 0, 0, 20);
    glass_blur_tint_rgb(buf, (int)gW, (int)gH, 28);
    glass_set_tint(255, 255, 255, 0);

    snprintf(gtitle, sizeof gtitle, "Apps are still open");
    snprintf(gsub, sizeof gsub, "%s will close them. Unsaved work may be lost.", restart ? "Restarting" : "Shutting down");
    snprintf(glbl1, sizeof glbl1, "%s", restart ? "Cancel restart" : "Cancel shutdown");
    snprintf(glbl2, sizeof glbl2, "%s", restart ? "Restart anyway" : "Shut down anyway");
    gshown = n > 8 ? 8 : n;
    rowH = fb->height + 12;

    gcw = 600; if (gcw > gW - 40) gcw = gW - 40;
    gbh = 56; gbw = (gcw - 3 * pad) / 2;
    gch = pad + ft->height + 6 + fb->height + 22 + gshown * rowH + (n > gshown ? rowH : 0) + 24 + gbh + pad;
    if (gch > gH - 40) gch = gH - 40;
    gcx = (gW - gcw) / 2; gcy = (gH - gch) / 2;
    gbx0 = gcx + pad; gbx1 = gcx + 2 * pad + gbw; gby = gcy + gch - pad - gbh;

    shadow(buf, gW, gH, (float)gcx, (float)gcy, (float)gcw, (float)gch, 24.0f);
    rrect(buf, gW, gH, (float)gcx, (float)gcy, (float)gcw, (float)gch, 24.0f, cBg, 1.0f);
    y = gcy + pad;
    DrawS(buf, gW, gH, CF_TITLE, gcx + pad, y + ft->ascent, gtitle, cTx, gcw - 2 * pad);
    y += ft->height + 6;
    DrawS(buf, gW, gH, CF_BODY, gcx + pad, y + fb->ascent, gsub, cDim, gcw - 2 * pad);
    y += fb->height + 22;
    for (i = 0; i < gshown; i++)
    {
        Disc(buf, gW, gH, (float)(gcx + pad + 6), (float)(y + fb->height / 2 + 1), 4.0f, cDot);
        DrawS(buf, gW, gH, CF_BODY, gcx + pad + 24, y + fb->ascent, gnames[i], cTx, gcw - 2 * pad - 24);
        y += rowH;
    }
    if (n > gshown)
    {
        char line[40];
        snprintf(line, sizeof line, "+ %d more", n - gshown);
        DrawS(buf, gW, gH, CF_BODY, gcx + pad + 24, y + fb->ascent, line, cDim, gcw - 2 * pad - 24);
    }
    DrawButtons(buf, hover);

    win = OpenWindowTags(NULL, WA_Left, 0, WA_Top, 0, WA_Width, gW, WA_Height, gH,
        WA_Borderless, TRUE, WA_Activate, TRUE, WA_RMBTrap, TRUE, WA_CustomScreen, (IPTR)scr,
        WA_BackFill, LAYERS_NOBACKFILL, WA_Flags, WFLG_SMART_REFRESH | WFLG_NOCAREREFRESH,
        WA_IDCMP, IDCMP_MOUSEBUTTONS | IDCMP_MOUSEMOVE | IDCMP_RAWKEY, WA_ReportMouse, TRUE, TAG_DONE);
    if (!win) { ok = TRUE; goto done; }
    rp = win->RPort;
    WritePixelArray(buf, 0, 0, (UWORD)(gW * 3), rp, 0, 0, (UWORD)gW, (UWORD)gH, RECTFMT_RGB);

    while (!choice)
    {
        struct IntuiMessage *m;
        BOOL changed = FALSE;
        Wait(1UL << win->UserPort->mp_SigBit);
        while ((m = (struct IntuiMessage *)GetMsg(win->UserPort)))
        {
            ULONG cl = m->Class; UWORD code = m->Code; LONG mx = m->MouseX, my = m->MouseY;
            ReplyMsg((struct Message *)m);
            if (cl == IDCMP_MOUSEMOVE)
            {
                int nh = (my >= gby && my < gby + gbh) ? ((mx >= gbx0 && mx < gbx0 + gbw) ? 0 : ((mx >= gbx1 && mx < gbx1 + gbw) ? 1 : -1)) : -1;
                if (nh != hover) { hover = nh; changed = TRUE; }
            }
            else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTUP)
            {
                if (hover == 0) choice = 1;
                else if (hover == 1) choice = 2;
            }
            else if (cl == IDCMP_RAWKEY && code == 0x45) choice = 1;                          /* Esc = cancel */
            else if (cl == IDCMP_RAWKEY && (code == 0x44 || code == 0x43)) choice = 1;        /* Return = the safe button */
        }
        if (changed && !choice)
        {
            DrawButtons(buf, hover);
            WritePixelArray(buf, (UWORD)gbx0, (UWORD)gby, (UWORD)(gW * 3), rp, (UWORD)gbx0, (UWORD)gby, (UWORD)(gbx1 + gbw - gbx0), (UWORD)gbh, RECTFMT_RGB);
        }
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) choice = 1;
    }
    ok = (choice == 2);
done:
    if (win) CloseWindow(win);
    if (buf) FreeVec(buf);
    UnlockPubScreen(NULL, scr);
    return ok;
}

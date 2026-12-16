/* SanpOS Calendar - month view, opens when you click the date / time in the bar.
   Plain Intuition window (no MUI): < > for the month, Today, arrow keys, Esc. */
#include <exec/types.h>
#include <dos/dos.h>
#include <dos/datetime.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <graphics/rastport.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <stdio.h>
#include <string.h>
#include "wbmod.h"

static const char *mon[12] = { "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };
static const char *dow[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };

static void Civil(long z, int *y, int *m, int *d)       /* days since 1970-01-01 -> y/m/d (Hinnant) */
{
    long era, doe, yoe, doy, mp;
    z += 719468;
    era = (z >= 0 ? z : z - 146096) / 146097;
    doe = z - era * 146097;
    yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    *y = (int)(yoe + era * 400);
    doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    mp = (5 * doy + 2) / 153;
    *d = (int)(doy - (153 * mp + 2) / 5 + 1);
    *m = (int)(mp < 10 ? mp + 3 : mp - 9);
    if (*m <= 2) (*y)++;
}

static long DaysFrom(int y, int m, int d)                 /* y/m/d -> days since 1970-01-01 */
{
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int DaysIn(int y, int m)
{
    static const int dm[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    if (m == 2 && ((y % 4 == 0 && y % 100 != 0) || y % 400 == 0)) return 29;
    return dm[m - 1];
}

static void Today(int *y, int *m, int *d)
{
    struct DateStamp ds;
    DateStamp(&ds);
    Civil((long)ds.ds_Days + 2922, y, m, d);              /* AmigaDOS days count from 1978-01-01 */
}

static LONG Pen(struct ColorMap *cm, UBYTE r, UBYTE g, UBYTE b)
{
    return ObtainBestPen(cm, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL, OBP_Precision, PRECISION_EXACT, TAG_DONE);
}

int cal_main(void)
{
    struct Screen *scr = LockPubScreen(NULL);
    struct Window *w;
    struct RastPort *rp;
    int ty, tm, td, vy, vm, light = Bar_Light();
    LONG W = 308, H = 330, pBg, pTx, pDim, pAcc, pAccTx, pHi, x0 = 14, cw = 40, rh = 34, hy = 52;
    BOOL run = TRUE, dirty = TRUE;
    UBYTE bg[3], tx[3], dm[3], hi[3];

    if (!scr) return RETURN_FAIL;
    Today(&ty, &tm, &td); vy = ty; vm = tm;
    if (light) { bg[0]=30; bg[1]=34; bg[2]=48; tx[0]=246; tx[1]=248; tx[2]=252; dm[0]=140; dm[1]=148; dm[2]=170; hi[0]=60; hi[1]=68; hi[2]=92; }
    else       { bg[0]=244; bg[1]=246; bg[2]=250; tx[0]=24; tx[1]=30; tx[2]=46; dm[0]=130; dm[1]=138; dm[2]=156; hi[0]=214; hi[1]=222; hi[2]=238; }
    pBg = Pen(scr->ViewPort.ColorMap, bg[0], bg[1], bg[2]); pTx = Pen(scr->ViewPort.ColorMap, tx[0], tx[1], tx[2]);
    pDim = Pen(scr->ViewPort.ColorMap, dm[0], dm[1], dm[2]); pHi = Pen(scr->ViewPort.ColorMap, hi[0], hi[1], hi[2]);
    pAcc = Pen(scr->ViewPort.ColorMap, 10, 132, 255); pAccTx = Pen(scr->ViewPort.ColorMap, 255, 255, 255);

    w = OpenWindowTags(NULL, WA_Left, scr->Width - W - 12, WA_Top, scr->BarHeight + 40, WA_Width, W, WA_Height, H,
        WA_Title, (IPTR)"Calendar", WA_CloseGadget, TRUE, WA_DragBar, TRUE, WA_DepthGadget, TRUE, WA_Activate, TRUE,
        WA_SmartRefresh, TRUE, WA_CustomScreen, (IPTR)scr,
        WA_IDCMP, IDCMP_CLOSEWINDOW | IDCMP_MOUSEBUTTONS | IDCMP_RAWKEY | IDCMP_REFRESHWINDOW, TAG_DONE);
    if (!w) { UnlockPubScreen(NULL, scr); return RETURN_FAIL; }
    rp = w->RPort;
    SetFont(rp, scr->RastPort.Font);

    while (run)
    {
        ULONG sigs;
        struct IntuiMessage *m;
        if (dirty)
        {
            char t[48]; int first, nd, i, day;
            LONG L = w->BorderLeft, T = w->BorderTop;
            SetAPen(rp, pBg); RectFill(rp, L, T, w->Width - w->BorderRight - 1, w->Height - w->BorderBottom - 1);
            SetDrMd(rp, JAM1);
            /* header: < Month Year > */
            snprintf(t, sizeof(t), "%s %d", mon[vm - 1], vy);
            SetAPen(rp, pTx);
            Move(rp, L + (W - L * 2 - TextLength(rp, (STRPTR)t, (LONG)strlen(t))) / 2, T + 30); Text(rp, (STRPTR)t, (LONG)strlen(t));
            Move(rp, L + 14, T + 30); Text(rp, (STRPTR)"<", 1);
            Move(rp, W - L - 26, T + 30); Text(rp, (STRPTR)">", 1);
            for (i = 0; i < 7; i++) { SetAPen(rp, pDim); Move(rp, L + x0 + i * cw + (cw - TextLength(rp, (STRPTR)dow[i], 3)) / 2 - 6, T + hy); Text(rp, (STRPTR)dow[i], 3); }
            first = (int)((DaysFrom(vy, vm, 1) + 4) % 7); if (first < 0) first += 7;
            nd = DaysIn(vy, vm);
            for (day = 1; day <= nd; day++)
            {
                int cell = first + day - 1, col = cell % 7, row = cell / 7;
                LONG cx = L + x0 + col * cw - 6, cy = T + hy + 14 + row * rh;
                BOOL isToday = (vy == ty && vm == tm && day == td);
                snprintf(t, sizeof(t), "%d", day);
                if (isToday) { SetAPen(rp, pAcc); RectFill(rp, cx + 2, cy, cx + cw - 3, cy + rh - 6); SetAPen(rp, pAccTx); }
                else SetAPen(rp, (col == 0 || col == 6) ? pDim : pTx);
                Move(rp, cx + (cw - TextLength(rp, (STRPTR)t, (LONG)strlen(t))) / 2, cy + (rh - 6 - rp->TxHeight) / 2 + rp->TxBaseline);
                Text(rp, (STRPTR)t, (LONG)strlen(t));
            }
            /* footer: Today button */
            SetAPen(rp, pHi); RectFill(rp, L + 14, w->Height - w->BorderBottom - 36, L + 94, w->Height - w->BorderBottom - 10);
            SetAPen(rp, pTx); Move(rp, L + 14 + (80 - TextLength(rp, (STRPTR)"Today", 5)) / 2, w->Height - w->BorderBottom - 36 + (26 - rp->TxHeight) / 2 + rp->TxBaseline);
            Text(rp, (STRPTR)"Today", 5);
            dirty = FALSE;
        }
        sigs = Wait((1UL << w->UserPort->mp_SigBit) | SIGBREAKF_CTRL_C);
        if (sigs & SIGBREAKF_CTRL_C) break;
        while ((m = (struct IntuiMessage *)GetMsg(w->UserPort)))
        {
            ULONG cl = m->Class; UWORD code = m->Code; WORD mx = m->MouseX, my = m->MouseY;
            ReplyMsg((struct Message *)m);
            if (cl == IDCMP_CLOSEWINDOW) run = FALSE;
            else if (cl == IDCMP_REFRESHWINDOW) { BeginRefresh(w); EndRefresh(w, TRUE); dirty = TRUE; }
            else if (cl == IDCMP_RAWKEY)
            {
                if (code == 0x45) run = FALSE;                                       /* Esc */
                else if (code == 0x4F) { if (--vm < 1) { vm = 12; vy--; } dirty = TRUE; }   /* left */
                else if (code == 0x4E) { if (++vm > 12) { vm = 1; vy++; } dirty = TRUE; }   /* right */
            }
            else if (cl == IDCMP_MOUSEBUTTONS && code == SELECTDOWN)
            {
                LONG T = w->BorderTop, L = w->BorderLeft;
                if (my >= T + 10 && my <= T + 40 && mx < L + 50) { if (--vm < 1) { vm = 12; vy--; } dirty = TRUE; }
                else if (my >= T + 10 && my <= T + 40 && mx > W - L - 50) { if (++vm > 12) { vm = 1; vy++; } dirty = TRUE; }
                else if (mx >= L + 14 && mx <= L + 94 && my >= w->Height - w->BorderBottom - 36 && my <= w->Height - w->BorderBottom - 10) { vy = ty; vm = tm; dirty = TRUE; }
            }
        }
    }
    CloseWindow(w);
    ReleasePen(scr->ViewPort.ColorMap, pBg); ReleasePen(scr->ViewPort.ColorMap, pTx); ReleasePen(scr->ViewPort.ColorMap, pDim);
    ReleasePen(scr->ViewPort.ColorMap, pHi); ReleasePen(scr->ViewPort.ColorMap, pAcc); ReleasePen(scr->ViewPort.ColorMap, pAccTx);
    UnlockPubScreen(NULL, scr);
    return RETURN_OK;
}

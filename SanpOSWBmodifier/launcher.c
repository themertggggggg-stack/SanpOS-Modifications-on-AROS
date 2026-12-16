// News: Labeling Icons
// Version of BiB based on 1.0.2 68K 26.10.2013 source
// New features added by Phibrizzo 

//////////////////////////////////////////////////////////////
//                                                          //
// AROS PORT by LuKeJerry (at) gmail.com                    //
//   -- translated to ENG from 26-09-2011                   //
//                                                          //
//////////////////////////////////////////////////////////////

/******************************************************************************

    NAME

        BoingIconBar

    SYNOPSIS

        SPACE/N/K, STATIC/N/K, AUTOREMAP/S/K, NAMES/S/K, SYSFONT/K, LABELFONT/K, FONTSIZE/N/K

    LOCATION

        SYS:Tools

    FUNCTION

        Display a toolbar at the screen's bottom for starting of applications. There's a
        preferences editor for configuring.

    INPUTS

        SPACE       -- the number of pixels between the icons
        STATIC      -- set this to 1 to let the toolbar stay permanently on screen
        AUTOREMAP   --
        NAMES       -- show icon labels
        SYSFONT     -- font for the menu
        LABELFONT   -- font for the labels
        FONTSIZE    -- size of the label font

    RESULT

    NOTES

    EXAMPLE

        BoingIconBar NAMES FONTSIZE 20

    BUGS

    SEE ALSO

    INTERNALS

    HISTORY

******************************************************************************/

//#define DEBUG 1
#include <aros/debug.h>

#include <proto/workbench.h>
#include <proto/icon.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/graphics.h>
#include <proto/gadtools.h>
#include <dos/notify.h>
#include <workbench/workbench.h>
#include <proto/dos.h>
#include <proto/datatypes.h>
#include <proto/cybergraphics.h>
#include <cybergraphx/cybergraphics.h>
#include <proto/diskfont.h> 
#include <graphics/rpattr.h>

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/exec.h>
#include <workbench/icon.h>
#include <workbench/startup.h>
#include <intuition/intuition.h>
#include <intuition/imageclass.h>
#include <datatypes/datatypes.h>
#include <datatypes/pictureclass.h>
#include <dos/dos.h>
#include <devices/rawkeycodes.h>
#include <devices/timer.h>
#include <aros/detach.h>

#include <stdio.h>
extern BOOL Wall_Read(UBYTE *dst, struct Screen *scr, LONG x, LONG y, LONG w, LONG h);
#include <string.h>
#include <stdlib.h>

/* SanpOS Launcher: plain English strings instead of AROS catalogs */
#define MSG_MENU_SETTINGS "Options..."
#define MSG_MENU_QUIT     "Quit"
#define _(x)              (x)
#include "iconbar.h"
#include "wbmod.h"   /* SanpOSWBmodifier: this file is now a module of the one program */
#include "glass.h"
#include "drawerpop.h"
#include "icon64.h"
#include "mmenu.h"
#include "editmode.h"
#include <intuition/intuitionbase.h>
#include "widgets_draw.h"   /* Open Sans Bold (Wg_Text) for the drawer names under the dock icons */

#ifdef NODETACH
#define Detach() ((void)0)
#endif

// ------------------------------
// Forward declarations ....
static void ApplyGlass(void);
static BOOL ReadPrefs(void);                                            // load prefs
static void LoadBackground(void);                                       //load background pictures
static BOOL SetWindowParameters(void);                                  // check window sizes
static void Decode_Toolbar_IDCMP(struct IntuiMessage *KomIDCMP);        // decode IDCMP main signals
static void Change_State(LONG Mode);                                    // change icon state
static void Insert_Icon(LONG Tryb, LONG NrIcon);                        // draw icon
static void Blink_Icon(LONG NrIcon);                                    // blink the icon
static BOOL OpenMainWindow(void);                                       // open main window
static void CloseMainWindow(void);                                      // close main window
static void CheckMousePosition(void);                                   // check mouse position
static void Show_Selected_Level(void);                                  // change the submenu
static void OpenMenuWindow(void) __attribute__((unused));                                       // open menu window
static void CloseMenuWindow(void);                                      // close menu window
static void Decode_Menu_IDCMP(struct IntuiMessage *KomIDCMP);           // decode IDCMP menu signals
static void Launch_Program(STRPTR Program);                             // start the chosed program
static void Settings(void);                                             // open the prefs program
static void Reload(void);                                               // reload the BiB
static void HandleScreenNotify(void);                                   // handle Workbench screen reset
static BOOL DrainAndReplyPort(struct MsgPort *port);                    // drain port, replying every message
static BOOL NoIconBouncing(void);                                       // check if no icon is bouncing
static BOOL MouseOverToolbar(void);                                     // check if mouse is over the toolbar
static void HandleFocus(void);                                          // focus follows the mouse
static BOOL ToolbarAreaBlocked(LONG left, LONG top, LONG right, LONG bottom); // check if another window covers the toolbar area
static void ParseAlign(STRPTR str);                                     // parse ALIGN parameter
static void ComputeWindowPosition(void);                                // set toolbar position from Align
static void RefreshBackground(void);                                    // refresh toolbar background
static void IconLabel(void);                                            // add label to icon
static void ParseSetting(STRPTR s);                                     // one '@KEY=value' line of the prefs file
static void PlayBarAnim(void);                                          // opening animation of the bar
static void OpenDrawer(LONG idx);                                       // drawer menu
static void DrawDrawerLabel(LONG idx);                                  // name text under a drawer
static void DrawerShown(LONG idx, char *out, LONG *pw);                  // text and pill width shown under a drawer
static void DrawerMarquee(LONG idx, BOOL active);                        // scrolling name under the hovered drawer

// ------------------------------
// App data...
 
#define SUM_ICON  200
#define SUM_LEVELS 11
#define ICON_ACTIVE (1<<7)
#define SELECTED_ICON (1<<6)

#define TEMPLATE        "SPACE/N/K,STATIC/N/K,ALIGN/K,AUTOREMAP/S/K,NAMES/S/K,SYSFONT/K,LABELFONT/K,FONTSIZE/N/K,CORNER/N/K,BLUR/N/K,TINT/N/K,SHADOW/N/K,GLASS/N/K,GAP/N/K,DELAY/N/K"

// ------------------------------

enum {
    ARG_SPACE = 0,
    ARG_STATIC,
    ARG_ALIGN,
    ARG_AUTOREMAP,
    ARG_NAMES,
    ARG_SYSFONT,
    ARG_LABELFONT,
    ARG_FONTSIZE,
    ARG_CORNER,
    ARG_BLUR,
    ARG_TINT,
    ARG_SHADOW,
    ARG_GLASS,
    ARG_GAP,
    ARG_DELAY,
    ARG_TOTAL
};

#define BIB_PREFS "ENV:Iconbar.prefs"

const TEXT launcher_version[]="$VER: SanpOS Launcher 3.0 (27.10.2026) based on BoingIconBar by Robert 'Phibrizzo' Krajcarz - AROS port by LuKeJerry";

static BOOL                                     BiB_Exit=FALSE, Icon_Remap=FALSE, PositionMenuOK=FALSE; 
static BOOL                                     Window_Active=FALSE, Window_Open=FALSE, MenuWindow_Open=FALSE, FirstOpening=TRUE;

static BOOL                                     B_Labels=FALSE;

/* ---- Drawers (stored as '@DRAWER=path[;name]' lines in the prefs) ---- */
#define MAX_DRAWERS   12
#define SEP_GAP       16            /* extra room for the line between programs and drawers */
#define DRAWER_EXTRA  8             /* extra bar height for the drawer name pills           */
#define DRAWER_PH()   22            /* height of a name pill: Open Sans Bold scaled to 70% (18 px line) + 4 */
#define LBL_S         70            /* drawer name size, percent of the 26 px Open Sans Bold face */
#define DRAWER_LIFT   6             /* icons of the first page sit this much higher so the pills fit without a taller bar */
#define DRAWER_CHARS  7             /* letters of the name shown under a drawer             */
static struct { char path[255]; char label[40]; } Drawer[MAX_DRAWERS];
static LONG                                     DrawerCfg = 0, DrawersLoaded = 0, SepX = -1;
static BOOL                                     DrawersDone = FALSE;
static ULONG                                    DrawerCol = 0x40444E;
static TEXT                                     IT_Labels[100];  // buffer for label

// -----------
static char                                     *argSysFont = NULL, *argLabelFont = NULL, *argAlign = NULL;

static IPTR                                     Spacing=5, Static=1, FontSize = 0;
static LONG                                     StartDelay = 3;      /* seconds to wait at startup so Wanderer can draw the wallpaper first (DELAY) */
#define StartupWait()  ((LONG)Static > StartDelay ? (LONG)Static : StartDelay)

/* ---- SanpOS Launcher look ---- */
static BOOL                                     GlassOn = TRUE;
static GlassParams                              Glass = { 16, 22, 0, 0 };    /* corner (top only), blur radius, (tint unused), (shadow unused) */    /* corner, (blur unused), (tint unused), shadow */
static const unsigned char                      BarFill[3] = { 249, 249, 249 }, BarEdge[3] = { 200, 200, 200 };
static LONG                                     PadX = 0, PadTop = 4, PadBottom = 0;      /* PadBottom = gap above the screen edge (GAP) */  /* room for the shadow / floating gap */
static LONG                                     Align = 0;             // 0=center, 1=left, 2=right
/* ---- v3 settings (stored as '@KEY=value' lines in ENV:Iconbar.prefs) ---- */
static LONG                                     ExtraHeight = 0;       /* extra bar height in pixels (HEIGHT)            */
static LONG                                     BarAnim = 1;           /* 0 none, 1 slide, 2 slide+bounce, 3 fade        */
static LONG                                     IconAnim = 2;          /* 0 none, 1 blink, 2 bounce, 3 pulse             */
static LONG                                     AnimSpeed = 3;         /* 1 slow .. 5 fast                               */
static LONG                                     IconLift = 0;          /* temporary vertical lift while an icon animates */
static UBYTE                                    TintR = 255, TintG = 255, TintB = 255;
static LONG                                     Position, OldPosition; 
static LONG                                     WindowHeight, WindowWidth, ScreenHeight, ScreenWidth, IconWidth;
static LONG                                     IconCounter, LevelCounter, CurrentLevel=0, lbm=0, rbm=0, MouseIcon;
static LONG                                     Length, BeginningWindow, EndingWindow, Window_Max_X, Window_Max_Y;
static LONG                                     CacheRelX, CacheRelY;    // window offset within the screen-anchored wallpaper cache
static BYTE                                     MovingTable[8]={0, 0, 0, 0, 0, 0, 0, 0};   /* no hover bounce */
static TEXT                                     BufferList[20]; 
static ULONG                                    WindowMask=0, MenuMask=0, WindowSignal;

static struct MsgPort                           *ScreenNotifyPort = NULL;
static ULONG                                    ScreenNotifyMask = 0;
static APTR                                     ScreenNotifyHandle = NULL;
static BOOL                                     ScreenResetInProgress = FALSE;

static struct Window                            *PrevActiveWindow = NULL;
static BOOL                                     FocusOver = FALSE;
static LONG                                     FocusStableTicks = 0;

static struct MsgPort                           *FocusPort = NULL;
static struct timerequest                       *FocusTimer = NULL;
static ULONG                                    FocusMask = 0;

static struct MsgPort                           *WallpaperPort = NULL;
static ULONG                                    WallpaperMask = 0;
static struct NotifyRequest                     *WallpaperNotRequest = NULL;
static BOOL                                     WallpaperPending = FALSE;

static IPTR                                     args[ARG_TOTAL] = {
                        (IPTR)&Spacing,
                        (IPTR)&Static,
                        (IPTR)&argAlign,
                        0,
                        0,
                        0,
                        0,
                        (IPTR)&FontSize,
                        0,
                        0,
                        0,
                        0,
                        0,
                        0
};

static struct DiskObject                        *Icon[SUM_ICON]; 

static struct Window                            *MainWindow = NULL, *MenuWindow = NULL; 
static struct Screen                            *MyScreen = NULL;

static struct BitMap                            *BMP_Buffer, *BMP_DoubleBuffer, *BMP_Wallpaper;
static struct RastPort                          RP_Buffer, RP_DoubleBuffer, RP_Wallpaper;

// struct of  icons
static struct Icon_Struct                       Icons[SUM_ICON] = { 0 };

#define ICON_BOX 64
/* add/remove mode (see AddPlusIcon below) */
static BOOL     EditMode = FALSE, EditPending = FALSE, EditBusy = FALSE;
static ULONG    EditStamp = 0;
static unsigned char                            *I64[SUM_ICON][2];     /* every icon fitted into 64 x 64: [0] normal, [1] selected */

static void FreeI64(LONG x)
{
    Icon64_Free(I64[x][0]); Icon64_Free(I64[x][1]);
    I64[x][0] = I64[x][1] = NULL;
}

static void MakeI64(LONG x)                 /* after the icon is loaded: build the 64 x 64 pictures and use that size */
{
    FreeI64(x);
    I64[x][0] = Icon64_Make(Icon[x], MyScreen, 0, ICON_BOX);
    I64[x][1] = Icon64_Make(Icon[x], MyScreen, 1, ICON_BOX);
    if (I64[x][0])
    {
        Icons[x].Icon_Width  = ICON_BOX;
        Icons[x].Icon_Height = ICON_BOX;
        if (EditMode) { Edit_Badge(I64[x][0], ICON_BOX); if (I64[x][1]) Edit_Badge(I64[x][1], ICON_BOX); }
    }
}

static void Draw64(struct RastPort *rp, LONG idx, LONG x, LONG y, LONG mode)
{
    unsigned char *px = I64[idx][(mode == IDS_SELECTED) ? 1 : 0];
    if (!px) px = I64[idx][0];
    if (px)
        Icon64_Blit(rp, px, x, y, ICON_BOX);
    else
        DrawIconState(rp, Icon[idx], NULL, x, y, mode,
            ICONDRAWA_Frameless, TRUE, ICONDRAWA_Borderless, TRUE, ICONDRAWA_EraseBackground, FALSE, TAG_DONE);
}

static void ShowLevelMenu(void);

// struct of submenu
static struct Level_Struct                      Levels[11] = { 0 };

// ---  Define used fonts
static struct TextFont                          *TF_LabelFont   = NULL, *TF_SysFont = NULL;
static const char                               labelfontName[] = "arial.font";
static const char                               sysfontName[]   = "topaz.font";
static struct TextAttr                          LabelFont       = { (STRPTR)labelfontName,      12, 0, FPF_DISKFONT };
static struct TextAttr                          SysFont         = { (STRPTR)sysfontName,        8, 0, FPF_ROMFONT };

static struct IntuiText                         Names  = { 1, 0, JAM1, 0, 0, &SysFont,   BufferList, NULL };
static struct IntuiText                         Labels = { 1, 0, JAM1, 0, 0, &LabelFont, IT_Labels,  NULL };

//  background pictures
static Object *picture[3];
static struct BitMap                            *bm[3];

static struct Struct_BackgroundData             BackgroundData[3];

// -------------

int launcher_main(int argc, char **argv)
{
    LONG retval = RETURN_OK;

    LONG x;

    struct IntuiMessage *KomIDCMP,CopyIDCMP;
    struct RDArgs *rda=NULL;
    struct DiskObject *dob=NULL;
    struct NotifyRequest *NotRequest = NULL;
    struct MsgPort *BIBport = NULL;

    if (argc == -1) /* SanpOSWBmodifier: the options come from the host program (struct LInit), -1 / NULL = not given */
    {
        const struct LInit *li = (const struct LInit *)argv;
        if (li->space >= 0)    Spacing = li->space;
        if (li->stat >= 0)     Static = li->stat;
        if (li->align)         ParseAlign((STRPTR)li->align);
        if (li->autoremap)     Icon_Remap = TRUE;
        if (li->names)         B_Labels = TRUE;
        if (li->sysfont)       { argSysFont = AllocVec(strlen(li->sysfont) + 1, MEMF_CLEAR); if (argSysFont) strcpy(argSysFont, li->sysfont); }
        if (li->labelfont)     { argLabelFont = AllocVec(strlen(li->labelfont) + 1, MEMF_CLEAR); if (argLabelFont) strcpy(argLabelFont, li->labelfont); }
        if (li->fontsize >= 0) FontSize = li->fontsize;
        if (li->corner >= 0)   Glass.corner = li->corner;
        if (li->blur >= 0)     Glass.blur = li->blur;
        if (li->tint >= 0)     Glass.tint = li->tint;
        if (li->shadow >= 0)   Glass.shadow = li->shadow;
        if (li->glass >= 0)    GlassOn = li->glass != 0;
        if (li->gap >= 0)      PadBottom = li->gap;
        if (li->delay >= 0)    StartDelay = li->delay;
    }
    else if (argc) // reading command line parameters 
    {
        if (!(rda = ReadArgs(TEMPLATE, args, NULL)))
        {
            PrintFault(IoErr(), argv[0]);
            retval = RETURN_ERROR;
            goto bailout;
        }

        if (args[ARG_AUTOREMAP])
        {
            Icon_Remap = TRUE;
        }

        if (args[ARG_NAMES])
        {
            B_Labels = TRUE;
        }

        if (args[ARG_SPACE])
        {
            Spacing = *(LONG*)args[ARG_SPACE];
        }

        if (args[ARG_STATIC])
        {
            Static = *(LONG*)args[ARG_STATIC];
        }

        if (args[ARG_ALIGN])
        {
            ParseAlign((STRPTR)args[ARG_ALIGN]);
        }

        if (args[ARG_SYSFONT])
        {
            argSysFont = AllocVec(strlen((char *)args[ARG_SYSFONT]) + 1, MEMF_CLEAR);
            CopyMem((APTR)args[ARG_SYSFONT], argSysFont, strlen((char *)args[ARG_SYSFONT]));
        }

        if (args[ARG_LABELFONT])
        {
            argLabelFont = AllocVec(strlen((char *)args[ARG_LABELFONT]) + 1, MEMF_CLEAR);
            CopyMem((APTR)args[ARG_LABELFONT], argLabelFont, strlen((char *)args[ARG_LABELFONT]));
        }

        if (args[ARG_FONTSIZE])
        {
            FontSize = *(LONG*)args[ARG_FONTSIZE];
        }

        if (args[ARG_CORNER]) Glass.corner = *(LONG*)args[ARG_CORNER];
        if (args[ARG_BLUR])   Glass.blur   = *(LONG*)args[ARG_BLUR];
        if (args[ARG_TINT])   Glass.tint   = *(LONG*)args[ARG_TINT];
        if (args[ARG_SHADOW]) Glass.shadow = *(LONG*)args[ARG_SHADOW];
        if (args[ARG_GLASS])  GlassOn      = (*(LONG*)args[ARG_GLASS]) != 0;
        if (args[ARG_GAP])    PadBottom    = *(LONG*)args[ARG_GAP];
        if (args[ARG_DELAY])  StartDelay   = *(LONG*)args[ARG_DELAY];
    }
    else
    {   //reading ToolTypes parameters 
        struct WBArg *wba;
        struct WBStartup *wbs=(struct WBStartup*)argv;
        BPTR oldcd;

        if (wbs && wbs->sm_NumArgs > 0)
        {
            wba = &wbs->sm_ArgList[0];
            if (wba && wba->wa_Lock && wba->wa_Name)
            {
                oldcd=CurrentDir(wba->wa_Lock);
                if ((dob=GetDiskObjectNew(wba->wa_Name)))
                {
                    TEXT *str;

                    if ((str = FindToolType(dob->do_ToolTypes, "SPACE")))
                        Spacing = atoi(str);

                    if ((str = FindToolType(dob->do_ToolTypes, "STATIC")))
                        Static = atoi(str);

                    if ((str = FindToolType(dob->do_ToolTypes, "ALIGN")))
                        ParseAlign(str);

                    if ((str = FindToolType(dob->do_ToolTypes, "AUTOREMAP")))
                        Icon_Remap = TRUE;

                    if ((str = FindToolType(dob->do_ToolTypes, "NAMES")))
                        B_Labels = TRUE;

                    if ((str = FindToolType(dob->do_ToolTypes, "SYSFONT")))
                    {
                        argSysFont = AllocVec(strlen(str) + 1, MEMF_CLEAR);
                        CopyMem(str, argSysFont, strlen(str));
                    }

                    if ((str = FindToolType(dob->do_ToolTypes, "LABELFONT")))
                    {
                        argLabelFont = AllocVec(strlen(str) + 1, MEMF_CLEAR);
                        CopyMem(str, argLabelFont, strlen(str));
                    }

                    if ((str = FindToolType(dob->do_ToolTypes, "FONTSIZE")))
                        FontSize = atoi(str);

                    if ((str = FindToolType(dob->do_ToolTypes, "CORNER")))  Glass.corner = atoi(str);
                    if ((str = FindToolType(dob->do_ToolTypes, "BLUR")))    Glass.blur   = atoi(str);
                    if ((str = FindToolType(dob->do_ToolTypes, "TINT")))    Glass.tint   = atoi(str);
                    if ((str = FindToolType(dob->do_ToolTypes, "SHADOW")))  Glass.shadow = atoi(str);
                    if ((str = FindToolType(dob->do_ToolTypes, "GLASS")))   GlassOn      = atoi(str) != 0;
                    if ((str = FindToolType(dob->do_ToolTypes, "GAP")))     PadBottom    = atoi(str);
                    if ((str = FindToolType(dob->do_ToolTypes, "DELAY")))   StartDelay   = atoi(str);
                }
                CurrentDir(oldcd);
            }
        }
    }

    if (rda)
    {
        FreeArgs(rda);
        rda = NULL;
    }
    if (dob)
    {
        FreeDiskObject(dob);
        dob = NULL;
    }

    Detach(); // must be done after ReadArgs()

    D(
        bug("[IconBar] space %d\n", Spacing);
        bug("[IconBar] static %d\n", Static);
        bug("[IconBar] autoremap %d\n", Icon_Remap);
        bug("[IconBar] names %d\n", B_Labels);
        bug("[IconBar] sysfont 0x%p\n", argSysFont);
        bug("[IconBar] labelfont 0x%p\n", argLabelFont);
        bug("[IconBar] fontsizes %d\n", FontSize);
    )

    // start notification on prefs file
    BIBport = CreateMsgPort();
    if (BIBport)
    {
        NotRequest = AllocVec(sizeof(struct NotifyRequest), MEMF_CLEAR);
        if (NotRequest)
        {
            NotRequest->nr_Name = BIB_PREFS;
            NotRequest->nr_Flags = NRF_SEND_MESSAGE;
            NotRequest->nr_stuff.nr_Msg.nr_Port = BIBport;

            if (StartNotify(NotRequest) == DOSFALSE)
            {
                printf("StartNotify failed: %ld\n", IoErr());
                NotRequest->nr_Name = NULL;
                retval = RETURN_ERROR;
                goto bailout;
            }
        }
        else
        {
            puts("Can't allocate NotifyRequest");
            retval = RETURN_ERROR;
            goto bailout;
        }
    }
    else
    {
        puts("Can't create MsgPort for notification");
        retval = RETURN_ERROR;
        goto bailout;
    }

    // start notification on the wallpaper prefs file
    WallpaperPort = CreateMsgPort();
    if (WallpaperPort)
    {
        WallpaperNotRequest = AllocVec(sizeof(struct NotifyRequest), MEMF_CLEAR);
        if (WallpaperNotRequest)
        {
            WallpaperNotRequest->nr_Name = "ENV:SYS/Wanderer/global.prefs";
            WallpaperNotRequest->nr_Flags = NRF_SEND_MESSAGE;
            WallpaperNotRequest->nr_stuff.nr_Msg.nr_Port = WallpaperPort;

            if (StartNotify(WallpaperNotRequest) != DOSFALSE)
            {
                WallpaperMask = 1 << WallpaperPort->mp_SigBit;
            }
            else
            {
                WallpaperNotRequest->nr_Name = NULL;
            }
        }
    }

    // periodic timer for focus-follows-mouse (works even when the window is inactive)
    FocusPort = CreateMsgPort();
    if (FocusPort)
    {
        FocusTimer = (struct timerequest *)CreateIORequest(FocusPort, sizeof(struct timerequest));
        if (FocusTimer)
        {
            if (OpenDevice("timer.device", UNIT_MICROHZ, (struct IORequest *)FocusTimer, 0) == 0)
            {
                FocusTimer->tr_node.io_Command = TR_ADDREQUEST;
                FocusTimer->tr_time.tv_secs = 0;
                FocusTimer->tr_time.tv_micro = 100000;   /* 100 ms */
                SendIO((struct IORequest *)FocusTimer);
                FocusMask = 1 << FocusPort->mp_SigBit;
            }
            else
            {
                DeleteIORequest((struct IORequest *)FocusTimer);
                FocusTimer = NULL;
            }
        }
    }

    // ------ Opening font if parameter NAMES is active

    if (FontSize)
    {
        LabelFont.ta_YSize = FontSize;
#if (0)
        SysFont.ta_YSize = FontSize - 1;
#endif
    }

    if (argLabelFont)
    {
        LabelFont.ta_Name = argLabelFont;
    }

    if (argSysFont)
    {
        SysFont.ta_Name = argSysFont;
        SysFont.ta_Flags = FPF_DISKFONT;
        if((TF_SysFont = OpenDiskFont(&SysFont)) == NULL)
        {
            printf("Failed to open %s:%u font - Resorting to %s:%u\n", SysFont.ta_Name, SysFont.ta_YSize, sysfontName, 8);
            SysFont.ta_Name = (char *)sysfontName;
            SysFont.ta_Flags = FPF_ROMFONT;
        }
    }

    if(B_Labels == TRUE)
    {
        if((TF_LabelFont = OpenDiskFont(&LabelFont)) == NULL)
        {
            B_Labels = FALSE;
            printf("Failed to open %s:%u - Labelling disabled\n", LabelFont.ta_Name, LabelFont.ta_YSize);
        }
    }

    // ------------------------------

    if(ReadPrefs())
    {
        LoadBackground();
        if(Static)
        {
            if (boot_stage == BOOT_DONE) Delay(StartupWait() * 50);
            else Boot_Wait(BOOT_BARS);                 /* start-up sequence: the dock comes in after the wallpaper fade */
            OpenMainWindow();
            FirstOpening = FALSE;
        }
        boot_dock_rdy = TRUE;
        boot_dock_up = TRUE;

        /* Subscribe to Workbench screen notifications only after the startup
           delay. StartScreenNotifyTags with SNOTIFY_WAIT_REPLY makes the
           Workbench wait for our reply to SNOTIFY_AFTER_OPENWB; subscribing
           before the delay would block the Workbench's initial wallpaper
           render while we sleep (gray screen during the whole delay). */
        ScreenNotifyPort = CreateMsgPort();
        if (ScreenNotifyPort)
        {
            ScreenNotifyHandle = StartScreenNotifyTags(
                SNA_Notify,   SNOTIFY_WAIT_REPLY | SNOTIFY_BEFORE_CLOSEWB | SNOTIFY_AFTER_OPENWB,
                SNA_MsgPort,  ScreenNotifyPort,
                SNA_Priority, 0,
                TAG_END);

            if (ScreenNotifyHandle)
            {
                ScreenNotifyMask = 1 << ScreenNotifyPort->mp_SigBit;
            }
        }

        // ---- main loop

        while (BiB_Exit==FALSE)
        {

            if (DrainAndReplyPort(BIBport))
            {
                if (!ScreenResetInProgress)
                    Reload();
            }
            if (EditPending && !ScreenResetInProgress)           /* add/remove mode switched on or off: rebuild the bar */
            {
                EditPending = FALSE;
                Reload();
                EditStamp = Edit_Tenths();
                if (MainWindow) ActivateWindow(MainWindow);
            }

            if(Window_Open || MenuWindow_Open)
            {
                WindowSignal = Wait(WindowMask | MenuMask | ScreenNotifyMask | WallpaperMask | FocusMask | SIGBREAKF_CTRL_C);

                if(WindowSignal & WindowMask)
                {
                    while((KomIDCMP=GT_GetIMsg(MainWindow->UserPort)))
                    {
                        CopyMem(KomIDCMP,&CopyIDCMP,sizeof(struct IntuiMessage));
                        GT_ReplyIMsg(KomIDCMP);
                        Decode_Toolbar_IDCMP(&CopyIDCMP);
                    }

                    if(!(Static) && Window_Active == FALSE && !EditMode)
                        CloseMainWindow();
                }

                if(WindowSignal & MenuMask)
                {
                    while((KomIDCMP=GT_GetIMsg(MenuWindow->UserPort)))
                    {
                        CopyMem(KomIDCMP,&CopyIDCMP,sizeof(struct IntuiMessage));
                        GT_ReplyIMsg(KomIDCMP);
                        Decode_Menu_IDCMP(&CopyIDCMP);
                    }

                    if(MenuWindow_Open == FALSE)
                        CloseMenuWindow();
                }

                if(WindowSignal & ScreenNotifyMask)
                {
                    HandleScreenNotify();
                }

                if(WindowSignal & WallpaperMask)
                {
                    DrainAndReplyPort(WallpaperPort);
                    WallpaperPending = TRUE;
                }

                if(WindowSignal & FocusMask)
                {
                    BOOL fired = FALSE;
                    while(GetMsg(FocusPort) != NULL)
                        fired = TRUE;
                    if (fired)
                    {
                        /* timer.device zeroes tr_time when the request completes,
                           so it must be re-armed with the delay re-set. */
                        FocusTimer->tr_time.tv_secs = 0;
                        FocusTimer->tr_time.tv_micro = 100000;
                        SendIO((struct IORequest *)FocusTimer);
                    }
                    HandleFocus();
                }

                if(WindowSignal & SIGBREAKF_CTRL_C)
                {
                    D(bug("CTRL-C reveived\n"));
                    BiB_Exit=TRUE;
                }

                if(WallpaperPending && Window_Open && NoIconBouncing() &&
                    MainWindow &&
                    !ToolbarAreaBlocked(MainWindow->LeftEdge,
                        MainWindow->TopEdge,
                        MainWindow->LeftEdge + MainWindow->Width - 1,
                        MainWindow->TopEdge + MainWindow->Height - 1))
                {
                    /* Let Wanderer repaint the new wallpaper before recapturing */
                    Delay(20);
                    RefreshBackground();
                    WallpaperPending = FALSE;
                }

            }
            else
            {
                Delay(50);
                D(bug("Check for CTRL-C\n"));
                if (SetSignal(0, 0) & SIGBREAKF_CTRL_C)
                {
                    D(bug("CTRL-C reveived\n"));
                    SetSignal(0, SIGBREAKF_CTRL_C);
                    BiB_Exit=TRUE;
                }

                if (ScreenNotifyMask)
                {
                    HandleScreenNotify();
                }

                if (WallpaperMask)
                {
                    if (DrainAndReplyPort(WallpaperPort))
                        WallpaperPending = FALSE;
                }

                if (FocusMask)
                {
                    BOOL fired = FALSE;
                    while(GetMsg(FocusPort) != NULL)
                        fired = TRUE;
                    if (fired)
                    {
                        FocusTimer->tr_time.tv_secs = 0;
                        FocusTimer->tr_time.tv_micro = 100000;
                        SendIO((struct IORequest *)FocusTimer);
                    }
                }

                CheckMousePosition();
            }
        }
        // ---- end of main loop
    }
    else
    {
        printf("No prefs\n");
        retval = RETURN_ERROR;
    }
    
bailout:
    CloseMainWindow();

    if (NotRequest)
    {
        if (NotRequest->nr_Name)
            EndNotify(NotRequest); // replies all pending messages
        FreeVec(NotRequest);
    }

    if (BIBport)
        DeleteMsgPort(BIBport);

    if (ScreenNotifyHandle)
        EndScreenNotify(ScreenNotifyHandle);

    if (ScreenNotifyPort)
        DeleteMsgPort(ScreenNotifyPort);

    if (WallpaperNotRequest)
    {
        if (WallpaperNotRequest->nr_Name)
EndNotify(WallpaperNotRequest);
        FreeVec(WallpaperNotRequest);
    }

    if (WallpaperPort)
        DeleteMsgPort(WallpaperPort);

    if (FocusTimer)
    {
        if (FocusTimer->tr_node.io_Device)
        {
            AbortIO((struct IORequest *)FocusTimer);
            WaitIO((struct IORequest *)FocusTimer);
        }
        DeleteIORequest((struct IORequest *)FocusTimer);
    }

    if (FocusPort)
        DeleteMsgPort(FocusPort);
    
    for(x=0; x<SUM_ICON; x++)
    {
        if(Icon[x] != NULL)
        {
            FreeDiskObject(Icon[x]);
            FreeI64(x);
        }
    }

    if(BMP_Buffer)
        FreeBitMap(BMP_Buffer);
    if(BMP_DoubleBuffer)
        FreeBitMap(BMP_DoubleBuffer);
    if(BMP_Wallpaper)
        FreeBitMap(BMP_Wallpaper);

    for(x=0; x<3; x++)
    {
        if(picture[x])
            DisposeDTObject(picture[x]);
    }

    if (TF_SysFont)
        CloseFont(TF_SysFont);
    if(TF_LabelFont)
        CloseFont(TF_LabelFont);
    if (rda)
        FreeArgs(rda);
    if (dob)
        FreeDiskObject(dob);

    FreeVec(argSysFont);
    FreeVec(argLabelFont);

    return retval;
}


static STRPTR TrimStr(STRPTR s)
{
    STRPTR end;

    while (*s == ' ' || *s == '\t')
        s++;

    if (*s == '\0')
        return s;

    end = s + strlen(s) - 1;
    while (end > s && (*end == ' ' || *end == '\t'))
        *end-- = '\0';

    return s;
}


static LONG ClampL(LONG v, LONG lo, LONG hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void ParseSetting(STRPTR s)
{
    STRPTR v = (STRPTR)strchr((char *)s, '=');
    LONG n;

    if (!v)
        return;
    *v++ = '\0';
    n = atoi((char *)v);

    if      (!strcmp((char *)s, "BLUR"))      Glass.blur   = ClampL(n, 0, 60);
    else if (!strcmp((char *)s, "TINT"))      Glass.tint   = ClampL(n, 0, 100);
    else if (!strcmp((char *)s, "CORNER"))    Glass.corner = ClampL(n, 0, 40);
    else if (!strcmp((char *)s, "SHADOW"))    Glass.shadow = ClampL(n, 0, 100);
    else if (!strcmp((char *)s, "ALIGN"))     Align        = ClampL(n, 0, 2);      /* 0 centre, 1 left corner, 2 right corner */
    else if (!strcmp((char *)s, "GLASS"))     GlassOn      = (n != 0);
    else if (!strcmp((char *)s, "GAP"))       PadBottom    = ClampL(n, 0, 60);
    else if (!strcmp((char *)s, "SPACE"))     Spacing      = ClampL(n, 0, 60);
    else if (!strcmp((char *)s, "HEIGHT"))    ExtraHeight  = ClampL(n, 0, 60);
    else if (!strcmp((char *)s, "BARANIM"))   BarAnim      = ClampL(n, 0, 3);
    else if (!strcmp((char *)s, "ICONANIM"))  IconAnim     = ClampL(n, 0, 3);
    else if (!strcmp((char *)s, "ANIMSPEED")) AnimSpeed    = ClampL(n, 1, 5);
    else if (!strcmp((char *)s, "DRAWER"))
    {
        if (DrawerCfg < MAX_DRAWERS && !DrawersDone)
        {
            char *semi, *pth = Drawer[DrawerCfg].path;
            LONG len;
            strncpy(pth, (char *)v, 254); pth[254] = '\0';
            Drawer[DrawerCfg].label[0] = '\0';
            semi = strchr(pth, ';');
            if (semi) { *semi = '\0'; strncpy(Drawer[DrawerCfg].label, (char *)TrimStr((STRPTR)(semi + 1)), 39); Drawer[DrawerCfg].label[39] = '\0'; }
            len = (LONG)strlen(pth);
            while (len > 1 && pth[len - 1] == '/') pth[--len] = '\0';
            if (pth[0]) DrawerCfg++;
        }
    }
    else if (!strcmp((char *)s, "TINTCOLOR"))
    {
        ULONG c = (ULONG)strtoul((char *)v, NULL, 16);
        TintR = (UBYTE)((c >> 16) & 0xFF);
        TintG = (UBYTE)((c >> 8) & 0xFF);
        TintB = (UBYTE)(c & 0xFF);
    }
}


/* ---- "Add or remove programs": every icon gets a small x, a + tile ends the programs and another ends the drawers; a click on the Workbench ends it ---- */
#define BIB_PREFS_ARC "ENVARC:Iconbar.prefs"

static void AddPlusIcon(LONG kind)                          /* kind 1 = add a program, 2 = add a drawer */
{
    struct Icon_Struct *I; LONG i = IconCounter;
    if (i >= SUM_ICON - 1) return;
    I = &Icons[i];
    Icon[i] = NewDiskObject(WBPROJECT);                      /* an empty icon: the picture is the + tile */
    if (!Icon[i]) return;
    I64[i][0] = Edit_PlusTile(ICON_BOX, 0);
    I64[i][1] = Edit_PlusTile(ICON_BOX, 1);
    if (!I64[i][0]) { FreeDiskObject(Icon[i]); Icon[i] = NULL; FreeI64(i); return; }
    I->Icon_Path[0] = '\0';
    I->Icon_Width = ICON_BOX; I->Icon_Height = ICON_BOX;
    strcpy(I->IK_LabelBuf, kind == 2 ? "Add drawer" : "Add program");
    I->IK_Label = I->IK_LabelBuf;
    I->Icon_Status = 0; I->Icon_Plus = kind; I->Icon_Drawer = (kind == 2); I->Icon_OK = TRUE;
    IconCounter++;
    if (kind == 2) DrawersLoaded++;
}

static void LoadDrawerIcons(void)
{
    LONG d;
    DrawersDone = TRUE;
    for (d = 0; d < DrawerCfg && IconCounter < SUM_ICON - 1; d++)
    {
        struct Icon_Struct *I = &Icons[IconCounter];
        strncpy(I->Icon_Path, Drawer[d].path, 254);
        I->Icon_Path[254] = '\0';
        Icon[IconCounter] = GetIconTags(I->Icon_Path, ICONGETA_FailIfUnavailable, FALSE, ICONGETA_RemapIcon, FALSE, TAG_DONE);
        if (!Icon[IconCounter])
            continue;
        I->Icon_Width = 0; I->Icon_Height = 0;
        IconControl(Icon[IconCounter], ICONCTRLA_GetWidth, &I->Icon_Width, ICONCTRLA_GetHeight, &I->Icon_Height,
            ICONCTRLA_SetNewIconsSupport, TRUE, TAG_END);
        if (I->Icon_Width == 0)  I->Icon_Width  = Icon[IconCounter]->do_Gadget.Width;
        if (I->Icon_Height == 0) I->Icon_Height = Icon[IconCounter]->do_Gadget.Height;
        LayoutIcon(Icon[IconCounter], MyScreen, NULL);
        MakeI64(IconCounter);
        if (Drawer[d].label[0])
            strncpy(I->IK_LabelBuf, Drawer[d].label, 63);
        else if (*FilePart(I->Icon_Path))
            strncpy(I->IK_LabelBuf, (char *)FilePart(I->Icon_Path), 63);   /* a volume ("Work:") has no file part: use its name */
        else
        {
            strncpy(I->IK_LabelBuf, I->Icon_Path, 63);
            if (strchr(I->IK_LabelBuf, ':')) *strchr(I->IK_LabelBuf, ':') = '\0';
        }
        I->IK_LabelBuf[63] = '\0';
        I->IK_Label = I->IK_LabelBuf;
        I->Icon_Status = 0;
        I->Icon_Drawer = TRUE;
        I->Icon_OK = TRUE;
        IconCounter++;
        DrawersLoaded++;
    }
}

static BOOL ReadPrefs(void)
{
    BPTR Prefs;
    LONG x, LengthText, NumberCharacters;

    Icons[0].Icon_OK = FALSE;
    IconCounter = 0;
    LevelCounter = 0;
    Length = 0;
    DrawerCfg = 0;
    DrawersLoaded = 0;
    DrawersDone = FALSE;

    if((Prefs = Open(BIB_PREFS, MODE_OLDFILE)))
    {
        FGets(Prefs, Icons[0].Icon_Path, 255);

        if(strncmp(Icons[0].Icon_Path, "BOING_PREFS", 11) != 0)
        {
            Close(Prefs);
            puts("Prefs error\n");
            return FALSE;
        }

        if((MyScreen=LockPubScreen(NULL)))
        {
            strcpy(Levels[0].Level_Name, "Main");               /* the bar is one single page */
            Levels[0].Beginning = 0;
            LevelCounter = 1;
            while(FGets(Prefs, Icons[IconCounter].Icon_Path, 255) && IconCounter < SUM_ICON)
            {
                NumberCharacters = strlen(Icons[IconCounter].Icon_Path);
                Icons[IconCounter].Icon_Path[NumberCharacters-1] = '\0';
                if(Icons[IconCounter].Icon_Path[0] == '@')           /* v3 setting line */
                {
                    ParseSetting(Icons[IconCounter].Icon_Path + 1);
                    continue;
                }
                if(Icons[IconCounter].Icon_Path[0] == '\0')          /* blank line */
                    continue;
                if(Icons[IconCounter].Icon_Path[0] == ';')           /* a page line from an older prefs file: there is only one page now, its icons stay on it */
                    continue;
                else
                {
                    STRPTR custom = NULL;
                    char *semi;

                    // Optional ";CustomName" suffix: use it as the icon label
                    // and strip it from the path before loading the icon.
                    semi = strchr(Icons[IconCounter].Icon_Path, ';');
                    if (semi)
                    {
                        if (semi[1] != '\0')
                            custom = TrimStr(semi + 1);
                        *semi = '\0';
                    }

                    if((Icon[IconCounter] = GetIconTags(Icons[IconCounter].Icon_Path,
                        ICONGETA_RemapIcon, FALSE,
                        TAG_DONE)))
                    {
                        IconControl(Icon[IconCounter],
                            ICONCTRLA_GetWidth, &Icons[IconCounter].Icon_Width,
                            ICONCTRLA_GetHeight, &Icons[IconCounter].Icon_Height,
                            ICONCTRLA_SetNewIconsSupport, TRUE,
                            TAG_END);

                        if(Icons[IconCounter].Icon_Width == 0)
                        {
                            Icons[IconCounter].Icon_Width = Icon[IconCounter]->do_Gadget.Width;
                        }

                        if(Icons[IconCounter].Icon_Height == 0)
                        {
                            Icons[IconCounter].Icon_Height = Icon[IconCounter]->do_Gadget.Height;
                        }

                        LayoutIcon(Icon[IconCounter], MyScreen, NULL);
                        MakeI64(IconCounter);        // every icon is shown in a 64 x 64 box

                        // ---------------------- Extract Label from path to icon

                        if (custom && *custom != '\0')
                        {
                            strncpy(Icons[IconCounter].IK_LabelBuf, custom, 63);
                            Icons[IconCounter].IK_LabelBuf[63] = '\0';
                            Icons[IconCounter].IK_Label = Icons[IconCounter].IK_LabelBuf;
                        }
                        else
                            Icons[IconCounter].IK_Label = FilePart((Icons[IconCounter].Icon_Path));

                        // --------------------------------------------------

                        Icons[IconCounter].Icon_OK = TRUE;
                        Icons[IconCounter].Icon_Drawer = FALSE;
                        IconCounter++;

                        if(IconCounter == SUM_ICON)
                            break;
                    }
                    else
                        printf("No icon %s.\n", Icons[IconCounter].Icon_Path);
                }
            }
            Close(Prefs);

            if(EditMode) AddPlusIcon(1);                     /* the + that ends the programs */
            if(!DrawersDone && LevelCounter >= 1)
                LoadDrawerIcons();
            if(EditMode) AddPlusIcon(2);                     /* the + that ends the drawers */

            if(DrawersLoaded > 0 && TF_LabelFont == NULL)         /* the drawer names need the small label font */
            {
                if((TF_LabelFont = OpenDiskFont(&LabelFont)) == NULL)
                {
                    LabelFont.ta_Name = (char *)sysfontName;
                    LabelFont.ta_Flags = FPF_ROMFONT;
                    LabelFont.ta_YSize = 9;
                    TF_LabelFont = OpenFont(&LabelFont);
                }
            }

            ScreenWidth = MyScreen->Width;
            ScreenHeight  = MyScreen->Height;

            UnlockPubScreen(NULL, MyScreen);

            Levels[LevelCounter].Beginning = IconCounter;
            if (SetWindowParameters() == FALSE)
            {
                puts("Failed to set window parameters");
                return FALSE;
            }

            IconCounter = Levels[1].Beginning;
            WindowWidth = Levels[0].WindowPos_X;
            WindowHeight = Levels[0].WindowPos_Y;
            ComputeWindowPosition();
            CurrentLevel= 0;

            // add Settings menu entry
            sprintf(Levels[LevelCounter].Level_Name, "%s", _(MSG_MENU_SETTINGS));
            sprintf(Names.IText, "%s", Levels[LevelCounter].Level_Name);
            LengthText = IntuiTextLength(&Names);
            if(LengthText > Length)
                Length = LengthText;
            LevelCounter++;

            // add Quit menu entry
            sprintf(Levels[LevelCounter].Level_Name, "%s", _(MSG_MENU_QUIT));
            sprintf(Names.IText, "%s", Levels[LevelCounter].Level_Name);
            LengthText = IntuiTextLength(&Names);
            if(LengthText > Length)
                Length = LengthText;
            LevelCounter++;

            Length += 10;
        }
        else
            puts("Can't lock public screen");
    }
    return Icons[0].Icon_OK;
}


static void LoadBackground(void)
{
    LONG x;
    IPTR iw, ih;

    STRPTR names[3] = {"Images:bibgfx/left",
        "Images:bibgfx/middle",
        "Images:bibgfx/right"};

    for(x=0; x<3; x++)
    {
        picture[x] = NewDTObject (names[x],
            DTA_GroupID, GID_PICTURE,
            PDTA_Remap, TRUE,
            PDTA_DestMode, PMODE_V43,
            OBP_Precision, PRECISION_IMAGE,
            PDTA_Screen, (IPTR)MyScreen,
            TAG_END);

        if(picture[x])
        {
            DoDTMethod (picture[x], NULL, NULL, DTM_PROCLAYOUT, NULL, DTSIF_NEWSIZE);

            iw = 0;
            ih = 0;
            GetDTAttrs (picture[x],
                PDTA_DestBitMap,  (IPTR)&bm[x],
                DTA_NominalHoriz, (IPTR)&iw,
                DTA_NominalVert,  (IPTR)&ih,
                TAG_END);

            BackgroundData[x].Width  = (LONG)iw;
            BackgroundData[x].Height = (LONG)ih;
        }
    }
}


static void DrawBarTile(Object *obj, struct BitMap *bm, LONG x, LONG y, LONG w, LONG h)
{
    APTR dti;

    dti = ObtainDTDrawInfoA(obj, NULL);
    if (dti)
    {
        if (DrawDTObjectA(&RP_Buffer, obj, x, y, w, h, 0, 0, NULL) == FALSE)
            BltBitMapRastPort(bm, 0, 0, &RP_Buffer, x, y, w, h, 0xC0);
        ReleaseDTDrawInfo(obj, dti);
    }
    else
        BltBitMapRastPort(bm, 0, 0, &RP_Buffer, x, y, w, h, 0xC0);
}


static BOOL SetWindowParameters(void)
{
    LONG x, y, z;

    Window_Max_X=0;
    Window_Max_Y=0;
    SepX = -1;

    Icons[0].Icon_PositionX = 0;

    for(y=0; y<(LevelCounter); y++)
    {
        WindowHeight  = 0;
        WindowWidth = 0;

        IconCounter = Levels[y+1].Beginning;

        for(x=Levels[y].Beginning; x<IconCounter; x++)
        {
            if(Icons[x].Icon_OK)
            {
                if(Icons[x].Icon_Height > WindowHeight)
                {
                    WindowHeight = Icons[x].Icon_Height;
                }

                if(Icons[x].Icon_Width > IconWidth)
                {
                    IconWidth = Icons[x].Icon_Width;
                }

                // ------------- Calculate lenght of Label

                strncpy(IT_Labels, Icons[x].IK_Label, sizeof(IT_Labels) - 1);
                IT_Labels[sizeof(IT_Labels) - 1] = '\0';

                if(Icons[x].Icon_Drawer)
                    Icons[x].IK_Label_Length = (LONG)strlen(IT_Labels) < DRAWER_CHARS ? (LONG)strlen(IT_Labels) : DRAWER_CHARS;
                else
                for(z=strlen(IT_Labels); z>1; z--)
                {
                    IT_Labels[z - 1] = '\0';

                    if(IntuiTextLength(&Labels) < Icons[x].Icon_Width + Spacing)
                    {
                        Icons[x].IK_Label_Length = z;
                        break;
                    }
                }

                // ----------------------------------------

                if((WindowWidth + Icons[x].Icon_Width + 35) > ScreenWidth)
                {
                    IconCounter = x;
                    Levels[y+1].Beginning = x;
                    break;
                }

                WindowWidth = WindowWidth + Icons[x].Icon_Width + Spacing;
                Icons[x].Icon_PositionY = LabelFont.ta_YSize + 1;

                if(y == 0 && (x+1) < IconCounter && Icons[x+1].Icon_OK && Icons[x+1].Icon_Drawer && !Icons[x].Icon_Drawer)
                {
                    SepX = WindowWidth + SEP_GAP / 2 - Spacing / 2 + 15 + PadX;      /* the line between programs and drawers */
                    WindowWidth += SEP_GAP;
                }

                if((x+1) != IconCounter)
                {
                    Icons[x+1].Icon_PositionX = WindowWidth;
                }
            }
            else
                break;
        }

        for(x=Levels[y].Beginning; x<IconCounter; x++)
        {
            if(Icons[x].Icon_OK)
            {
                Icons[x].Icon_PositionX = Icons[x].Icon_PositionX + 15 + PadX; 
                Icons[x].Icon_PositionY = WindowHeight / 2 - Icons[x].Icon_Height / 2 + 15 + PadTop + ExtraHeight / 2;
                if(y == 0 && DrawersLoaded > 0)
                    Icons[x].Icon_PositionY -= DRAWER_LIFT;
            }
        }

        Levels[y].WindowPos_X = WindowWidth + 30 + 2 * PadX;
        Levels[y].WindowPos_Y = WindowHeight  + 20 + PadTop + PadBottom + ExtraHeight;

        // ------------- Up the icon if labeling is ON

        if(B_Labels == TRUE)
            Levels[y].WindowPos_Y =  Levels[y].WindowPos_Y + LabelFont.ta_YSize + 1;
        if(y == 0 && DrawersLoaded > 0)
        {
            LONG more = DRAWER_PH() - DRAWER_LIFT - ExtraHeight / 2;      /* the pill sits right under the icon */
            if(more > 0)
                Levels[y].WindowPos_Y += more;
        }

        // ----------------------------------

        if(Levels[y].WindowPos_X > ScreenWidth)
            Levels[y].WindowPos_X = WindowWidth;

        if(Window_Max_X < Levels[y].WindowPos_X)
            Window_Max_X = Levels[y].WindowPos_X;

        if(Window_Max_Y < Levels[y].WindowPos_Y)
            Window_Max_Y = Levels[y].WindowPos_Y;
    }

    if((MyScreen=LockPubScreen(NULL)))
    {
        BMP_Buffer = AllocBitMap(Window_Max_X,
            Window_Max_Y,
            GetBitMapAttr(MyScreen->RastPort.BitMap,
            BMA_DEPTH),
            BMF_MINPLANES|BMF_CLEAR,
            MyScreen->RastPort.BitMap);

        if (BMP_Buffer == NULL)
        {
            return FALSE;
        }

        InitRastPort(&RP_Buffer);
        RP_Buffer.BitMap = BMP_Buffer;
        RP_Buffer.Layer = NULL;

        BMP_Wallpaper = AllocBitMap(Window_Max_X,
            Window_Max_Y,
            GetBitMapAttr(MyScreen->RastPort.BitMap,
            BMA_DEPTH),
            BMF_MINPLANES|BMF_CLEAR,
            MyScreen->RastPort.BitMap);

        if (BMP_Wallpaper == NULL)
        {
            return FALSE;
        }

        InitRastPort(&RP_Wallpaper);
        RP_Wallpaper.BitMap = BMP_Wallpaper;
        RP_Wallpaper.Layer = NULL;

        BMP_DoubleBuffer = AllocBitMap(IconWidth + 8,
            Window_Max_Y,
            GetBitMapAttr(MyScreen->RastPort.BitMap,
            BMA_DEPTH),
            BMF_MINPLANES|BMF_CLEAR,
            MyScreen->RastPort.BitMap);
        if (BMP_DoubleBuffer == NULL)
        {
            return FALSE;
        }

        InitRastPort(&RP_DoubleBuffer);
        RP_DoubleBuffer.BitMap = BMP_DoubleBuffer;
        RP_DoubleBuffer.Layer = NULL;

        UnlockPubScreen(NULL,MyScreen);
    }
    return TRUE;
}


static BOOL EditClickedAway(void)
{
    struct Window *aw = ((struct IntuitionBase *)IntuitionBase)->ActiveWindow;
    if (EditBusy || aw == MainWindow) return FALSE;                    /* a requester is open, or the bar is the active window again */
    if (Edit_Tenths() - EditStamp < 8) return FALSE;                   /* the menu or requester just closed: stale message */
    return TRUE;
}

static void EditClick(LONG x, LONG mx, LONG my)
{
    struct Icon_Struct *I = &Icons[x];
    char path[255], line[300];
    BOOL ok = FALSE;

    if (I->Icon_Plus)
    {
        EditBusy = TRUE;
        if (I->Icon_Plus == 2) { ok = Edit_PickDrawer(MyScreen, path, sizeof(path)); if (ok) snprintf(line, sizeof(line), "@DRAWER=%s", path); }
        else                   { ok = Edit_PickProgram(MyScreen, path, sizeof(path)); if (ok) snprintf(line, sizeof(line), "%s", path); }
        EditBusy = FALSE;
        if (MainWindow) ActivateWindow(MainWindow);
        EditStamp = Edit_Tenths();
        if (ok) Edit_PrefsAdd(BIB_PREFS, BIB_PREFS_ARC, line);          /* the bar sees the new file and rebuilds itself */
    }
    else if (Edit_BadgeHit(mx - I->Icon_PositionX, my - I->Icon_PositionY, ICON_BOX))
        Edit_PrefsRemove(BIB_PREFS, BIB_PREFS_ARC, I->Icon_Path, I->Icon_Drawer);
}

static void Decode_Toolbar_IDCMP(struct IntuiMessage *KomIDCMP)
{
    LONG x;

    switch(KomIDCMP->Class)
    {
        case IDCMP_CLOSEWINDOW:
            BiB_Exit = TRUE;
            break;

        case IDCMP_MOUSEMOVE:
            if(KomIDCMP->MouseX < 0 ||
                KomIDCMP->MouseX >= WindowWidth ||
                KomIDCMP->MouseY < 0 ||
                KomIDCMP->MouseY >= WindowHeight)
            {
                /* Not over the toolbar - nothing to update. */
                break;
            }

            for(MouseIcon=Levels[CurrentLevel].Beginning; MouseIcon<IconCounter; MouseIcon++)
            {
                if(Icons[MouseIcon].Icon_OK)
                {

                    if((ScreenHeight - MyScreen->MouseY) > WindowHeight)
                    {
                        Window_Active = FALSE;
                    }

                    if(KomIDCMP->MouseX > Icons[MouseIcon].Icon_PositionX &&
                        KomIDCMP->MouseX < Icons[MouseIcon].Icon_PositionX + Icons[MouseIcon].Icon_Width &&
                        KomIDCMP->MouseY > 0 &&
                        KomIDCMP->MouseY < WindowHeight - 5)
                    {
                        if((Icons[MouseIcon].Icon_Status & ICON_ACTIVE) != ICON_ACTIVE)
                        {
                            for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
                            {
                                Icons[x].Icon_Status = Icons[x].Icon_Status & 0x07;
                            }

                            Icons[MouseIcon].Icon_Status = ICON_ACTIVE | (SELECTED_ICON * lbm);
                        }
                        break;
                    }
                    Icons[MouseIcon].Icon_Status = Icons[MouseIcon].Icon_Status & 0x07;
                }
            }
            break;


        case IDCMP_MOUSEBUTTONS:
            switch (KomIDCMP->Code)
            {
                case SELECTDOWN:
                    Icons[MouseIcon].Icon_Status = Icons[MouseIcon].Icon_Status | SELECTED_ICON;
                    lbm = 1;

                    break;

                case SELECTUP:
                    lbm = 0;

                    if(EditMode)                                  /* add or remove: nothing is started */
                    {
                        if((Icons[MouseIcon].Icon_Status & (SELECTED_ICON | ICON_ACTIVE)) == (SELECTED_ICON | ICON_ACTIVE))
                            EditClick(MouseIcon, KomIDCMP->MouseX, KomIDCMP->MouseY);
                    }
                    else if((Icons[MouseIcon].Icon_Status & (SELECTED_ICON | ICON_ACTIVE)) == (SELECTED_ICON | ICON_ACTIVE))
                    {
                        if(Icons[MouseIcon].Icon_Drawer)
                            OpenDrawer(MouseIcon);
                        else
                        {
                            Blink_Icon(MouseIcon);
                            Launch_Program(Icons[MouseIcon].Icon_Path);
                        }
                    }

                    Icons[MouseIcon].Icon_Status = Icons[MouseIcon].Icon_Status & 0xBF; //10001111b

                    break;

                case MENUDOWN:
                    rbm = 1;
                    ShowLevelMenu();
                    break;

            }
            break;

        case IDCMP_RAWKEY:
            switch(KomIDCMP->Code)
            {
                case RAWKEY_ESCAPE:
                    if((KomIDCMP->Qualifier) & IEQUALIFIER_LSHIFT)
                    {
                        BiB_Exit = TRUE;
                    }
                    else if(EditMode)
                    {
                        EditMode = FALSE; EditPending = TRUE;
                    }
                    break;

                case RAWKEY_F1:
                    for(x=0; x<SUM_ICON; x++)
                    {
                        if(Icon[x] != NULL)
                        {
                            LayoutIcon(Icon[x],
                                MyScreen,
                                NULL);
                        }
                    }

                    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
                    {
                        if(Icon[x] != NULL)
                        {
                            Draw64(MainWindow->RPort, x, Icons[x].Icon_PositionX, Icons[x].Icon_PositionY, IDS_NORMAL);
                        }
                    }
                    break;

                case RAWKEY_F4:
                    Settings();
                    break;
            }
            break;

        case IDCMP_INACTIVEWINDOW:
            if(rbm == 0)
                Window_Active = FALSE;
            lbm = 0;

            if(EditMode && EditClickedAway())                 /* a click on the Workbench or another window ends it */
            {
                EditMode = FALSE; EditPending = TRUE;
            }

            if(Static)
            {
                for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
                {
                    if(Icons[x].Icon_Status != 0)
                    {
                        Icons[x].Icon_Status = 0;
                        Insert_Icon(IDS_NORMAL, x);
                    }
                }
            }
            break;

        case IDCMP_INTUITICKS:
            Change_State(0);
            break;
    }
}


static void Change_State(LONG Mode)
{
    LONG x;

    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
    {
        if(Icons[x].Icon_OK)
        {
            /* Stop the hover bounce as soon as the mouse leaves the icon,
               even if no MOUSEMOVE message was delivered for it. */
            if(Icons[x].Icon_Status & ICON_ACTIVE)
            {
                LONG mx = MainWindow->MouseX;
                LONG my = MainWindow->MouseY;

                if(!(mx >= Icons[x].Icon_PositionX &&
                        mx < Icons[x].Icon_PositionX + Icons[x].Icon_Width &&
                        my > 0 &&
                        my < WindowHeight - 5))
                {
                    Icons[x].Icon_Status = Icons[x].Icon_Status & 0x07;
                }
            }

            if(Icons[x].Icon_Status != 0)
            {
                if(Mode == 0)
                {
                    if((Icons[x].Icon_Status & ICON_ACTIVE) == 0 && Icons[x].Icon_Status < 4)
                    {
                        Icons[x].Icon_Status = (Icons[x].Icon_Status - 1) & 0xC7; // 11000111b
                    }
                    else
                    {
                        Icons[x].Icon_Status = (Icons[x].Icon_Status + 1) & 0xC7;
                    }
                }
                else
                {
                    Icons[x].Icon_Status = 0;
                }

                Insert_Icon((Icons[x].Icon_Status & SELECTED_ICON) ? IDS_SELECTED : IDS_NORMAL, x);
            }
        }
    }
}


static void Insert_Icon(LONG Mode, LONG NrIcon)
{
    BltBitMapRastPort(BMP_Buffer,
        CacheRelX + Icons[NrIcon].Icon_PositionX,
        CacheRelY,
        &RP_DoubleBuffer,
        0,
        0,
        Icons[NrIcon].Icon_Width + 1,
        WindowHeight,
        0xC0);

    Draw64(&RP_DoubleBuffer, NrIcon, 0, Icons[NrIcon].Icon_PositionY - MovingTable[(Icons[NrIcon].Icon_Status & 0x07)] - IconLift, Mode);

    BltBitMapRastPort(BMP_DoubleBuffer,
        0,
        0,
        MainWindow->RPort,
        Icons[NrIcon].Icon_PositionX,
        0,
        Icons[NrIcon].Icon_Width + 1,
        WindowHeight,
        0xC0);

    if (Icons[NrIcon].Icon_Drawer)
        DrawerMarquee(NrIcon, (Icons[NrIcon].Icon_Status & ICON_ACTIVE) ? TRUE : FALSE);
}


static void Blink_Icon(LONG NrIcon)
{
    static const BYTE hop[] = { 5, 10, 14, 16, 14, 10, 5, 0, 4, 6, 4, 0 };
    LONG x, Mode=IDS_SELECTED;

    if (IconAnim == 0)                         /* none */
        return;

    if (IconAnim == 2)                         /* bounce: the icon hops up and settles */
    {
        for(x=0; x<(LONG)(sizeof(hop)/sizeof(hop[0])); x++)
        {
            IconLift = hop[x];
            Insert_Icon(IDS_SELECTED, NrIcon);
            Delay(1);
        }
        IconLift = 0;
        Insert_Icon(IDS_NORMAL, NrIcon);
        return;
    }

    if (IconAnim == 3)                         /* pulse: slow glow */
    {
        for(x=0; x<6; x++)
        {
            Insert_Icon(Mode, NrIcon);
            Delay(5);
            Mode = (Mode == IDS_NORMAL) ? IDS_SELECTED : IDS_NORMAL;
        }
        Insert_Icon(IDS_NORMAL, NrIcon);
        return;
    }

    for(x=0; x<8; x++)                         /* blink (the classic one) */
    {
        Insert_Icon(Mode, NrIcon);
        Delay(3);

        if(Mode == IDS_NORMAL)
            Mode = IDS_SELECTED;
        else
            Mode = IDS_NORMAL;
    }
}


/* ---------------------------------------------------------------- opening animation of the bar */
static LONG BounceOut(LONG t)                   /* t = 0..1000, returns 0..1000 */
{
    LONG u;
    if (t < 364)  return (LONG)((7563L * t * t) / 1000000L);
    if (t < 727)  { u = t - 545; return (LONG)(((7563L * u * u) / 1000000L) + 750); }
    if (t < 909)  { u = t - 818; return (LONG)(((7563L * u * u) / 1000000L) + 937); }
    u = t - 955; return (LONG)(((7563L * u * u) / 1000000L) + 984);
}

static void PlayBarAnim(void)
{
    LONG w = WindowWidth, h = WindowHeight, n, i, t, e, off, depth, x, k;
    struct BitMap *bmA = NULL;
    struct RastPort rpA;
    UBYTE *pa = NULL, *pb = NULL, *pf = NULL;

    if (!MainWindow || !BMP_Buffer || !BMP_Wallpaper || w < 8 || h < 8)
        return;

    depth = GetBitMapAttr(BMP_Buffer, BMA_DEPTH);
    n = 24 / ClampL(AnimSpeed, 1, 5);
    if (n < 4) n = 4;

    /* the finished bar (background + labels + icons) in an off-screen bitmap */
    bmA = AllocBitMap(w, h, depth, BMF_MINPLANES, BMP_Buffer);
    if (!bmA)
        return;
    InitRastPort(&rpA);
    rpA.BitMap = bmA;
    rpA.Layer = NULL;
    BltBitMapRastPort(BMP_Buffer, CacheRelX, CacheRelY, &rpA, 0, 0, w, h, 0xC0);
    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
    {
        if(Icon[x] != NULL)
        {
            Draw64(&rpA, x, Icons[x].Icon_PositionX, Icons[x].Icon_PositionY, IDS_NORMAL);
        }
    }

    if (BarAnim == 3 && depth >= 15)           /* fade: blend wallpaper -> bar */
    {
        pa = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
        pb = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
        pf = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
        if (pa && pb && pf)
        {
            ReadPixelArray(pa, 0, 0, w * 3, &RP_Wallpaper, CacheRelX, CacheRelY, w, h, RECTFMT_RGB);
            ReadPixelArray(pb, 0, 0, w * 3, &rpA, 0, 0, w, h, RECTFMT_RGB);
            for(i=1; i<=n; i++)
            {
                t = (i * 256) / n;
                for(k=0; k<w*h*3; k++)
                    pf[k] = (UBYTE)((pa[k] * (256 - t) + pb[k] * t) >> 8);
                WritePixelArray(pf, 0, 0, w * 3, MainWindow->RPort, 0, 0, w, h, RECTFMT_RGB);
                Delay(1);
            }
        }
    }
    else                                       /* slide up (1) or slide up with a bounce (2) */
    {
        for(i=1; i<=n; i++)
        {
            t = (i * 1000) / n;
            if (BarAnim == 2)
                e = BounceOut(t);
            else
                e = 1000 - ((1000 - t) * (1000 - t) / 1000) * (1000 - t) / 1000;   /* ease-out cubic */
            e = ClampL(e, 0, 1000);
            off = h - (h * e) / 1000;
            off = ClampL(off, 0, h);
            if (off > 0)
                BltBitMapRastPort(BMP_Wallpaper, CacheRelX, CacheRelY, MainWindow->RPort, 0, 0, w, off, 0xC0);
            if (off < h)
                BltBitMapRastPort(bmA, 0, 0, MainWindow->RPort, 0, off, w, h - off, 0xC0);
            Delay(1);
        }
    }

    FreeVec(pa); FreeVec(pb); FreeVec(pf);
    FreeBitMap(bmA);
}


static void ApplyGlass(void)
{
    LONG w = WindowWidth, h = WindowHeight;
    UBYTE *px;

    if (!BMP_Buffer || w < 8 || h < 8)
        return;
    if (GetBitMapAttr(BMP_Buffer, BMA_DEPTH) < 15)      /* needs a hi/true-colour screen */
        return;

    px = AllocVec((ULONG)(w * h * 3), MEMF_ANY);
    if (!px)
        return;

    ReadPixelArray(px, 0, 0, w * 3, &RP_Buffer, CacheRelX, CacheRelY, w, h, RECTFMT_RGB);
    glass_set_tint(TintR, TintG, TintB, Glass.tint);
    glass_set_edges(Align == 1, Align == 2);                 /* a dock on the left/right touches the monitor edge: no side texture there */
    glass_set_noblur(Glass.blur <= 0);                       /* Blur 0 = no blur, edge lines only */
    blur_bar_rgb_ex(px, w, h, PadX, PadTop, w - 2 * PadX, h - PadTop - PadBottom, Glass.corner, Glass.blur, 0);
    glass_set_edges(0, 0); glass_set_noblur(0);
    if (CurrentLevel == 0 && DrawersLoaded > 0)
    {
        /* quiet name pills under the drawers + the line that separates them from the programs */
        LONG sr = 0, sg = 0, sb = 0, cnt = 0, xx, yy, lum, i;
        BOOL light;
        for (yy = PadTop + 4; yy < h - PadBottom - 2; yy += 4)
            for (xx = PadX + 8; xx < w - PadX - 8; xx += 6)
            {
                UBYTE *q = px + ((size_t)yy * w + xx) * 3;
                sr += q[0]; sg += q[1]; sb += q[2]; cnt++;
            }
        if (cnt) { sr /= cnt; sg /= cnt; sb /= cnt; }
        lum = (sr * 30 + sg * 59 + sb * 11) / 100;
        light = lum > 135;
        {
            LONG tr = light ? 38 : 236, tg = light ? 42 : 239, tb = light ? 54 : 246;
            DrawerCol = ((ULONG)((sr * 36 + tr * 64) / 100) << 16) | ((ULONG)((sg * 36 + tg * 64) / 100) << 8) | (ULONG)((sb * 36 + tb * 64) / 100);
        }
        for (i = Levels[0].Beginning; i < Levels[1].Beginning; i++)
        {
            if (Icons[i].Icon_OK && Icons[i].Icon_Drawer)
            {
                LONG ppx = Icons[i].Icon_PositionX + Icons[i].Icon_Width / 2, ppw, pph = DRAWER_PH();
                DrawerShown(i, IT_Labels, &ppw);
                DP_Blend(px, w, h, ppx - ppw / 2, Icons[i].Icon_PositionY + Icons[i].Icon_Height + 3, ppw, pph, pph / 2.0f, light ? -0.17f : 0.15f);
            }
        }
        if (SepX > 0 && SepX < w)
            DP_Blend(px, w, h, SepX, PadTop + 12, 1, h - PadTop - PadBottom - 28, 0.5f, light ? -0.11f : 0.13f);
    }
    WritePixelArray(px, 0, 0, w * 3, &RP_Buffer, CacheRelX, CacheRelY, w, h, RECTFMT_RGB);

    FreeVec(px);
}


static BOOL OpenMainWindow(void)
{
    LONG x, y, a;
    LONG cacheX;

    PrevActiveWindow = NULL;
    FocusOver = FALSE;
    FocusStableTicks = 0;

    /* The wallpaper cache is anchored to a fixed screen region so that a
       stale capture (used while a window covers the toolbar) still lines up
       with the current window. Vertically it covers the bottom Window_Max_Y
       screen rows; horizontally it depends on the alignment. */
    if (Align == 1)                          /* LEFT */
        cacheX = 0;
    else if (Align == 2)                     /* RIGHT */
        cacheX = ScreenWidth - Window_Max_X;
    else                                     /* CENTER */
        cacheX = ScreenWidth / 2 - Window_Max_X / 2;

    CacheRelX = BeginningWindow - cacheX;
    CacheRelY = Window_Max_Y - WindowHeight;

    if((MyScreen=LockPubScreen(NULL)))
    {
        if (!ToolbarAreaBlocked(BeginningWindow,
                ScreenHeight - WindowHeight,
                BeginningWindow + Window_Max_X - 1,
                ScreenHeight - 1))
        {
            BltBitMapRastPort(MyScreen->RastPort.BitMap,
                BeginningWindow - CacheRelX,
                ScreenHeight - Window_Max_Y,
                &RP_Buffer,
                0, 0,
                Window_Max_X,
                Window_Max_Y,
                0xC0);

            {   /* bare wallpaper from Wanderer's settings instead of whatever icons/windows are on the screen */
                UBYTE *wpx = (UBYTE *)AllocVec((ULONG)(Window_Max_X * Window_Max_Y * 3), MEMF_ANY);
                if (wpx)
                {
                    if (Wall_Read(wpx, MyScreen, BeginningWindow - CacheRelX, ScreenHeight - Window_Max_Y, Window_Max_X, Window_Max_Y))
                        WritePixelArray(wpx, 0, 0, Window_Max_X * 3, &RP_Buffer, 0, 0, Window_Max_X, Window_Max_Y, RECTFMT_RGB);
                    FreeVec(wpx);
                }
            }

            /* Keep a copy of the pure wallpaper for the case when a later
               capture has to be skipped because a window covers the toolbar. */
            BltBitMapRastPort(BMP_Buffer,
                0, 0,
                &RP_Wallpaper,
                0, 0,
                Window_Max_X,
                Window_Max_Y,
                0xC0);
        }
        else
        {
            /* A window covers the toolbar area: don't capture a window
               fragment. Restore the last known good wallpaper instead, so
               the old bar/labels are wiped before the new ones are drawn. */
            BltBitMapRastPort(BMP_Wallpaper,
                0, 0,
                &RP_Buffer,
                0, 0,
                Window_Max_X,
                Window_Max_Y,
                0xC0);
            WallpaperPending = TRUE;
        }

        UnlockPubScreen(NULL,MyScreen);
    }

    if (GlassOn)
        ApplyGlass();
    else if(picture[0] && picture[1] && picture[2])
    {
        y = WindowWidth - BackgroundData[0].Width - BackgroundData[2].Width;
        a = y / BackgroundData[1].Width;

        DrawBarTile(picture[0], bm[0],
            CacheRelX + 0,
            Window_Max_Y - BackgroundData[0].Height,
            BackgroundData[0].Width,
            BackgroundData[0].Height);

        for(x=0; x<a; x++)
        {
            DrawBarTile(picture[1], bm[1],
                CacheRelX + BackgroundData[0].Width + x * BackgroundData[1].Width,
                Window_Max_Y - BackgroundData[1].Height,
                BackgroundData[1].Width,
                BackgroundData[1].Height);
        }

        DrawBarTile(picture[1], bm[1],
            CacheRelX + BackgroundData[0].Width + x * BackgroundData[1].Width,
            Window_Max_Y - BackgroundData[1].Height,
            y - BackgroundData[1].Width * a,
            BackgroundData[1].Height);

        DrawBarTile(picture[2], bm[2],
            CacheRelX + WindowWidth - BackgroundData[2].Width,
            Window_Max_Y - BackgroundData[2].Height,
            BackgroundData[2].Width,
            BackgroundData[2].Height);
        }
        else if(picture[1])
        {
            for(x=0; x<WindowWidth; x=x+BackgroundData[1].Width)
            {
                DrawBarTile(picture[1], bm[1],
                    CacheRelX + x,
                    Window_Max_Y - BackgroundData[1].Height,
                    BackgroundData[1].Width,
                    BackgroundData[1].Height);
            }
        }

        // ---------- Labeling icon if NAMES is ON
        if(B_Labels == TRUE || DrawersLoaded > 0)
            IconLabel();

        if(Icon_Remap == TRUE)
        {
            for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
            {
                if(Icon[x]!=NULL)
                {
                    LayoutIcon(Icon[x], MyScreen, NULL);
                }
            }
        }

        if((MainWindow=OpenWindowTags(NULL,
            WA_Left, BeginningWindow,
            WA_Top, ScreenHeight - WindowHeight,
            WA_InnerWidth,  WindowWidth,
            WA_InnerHeight, WindowHeight,
            WA_ReportMouse, TRUE,
            WA_MouseQueue, 3,
            WA_Borderless, TRUE,
            WA_SizeGadget, FALSE,
            WA_Activate, FALSE,
            WA_PubScreenName, NULL,
            WA_BackFill, LAYERS_NOBACKFILL,
            WA_Flags, WFLG_NOCAREREFRESH|
            WFLG_SMART_REFRESH|
            WFLG_RMBTRAP,
            WA_IDCMP, IDCMP_NEWSIZE|
            IDCMP_RAWKEY|
            IDCMP_INACTIVEWINDOW|
            IDCMP_MOUSEMOVE|
            IDCMP_INTUITICKS|
            IDCMP_MOUSEBUTTONS,
            TAG_END)))
        {
            WindowMask = 1 << MainWindow->UserPort->mp_SigBit;
            { char v[12]; int k = (int)WindowHeight, d = 0, p = 0; char t[12]; if (k <= 0) k = 1; while (k) { t[d++] = (char)('0' + k % 10); k /= 10; } while (d) v[p++] = t[--d]; v[p] = 0;
              SetVar((CONST_STRPTR)"SanpOS/ReserveBottom", (CONST_STRPTR)v, -1, GVF_GLOBAL_ONLY); }   /* WinMax keeps maximized windows above the dock */

            if (BarAnim != 0)
                PlayBarAnim();

            BltBitMapRastPort(BMP_Buffer,
                CacheRelX, CacheRelY,
                MainWindow->RPort,
                0, 0,
                WindowWidth,
                WindowHeight,
                0xC0);

        for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
        {
            if(Icon[x] != NULL)
            {
                Draw64(MainWindow->RPort, x, Icons[x].Icon_PositionX, Icons[x].Icon_PositionY, IDS_NORMAL);
            }
        }
    }
    else
    {
        printf("Can't open main toolbar window\n");
        return FALSE;
    }

    Window_Open = TRUE;        
    Window_Active = TRUE;

    /* The toolbar is a background element: push it behind all other windows. */
    WindowToBack(MainWindow);

    return TRUE;
}


static void CloseMainWindow(void)
{
    LONG x;
    if(MainWindow)
        CloseWindow(MainWindow);
    MainWindow = NULL;
    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
    {
        Icons[x].Icon_Status = 0;
    }

    Window_Open = FALSE;
    WindowMask = 0;
}


static void CheckMousePosition(void)
{
    if (ScreenResetInProgress)
        return;

    if((MyScreen->MouseY > ScreenHeight - 8) &&
        Window_Open == FALSE &&
        MyScreen->MouseX > BeginningWindow &&
        MyScreen->MouseX < EndingWindow)
    {
        if(OpenMainWindow() == FALSE)
        {
            BiB_Exit = TRUE;
        }
    }

    // LJ: trying to make window active when going to very bottom of the screen
    //     even in static mode  - but it doesn't work because this code is checked 
    //     only in static=0 mode 

    else
        if ((MyScreen->MouseY > ScreenHeight - 8) &&
            Window_Open == TRUE &&
            MyScreen->MouseX > BeginningWindow &&
            MyScreen->MouseX < EndingWindow)
    {
            printf("LJ: You're at the very bottom! I should make this window active!\n"); 
            Window_Active = TRUE;
    }
}


static void Show_Selected_Level(void)
{
    CloseMainWindow();

    IconCounter   = Levels[CurrentLevel+1].Beginning;
    WindowWidth = Levels[CurrentLevel].WindowPos_X;
    WindowHeight  = Levels[CurrentLevel].WindowPos_Y;
    ComputeWindowPosition();

    //LJ: delay needed for AROS, otherwise garbage from old icons remains
    Delay(10); // 200 ms seems to be enough

    if(OpenMainWindow() == FALSE)
    {
        BiB_Exit = TRUE;
    }
}


/* The right-click menu of the bar: the rounded dark SanpOS menu (levels, a line, Settings, Quit). */
static void ShowLevelMenu(void)
{
    struct MMItem mi[SUM_LEVELS + 4];
    int n = 0, r;
    LONG x;

    mi[n].label = EditMode ? "Done adding and removing" : "Add or remove programs"; mi[n].id = 1002; mi[n].flags = 0; n++;
    mi[n].label = ""; mi[n].id = 0; mi[n].flags = MMF_SEP; n++;
    mi[n].label = Levels[LevelCounter-2].Level_Name; mi[n].id = 1000; mi[n].flags = 0; n++;

    r = MMenu_Run(MyScreen, MyScreen->MouseX, MyScreen->MouseY, mi, n, NULL, NULL);
    rbm = 0;

    if(r == 1002)
    {
        EditMode = !EditMode; EditPending = TRUE; EditStamp = Edit_Tenths();
        if(MainWindow) ActivateWindow(MainWindow);
    }
    else if(r == 1001)
        BiB_Exit = TRUE;
    else if(r == 1000)
        Settings();
    else if(r > 0 && (r - 1) != CurrentLevel)
    {
        CurrentLevel = r - 1;
        Show_Selected_Level();
    }
}

static void OpenMenuWindow(void)
{
    LONG x;

    if((MenuWindow = OpenWindowTags(NULL,
                            WA_Left, MyScreen->MouseX,
                            WA_Top, MyScreen->MouseY,
                            WA_InnerWidth, Length + 1,
                            WA_InnerHeight, LevelCounter * 16,
                            WA_AutoAdjust, TRUE,
                            WA_ReportMouse, TRUE,
                            WA_Borderless, TRUE,
                            WA_IDCMP,IDCMP_MOUSEBUTTONS|
                            IDCMP_MOUSEMOVE|
                            IDCMP_INACTIVEWINDOW,
                            WA_Flags,WFLG_ACTIVATE|
                            WFLG_RMBTRAP|
                            WFLG_SMART_REFRESH,
                            TAG_END)))
    {
        MenuMask = 1 << MenuWindow->UserPort->mp_SigBit;

        SetAPen(MenuWindow->RPort, 1);
        Move(MenuWindow->RPort, Length, 0);
        Draw(MenuWindow->RPort, Length, LevelCounter * 16);
        Draw(MenuWindow->RPort, 0, LevelCounter * 16);
        SetAPen(MenuWindow->RPort, 2);
        Draw(MenuWindow->RPort, 0, 0);
        Draw(MenuWindow->RPort, Length, 0);

        // draw bar
        SetAPen(MenuWindow->RPort, 1);
        Move(MenuWindow->RPort, 0, (LevelCounter - 2) * 16);
        Draw(MenuWindow->RPort, Length - 1, (LevelCounter - 2) * 16);

        SetAPen(MenuWindow->RPort, 2);
        Move(MenuWindow->RPort, 0, ((LevelCounter - 2) * 16) + 1);
        Draw(MenuWindow->RPort, Length - 1, ((LevelCounter - 2) * 16) + 1);

        for(x=0; x<LevelCounter; x++)
        {
            if(x == CurrentLevel)
                Names.FrontPen = 2;
            else
                Names.FrontPen = 1;

            strcpy(BufferList, Levels[x].Level_Name);

            PrintIText(MenuWindow->RPort,
                &Names,
                5,
                (x * 16) + 5);
        }
        MenuWindow_Open = TRUE;
    }
    else
        printf("Can't open menu\n");
}


static void CloseMenuWindow(void)
{
    if (MenuWindow)
        CloseWindow(MenuWindow);
    MenuMask = 0;
    MenuWindow = NULL;

    if(PositionMenuOK == TRUE)
    {
        if(Position == (LevelCounter - 1))
        {
            BiB_Exit = TRUE;
        }
        else if(Position == (LevelCounter - 2))
        {
            Settings();
        }
        else
        {
            CurrentLevel = Position;
            Show_Selected_Level();
        }
    }
}


static void Decode_Menu_IDCMP(struct IntuiMessage *KomIDCMP)
{
    LONG x, kolA, kolB, dluG, x4;

    dluG = Length - 2;

    switch(KomIDCMP->Class)
    {
        case IDCMP_MOUSEMOVE:
            if(MenuWindow->MouseX > 0 &&
                MenuWindow->MouseX < Length &&
                MenuWindow->MouseY >0)
            {
                Position = MenuWindow->MouseY / 16;
            }
            else
            {
                Position = 100;
            }

            if(Position != OldPosition)
            {
                for(x=0; x<LevelCounter; x++)
                {
                    x4 = (x * 16) + 2;

                    if(x == Position)
                    {
                        kolA = 2;
                        kolB = 1;
                    }
                    else
                    {
                        kolA = 0;
                        kolB = 0;
                    }

                    SetAPen(MenuWindow->RPort, kolA);
                    Move(MenuWindow->RPort, dluG, x4);
                    Draw(MenuWindow->RPort, dluG, x4 + 13);
                    Draw(MenuWindow->RPort, 2, x4 + 13);
                    SetAPen(MenuWindow->RPort, kolB);
                    Draw(MenuWindow->RPort, 2, x4);
                    Draw(MenuWindow->RPort, dluG, x4);
                }

                if(Position != CurrentLevel && Position != 100)
                    PositionMenuOK = TRUE;
                else
                    PositionMenuOK = FALSE;

                OldPosition = Position;

            }
            break;

        case IDCMP_MOUSEBUTTONS:
            switch (KomIDCMP->Code)
            {
                case MENUUP:
                    MenuWindow_Open = FALSE;
                    rbm = 0;
                    break;
            }
            break;

        case IDCMP_INACTIVEWINDOW:
            MenuWindow_Open = FALSE;
            break;
    }
}


static void Launch_Program(STRPTR Program)
{
    BPTR oldlock;

    // Get current directory lock
    oldlock = CurrentDir(NULL);

    OpenWorkbenchObject(Program, TAG_DONE);

    // Go back to old directory
    CurrentDir(oldlock);
}


static void Settings(void)
{
    App_Open(APP_LPREFS);      /* the Launcher settings window is part of SanpOSWBmodifier */
}


static void ScreenResetCleanup(void)
{
    LONG x;

    if (MenuWindow_Open)
    {
        MenuWindow_Open = FALSE;
        if (MenuWindow)
            CloseWindow(MenuWindow);
        MenuWindow = NULL;
        MenuMask = 0;
    }

    if (Window_Open == TRUE)
    {
        CloseMainWindow();
    }

    for(x=0; x<SUM_ICON; x++)
    {
        if(Icon[x] != NULL)
        {
            FreeDiskObject(Icon[x]);
            FreeI64(x);
            Icon[x]=NULL;
        }
        Icons[x].Icon_OK          = FALSE;
        Icons[x].Icon_Drawer      = FALSE;
        Icons[x].Icon_Plus        = 0;
        Icons[x].Icon_Height      = 0;
        Icons[x].Icon_Width       = 0;
        Icons[x].Icon_PositionX   = 0;
        Icons[x].Icon_PositionY   = 0;
        Icons[x].IK_Label_Length  = 0;
    }

    if(BMP_Buffer)
    {
        FreeBitMap(BMP_Buffer);
        BMP_Buffer = NULL;
    }
    if(BMP_DoubleBuffer)
    {
        FreeBitMap(BMP_DoubleBuffer);
        BMP_DoubleBuffer = NULL;
    }
    RP_Buffer.BitMap = NULL;
    RP_DoubleBuffer.BitMap = NULL;
    RP_Wallpaper.BitMap = NULL;

    for(x=0; x<3; x++)
    {
        if(picture[x])
            DisposeDTObject(picture[x]);
        picture[x] = NULL;
        bm[x] = NULL;
    }
}


static void ScreenResetRestore(void)
{
    if(ReadPrefs() == FALSE)
    {
        puts("Prefs error\n");
        return;
    }

    LoadBackground();

    if(Static)
    {
        Delay(StartupWait() * 50);
        OpenMainWindow();
        FirstOpening = FALSE;
    }
}


static void HandleScreenNotify(void)
{
    struct ScreenNotifyMessage *msg;

    while((msg = (struct ScreenNotifyMessage *)GetMsg(ScreenNotifyPort)))
    {
        switch(msg->snm_Class)
        {
            case SNOTIFY_BEFORE_CLOSEWB:
                D(bug("[IconBar] screen reset: closing toolbar\n"));
                ScreenResetInProgress = TRUE;
                ScreenResetCleanup();
                break;

            case SNOTIFY_AFTER_OPENWB:
                D(bug("[IconBar] screen reset: reopening toolbar\n"));
                ScreenResetInProgress = FALSE;
                ScreenResetRestore();
                break;

            default:
                break;
        }

        ReplyMsg((struct Message *)msg);
    }
}


static BOOL DrainAndReplyPort(struct MsgPort *port)
{
    struct Message *msg;
    BOOL got = FALSE;

    while ((msg = GetMsg(port)))
    {
        got = TRUE;
        ReplyMsg(msg);
    }
    return got;
}


static BOOL NoIconBouncing(void)
{
    LONG x;

    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
    {
        if(Icons[x].Icon_OK && Icons[x].Icon_Status != 0)
            return FALSE;
    }
    return TRUE;
}


static BOOL MouseOverToolbar(void)
{
    LONG mx = MyScreen->MouseX;
    LONG my = MyScreen->MouseY;

    return (mx >= BeginningWindow &&
            mx < BeginningWindow + WindowWidth &&
            my >= ScreenHeight - WindowHeight &&
            my < ScreenHeight);
}


static void HandleFocus(void)
{
    BOOL over;

    if (ScreenResetInProgress || !Window_Open || MenuWindow_Open)
        return;

    /* Don't steal focus from an application running on another screen. */
    if (IntuitionBase->ActiveScreen != MyScreen)
        return;

    over = MouseOverToolbar();

    /* Debounce: only act when the mouse-over state is stable for two
       consecutive timer ticks, to avoid flapping activation when the
       pointer crosses the toolbar border. */
    if (over == FocusOver)
        FocusStableTicks++;
    else
    {
        FocusOver = over;
        FocusStableTicks = 0;
    }

    if (FocusStableTicks < 2)
        return;

    if (over)
    {
        if (IntuitionBase->ActiveWindow != MainWindow)
        {
            if (PrevActiveWindow == NULL)
                PrevActiveWindow = IntuitionBase->ActiveWindow;
            ActivateWindow(MainWindow);
        }
    }
    else if (PrevActiveWindow != NULL)
    {
        ActivateWindow(PrevActiveWindow);
        PrevActiveWindow = NULL;
    }
}


static BOOL ToolbarAreaBlocked(LONG left, LONG top, LONG right, LONG bottom)
{
    struct Window *w;

    if (!MyScreen)
        return FALSE;

    for (w = MyScreen->FirstWindow; w; w = w->NextWindow)
    {
        if (w == MainWindow)
            continue;
        /* Backdrop/desktop windows are the wallpaper below the toolbar */
        if (w->Flags & WFLG_BACKDROP)
            continue;
        if (w->LeftEdge <= right && w->LeftEdge + w->Width - 1 >= left &&
            w->TopEdge <= bottom && w->TopEdge + w->Height - 1 >= top)
            return TRUE;
    }
    return FALSE;
}


static void ParseAlign(STRPTR str)
{
    if (str)
    {
        if (stricmp(str, "LEFT") == 0)
            Align = 1;
        else if (stricmp(str, "RIGHT") == 0)
            Align = 2;
        else
            Align = 0;
    }
}


static void ComputeWindowPosition(void)
{
    if (Align == 1)                      /* LEFT */
    {
        BeginningWindow = 0;
        EndingWindow = WindowWidth;
    }
    else if (Align == 2)                 /* RIGHT */
    {
        BeginningWindow = ScreenWidth - WindowWidth;
        EndingWindow = ScreenWidth;
    }
    else                                 /* CENTER (default) */
    {
        BeginningWindow = ScreenWidth / 2 - WindowWidth / 2;
        EndingWindow = ScreenWidth / 2 + WindowWidth / 2;
    }
}


static void RefreshBackground(void)
{
    if(ScreenResetInProgress)
        return;

    CloseMainWindow();

    /* Let the layers/Wanderer repaint the revealed wallpaper before we
       recapture it, otherwise we would just grab the old cached pixels. */
    Delay(2);

    if(OpenMainWindow() == FALSE)
    {
        BiB_Exit = TRUE;
    }
}


static void Reload(void)
{
    LONG x;

    if (Window_Open == TRUE)
    {
        CloseMainWindow();
    }

    for(x=0; x<SUM_ICON; x++)
    {
        if(Icon[x] != NULL)
        {
            FreeDiskObject(Icon[x]);
            FreeI64(x);
            Icon[x]=NULL;
        }
        Icons[x].Icon_OK          = FALSE;
        Icons[x].Icon_Drawer      = FALSE;
        Icons[x].Icon_Height      = 0;
        Icons[x].Icon_Width       = 0;
        Icons[x].Icon_PositionX   = 0;
        Icons[x].Icon_PositionY   = 0;
        Icons[x].IK_Label_Length  = 0;
    }

    if(BMP_Buffer)
    {
        FreeBitMap(BMP_Buffer);
        BMP_Buffer = NULL;
    }
    if(BMP_DoubleBuffer)
    {
        FreeBitMap(BMP_DoubleBuffer);
        BMP_DoubleBuffer = NULL;
    }
    if(BMP_Wallpaper)
    {
        FreeBitMap(BMP_Wallpaper);
        BMP_Wallpaper = NULL;
    }
    RP_Buffer.BitMap = NULL;
    RP_DoubleBuffer.BitMap = NULL;
    RP_Wallpaper.BitMap = NULL;

    if(ReadPrefs() == FALSE)
    {
        puts("Prefs error\n");
        return;
    }

    if(Static)
    {
        OpenMainWindow();
        FirstOpening = FALSE;
    }
}


static void IconLabel(void)
{
    LONG x, y, pos_x;

    for(x=Levels[CurrentLevel].Beginning; x<IconCounter; x++)
    {
        LONG labelLen = Icons[x].IK_Label_Length;

        if (Icons[x].Icon_Drawer)
        {
            DrawDrawerLabel(x);
            continue;
        }
        if (B_Labels != TRUE)
            continue;

        if (labelLen > (LONG)(sizeof(IT_Labels) - 1))
            labelLen = (LONG)(sizeof(IT_Labels) - 1);

        for(y=0; y<labelLen; y++)
        {
            IT_Labels[y] = Icons[x].IK_Label[y];
        }

        IT_Labels[y] = '\0';

        pos_x = Icons[x].Icon_PositionX + Icons[x].Icon_Width / 2 - IntuiTextLength(&Labels) / 2;

        Labels.FrontPen = 1;

        PrintIText(&RP_Buffer,
            &Labels,
            CacheRelX + pos_x,
            Window_Max_Y - PadBottom - (LabelFont.ta_YSize + 3));

        Labels.FrontPen = 2;

        PrintIText(&RP_Buffer,
            &Labels,
            CacheRelX + pos_x + 1,
            Window_Max_Y - PadBottom - (LabelFont.ta_YSize + 4));

    }
}


/* ---------------------------------------------------------------- drawers */
/* ---- drawer names: Open Sans Bold at LBL_S %, anti-aliased, with a scrolling name while the pointer is on a drawer whose name does not fit ---- */
static UBYTE   *PillBg[SUM_ICON];                       /* the frosted pill without text (RGB), for the scrolling name */
static LONG     PillW[SUM_ICON], PillTW[SUM_ICON];      /* pill width, scaled text width (0 = name fits, no scrolling) */
static LONG     MqIdx = -1;
static ULONG    MqT0 = 0;

static LONG SclW(const char *s) { return (Wg_TextW(3, s) * LBL_S + 50) / 100; }

/* what is shown under drawer idx: the whole name when it fits the cell, otherwise as many letters as fit + "..." */
static void DrawerShown(LONG idx, char *out, LONG *pw)
{
    LONG maxInner = Icons[idx].Icon_Width + 12, fw;
    strncpy(out, Icons[idx].IK_Label, sizeof(IT_Labels) - 1); out[sizeof(IT_Labels) - 1] = '\0';
    fw = SclW(out);
    if (fw > maxInner)
    {
        size_t n = strlen(out);
        while (n > 1 && SclW(out) + SclW("...") > maxInner) out[--n] = '\0';
        strcat(out, "...");
        fw = maxInner;
    }
    *pw = fw + 12;
}

/* draws s scaled to LBL_S % into the RGB buffer px (W x H); its top-left at (x, top); only columns clipL..clipR-1 are touched */
static void ScText(UBYTE *px, LONG W, LONG H, LONG x, LONG top, const char *s, ULONG rgb, LONG clipL, LONG clipR)
{
    LONG tw = Wg_TextW(3, s), mw = tw + 2, dw, dh, dx, dy;
    UBYTE *m; WgImg mi;
    int cr = (int)((rgb >> 16) & 255), cg = (int)((rgb >> 8) & 255), cb = (int)(rgb & 255);
    if (tw <= 0) return;
    m = (UBYTE *)AllocVec((ULONG)(mw * 26 * 3), MEMF_CLEAR);
    if (!m) return;
    mi.p = m; mi.w = (int)mw; mi.h = 26;
    Wg_Text(&mi, 3, 0, 20, s, 0xFFFFFF, 1.0f, 0);
    dw = (tw * LBL_S + 50) / 100; dh = (26 * LBL_S + 50) / 100;
    for (dy = 0; dy < dh; dy++)
        for (dx = 0; dx < dw; dx++)
        {
            LONG px0 = x + dx, py0 = top + dy, sx0 = dx * 100 / LBL_S, sx1 = (dx + 1) * 100 / LBL_S, sy0 = dy * 100 / LBL_S, sy1 = (dy + 1) * 100 / LBL_S, sx, sy, sum = 0, cnt = 0;
            UBYTE *d; int a, k;
            if (px0 < clipL || px0 >= clipR || px0 < 0 || px0 >= W || py0 < 0 || py0 >= H) continue;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sy1 <= sy0) sy1 = sy0 + 1;
            for (sy = sy0; sy < sy1 && sy < 26; sy++)
                for (sx = sx0; sx < sx1 && sx < mw; sx++) { sum += m[(sy * mw + sx) * 3]; cnt++; }
            if (!cnt) continue;
            a = (int)(sum / cnt);
            if (!a) continue;
            d = px + ((size_t)py0 * W + px0) * 3;
            { int c3[3]; c3[0] = cr; c3[1] = cg; c3[2] = cb; for (k = 0; k < 3; k++) d[k] = (UBYTE)(d[k] + (c3[k] - d[k]) * a / 255); }
        }
    FreeVec(m);
}

static void DrawDrawerLabel(LONG idx)                 /* text only: the frosted pill was baked into the bar by ApplyGlass */
{
    LONG pw, ph = DRAWER_PH(), bx, by;
    UBYTE *px;
    char shown[sizeof(IT_Labels)];

    DrawerShown(idx, shown, &pw);
    bx = CacheRelX + Icons[idx].Icon_PositionX + Icons[idx].Icon_Width / 2 - pw / 2;
    by = CacheRelY + Icons[idx].Icon_PositionY + Icons[idx].Icon_Height + 3;
    px = (UBYTE *)AllocVec((ULONG)(pw * ph * 3), MEMF_ANY);
    if (!px) return;
    /* read the frosted pill that is already in the bar, draw the name on it, put it back */
    ReadPixelArray(px, 0, 0, (UWORD)(pw * 3), &RP_Buffer, bx, by, (UWORD)pw, (UWORD)ph, RECTFMT_RGB);
    FreeVec(PillBg[idx]); PillBg[idx] = NULL; PillW[idx] = pw; PillTW[idx] = 0;
    if (SclW(Icons[idx].IK_Label) + 12 > pw)             /* the name does not fit: remember the empty pill for the scrolling name */
    {
        PillBg[idx] = (UBYTE *)AllocVec((ULONG)(pw * ph * 3), MEMF_ANY);
        if (PillBg[idx]) { CopyMem(px, PillBg[idx], (ULONG)(pw * ph * 3)); PillTW[idx] = SclW(Icons[idx].IK_Label); }
    }
    ScText(px, pw, ph, (shown[0] && PillTW[idx] == 0) ? (pw - SclW(shown)) / 2 : 6, (ph - (26 * LBL_S + 50) / 100) / 2, shown, DrawerCol, 0, pw);
    WritePixelArray(px, 0, 0, (UWORD)(pw * 3), &RP_Buffer, bx, by, (UWORD)pw, (UWORD)ph, RECTFMT_RGB);
    FreeVec(px);
}

/* while the pointer is on a drawer whose name is cut off: the name scrolls round (after a short pause), straight onto the bar */
static void DrawerMarquee(LONG idx, BOOL active)
{
    LONG pw = PillW[idx], ph = DRAWER_PH(), wx, wy, period, off;
    ULONG s2, m2, now;
    UBYTE *px;
    if (!PillBg[idx] || PillTW[idx] <= 0 || !MainWindow) return;
    wx = Icons[idx].Icon_PositionX + Icons[idx].Icon_Width / 2 - pw / 2;
    wy = Icons[idx].Icon_PositionY + Icons[idx].Icon_Height + 3;
    if (!active)
    {   /* pointer left: put the still, cut-off name back */
        if (MqIdx == idx) MqIdx = -1;
        BltBitMapRastPort(BMP_Buffer, CacheRelX + wx, CacheRelY + wy, MainWindow->RPort, wx, wy, pw, ph, 0xC0);
        return;
    }
    CurrentTime(&s2, &m2);
    now = (s2 % 100000UL) * 1000UL + m2 / 1000UL;
    if (MqIdx != idx) { MqIdx = idx; MqT0 = now; }
    period = PillTW[idx] + 28;
    off = (now - MqT0 < 600UL) ? 0 : (LONG)(((now - MqT0 - 600UL) * 45UL / 1000UL) % (ULONG)period);
    px = (UBYTE *)AllocVec((ULONG)(pw * ph * 3), MEMF_ANY);
    if (!px) return;
    CopyMem(PillBg[idx], px, (ULONG)(pw * ph * 3));
    ScText(px, pw, ph, 6 - off, (ph - (26 * LBL_S + 50) / 100) / 2, Icons[idx].IK_Label, DrawerCol, 6, pw - 6);
    if (off > 0) ScText(px, pw, ph, 6 - off + period, (ph - (26 * LBL_S + 50) / 100) / 2, Icons[idx].IK_Label, DrawerCol, 6, pw - 6);
    WritePixelArray(px, 0, 0, (UWORD)(pw * 3), MainWindow->RPort, wx, wy, (UWORD)pw, (UWORD)ph, RECTFMT_RGB);
    FreeVec(px);
}


static void OpenDrawer(LONG idx)
{
    struct DPStyle st;

    st.blur = Glass.blur;   st.tint = Glass.tint;   st.corner = Glass.corner;
    st.tr = TintR;          st.tg = TintG;          st.tb = TintB;
    st.speed = AnimSpeed;

    DrawerPopup_Run(Icons[idx].Icon_Path, Icons[idx].IK_Label,
        BeginningWindow + Icons[idx].Icon_PositionX + Icons[idx].Icon_Width / 2,
        ScreenHeight - WindowHeight + PadTop - 6,
        &st, TF_LabelFont);

    lbm = 0;
    Icons[idx].Icon_Status = 0;
}

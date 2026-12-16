/* SanpOSWBmodifier - shared declarations */
#ifndef WBMOD_H
#define WBMOD_H
#include <exec/types.h>

/* ---- the Launcher (BoingIconBar based dock): started from main() */
struct LInit {                            /* -1 / NULL = "not given, use the default" */
    LONG space, stat, fontsize, corner, blur, tint, shadow, glass, gap, delay;
    BOOL autoremap, names;
    char *align, *sysfont, *labelfont;
};
/* the small programs inside the one executable (each runs as its own process, started with App_Open) */
enum { APP_NET = 1, APP_BT, APP_BATT, APP_CAL, APP_CFG, APP_LPREFS, APP_SIDE, APP_SPREFS, APP_QUICK, APP_QHOT, APP_WIDGETS, APP_WATCH, APP__COUNT };
void App_Open(int which);                 /* start it, or do nothing if it is already open */
void App_StartLauncher(struct LInit *li); /* the dock, as its own process */
void App_Signal(int which, ULONG sigs);  /* signal a running module; starts it first if it is not running */
void App_StopAll(LONG seconds);           /* at quit: ask every module to close and wait */
extern volatile BOOL wb_quit;             /* set by "Quit" in the bar menu */
extern volatile BOOL wb_reload;           /* ask the top bar to rebuild itself */

int  launcher_main(int argc, char **argv);   /* argc == -1: argv is a struct LInit * */
int  topbar_main(void);
int  net_main(void);
int  cfg_main(void);
int  launcherprefs_main(void);
int  quick_main(void);                    /* Quick Search card (Ctrl+Space) */
int  quick_hot_main(void);                /* its hot key broker */
int  sidebar_main(void);                  /* the optional second launcher (right edge) */
int  sideprefs_main(void);                /* its settings */
BOOL Side_GetEnabled(void);
void Side_SetEnabled(BOOL on);            /* on/off: rewrites @ENABLED in ENV:/ENVARC:Iconbar2.prefs */
int  bt_main(void);
int  batt_main(void);
int  cal_main(void);
int  watchdog_main(void);                 /* freeze watchdog */
int  widgets_main(void);                  /* Workbench widgets (clock, calendar, system, disks, weather) */
BOOL Wall_Read(UBYTE *dst, struct Screen *scr, LONG x, LONG y, LONG w, LONG h);   /* bare wallpaper from Wanderer prefs; FALSE = copy the screen instead */
void Wall_Invalidate(void);
LONG Wall_Stamp(void);
void Widgets_Show(void);                  /* open the "Add widgets to the Workbench" card */

/* ---- helpers for the small apps (wbutil.c) */
struct WbTimer { struct MsgPort *port; struct timerequest *req; ULONG mask; };
BOOL  WbTimer_Open(struct WbTimer *t, ULONG secs);   /* periodic tick, mask is the signal to wait for */
BOOL  WbTimer_Fired(struct WbTimer *t, ULONG secs);  /* TRUE if it ticked (and re-arms it) */
void  WbTimer_Close(struct WbTimer *t);
LONG  WbRun(const char *cmd, const char *outfile);   /* run a shell command, its output goes to outfile (in T:) */

/* ---- radios / network state (netctl.c) */
BOOL Net_Running(void);
void Net_Stop(void);
void Net_Start(void);
BOOL BT_StackLoaded(void);
BOOL Air_Get(void);
void Air_Set(BOOL on);                    /* airplane mode: stops network + bluetooth, remembers the state */

/* ---- battery (batt.c) */
struct BattInfo { LONG present, pct, charging, discharging, minutes, rate; };
BOOL Batt_Init(void);                     /* TRUE if a battery interface exists */
BOOL Batt_Read(struct BattInfo *b);       /* FALSE: no battery */

/* ---- top bar / tray (tray.c, topbar.c, popup.c) */
enum { TI_NET = 1, TI_BT, TI_AIR, TI_BAT, TI_CLOCK, TI_INP, TI_SCR, TI_DEPTH };
struct RastPort;
void  Tray_SetLight(int light);                                  /* 1 = white glyphs, 0 = black */
LONG  Tray_Layout(struct RastPort *font, LONG bh, LONG right);   /* returns the left edge of the tray */
void  Tray_Draw(struct RastPort *dst, struct RastPort *src, LONG bh);
int   Tray_Hit(LONG x, LONG y);
BOOL  Tray_BattText(char *out, int n, LONG *x);           /* battery % text and where to draw it */
BOOL  Tray_Poll(BOOL force);              /* TRUE if something changed (redraw) */
extern BOOL cfgNet, cfgBt, cfgAir, cfgBat, cfgDepth;   /* which icons the user wants (topbar cfg) */

enum { QP_NET = 1, QP_BT, QP_CAL };
void  QP_Run(int which, LONG iconX);     /* Wi-Fi / Bluetooth drop-down card; returns when closed (quickpanel.c) */
int   Bar_Light(void);                 /* 1 if the bar currently uses white text */
int   Popup_Run(LONG x, LONG y, int light);   /* right-click menu; returns an item id or 0 */
enum { PM_CFG = 1, PM_LPREFS, PM_SIDE, PM_SPREFS, PM_QUICK, PM_NET, PM_BT, PM_BATT, PM_CAL, PM_AIR, PM_RELOAD, PM_QUIT };
BOOL Confirm_Apps(BOOL restart);   /* before shut down / restart: if apps are open, show the blurred card; FALSE = cancelled */
void Fade_Out(void);   /* fade to black, stay black */
void Fade_In(void);    /* black -> desktop */
/* start-up sequence (boot.c): cover fades black -> wallpaper, then bars, then icons, then widgets */
enum { BOOT_BARS = 1, BOOT_ICONS = 2, BOOT_WIDGETS = 3, BOOT_DONE = 9 };
extern volatile int boot_stage;
extern volatile BOOL boot_top_up, boot_dock_up;
extern volatile BOOL boot_top_rdy, boot_dock_rdy;
void Boot_Sync(BOOL top);   /* bars call this just before opening so both animate in together */
void Boot_Begin(void);
void Theme_Start(void);
void Fx_Start(void);      /* window open/close animation, needs the patched Intuition kernel (winfx.c) */
void Fx_Stop(void);
void Boot_Wait(int stage);   /* block until the sequence reached 'stage' (returns at once when there is no sequence) */
#endif

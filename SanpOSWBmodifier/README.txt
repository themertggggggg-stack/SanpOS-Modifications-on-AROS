SanpOSWBmodifier - TopBar + icon bar + settings + tray in ONE program
=====================================================================
Build (WSL):  ./build.sh        -> SanpOSWBmodifier
Install:      copy to SYS:WBStartup. Remove the old SanpOSTopBar, SanpOSLauncher
              and their prefs programs from WBStartup.
Config files: unchanged (your existing topbar / launcher configs are read).

Right-click the bar for: Bar settings, Icon bar settings, Network, Bluetooth,
Battery, Calendar, Airplane mode, Reload, Quit.
Tray (right of bar, left of SanpOS button): depth gadget, network, bluetooth, airplane, battery %, input, screen.
The depth gadget (two overlapping squares, right next to the SanpOS button) sends the Workbench screen to the back. Switch it off with TRAYDEPTH=0 in the top bar config.
Icons follow the bar text colour. Click the clock for the calendar.

Tooltypes / args: NOTOPBAR NOLAUNCHER CONFIG=<file> plus the old launcher options.
Airplane hooks (optional): SYS:S/SanpOS-AirplaneOn / SanpOS-AirplaneOff.

Limits: untested on real AROS. Battery needs the power HIDD headers (else the
icon shows no battery). Airplane mode stops AROSTCP and sets Bluetooth
non-discoverable/non-connectable; it cannot cut radio power. Wi-Fi scan in the
network app is still disabled.
Shutdown/Restart fade out (0.5s) and start-up fade in (0.1s black hold, 0.5s fade). Disable: create ENV:SanpOS/NoFade.


DRAWERS (new)
-------------
Launcher settings -> "Drawers": Add drawer... picks a folder (or a volume). Apply shows it on the bar.
- Drawers sit after the programs on the first page, with a thin line between the two groups.
- Each drawer shows its icon and the first 7 letters of its name on a small frosted pill (quiet, tinted text).
- Click a drawer: a frosted card (same blur / tint / corners as the bar) slides up out of the bar and lists the
  drawer's contents the same way. Hover shows the full name in the card header. Click an item to open it,
  click elsewhere / press Esc / right-click to close (it slides back down).
- Stored in ENV:Iconbar.prefs as   @DRAWER=Work:Projects;Name   (name optional).
- New files: drawerpop.c / drawerpop.h. build.sh compiles them automatically.


SIDE LAUNCHER (v6) - optional second launcher on the right screen edge
----------------------------------------------------------------------
A free-floating frosted-glass bar, icons stacked top to bottom. Completely separate from the normal launcher:
its own prefs (ENV:Iconbar2.prefs / ENVARC:Iconbar2.prefs) and its own settings window.
- Switch it on/off: right-click the top bar -> "Side launcher: On/Off", or the checkbox in its settings window.
  It is off until you switch it on. The first time it fills itself with the programs found on SYS:.
- Right-click the top bar -> "Side launcher settings...": programs AND drawers (top to bottom, rename, reorder),
  icon size, icon spacing, padding, edge distance, corners, blur, tint + colour, shadow, position (centre/top/bottom),
  auto-hide (slides away to a thin strip until the mouse touches the right edge).
- Click an icon to start the program / open the drawer (busy pointer while it starts). Right-click the bar for its menu.
- It changes live when the prefs file changes; "Reload bar" is not needed. Tooltype NOSIDE keeps it from starting at all.
- New files: sidebar.c, sideprefs.c. glass.c got glass_set_full() (all four corners round).

RESOLUTION CHANGE / SHUTDOWN CHECK (v6.1)
- Top bar and side launcher now follow Workbench screen resets: they close before the screen closes and come back
  about 2 seconds after the new resolution is up.
- Shut down / Restart (SanpOS panel -> Power): if apps other than system ones (the bars, Wanderer, ClickToFront, Opaque,
  SanpOS Settings, SanpOSWBmodifier) have windows open, the screen is blurred and darkened and a card lists them with
  "Cancel shutdown" and "Shut down anyway". Esc / Return = cancel. No apps open: it goes straight ahead.

QUICK SEARCH (v6.2)
- Ctrl+Space (or SanpOS menu in the top bar -> "Quick search") opens a glass card in the middle of the screen with a blue glow.
- Type to find programs, drawers and files that have an icon (SYS:Utilities/System/Tools/Prefs, SYS:, Work:, and everything on
  the launchers), or a sum: "12*7", "(3+4)^2", "100/8" shows the result. Up/Down/Tab choose, Return opens, Esc closes,
  a click outside closes. Busy pointer while it builds its index.
- Other hot key: put it in ENVARC:Quick.hotkey (e.g. "alt space", "ctrl alt q"), one line. Tooltype NOQUICK turns it off.

QUICK SEARCH 2 (Ctrl+Space)
  The card rises in with a soft overshoot and sinks (or swells into the app you launched) when it closes.
  Apps are listed before drawers. Return opens; Up/Down, Tab and the mouse choose.
  Phrases:
    delete X / remove X / trash X       asks first, then deletes (and X.info)
    zip X   unzip X   extract X         needs the zip / unzip tools in C:
    rename X to Y      copy X to <drawer>
    "drawer" or "file" next to the name picks which kind to act on:  zip fuck drawer
    google.com, www.site.org, https://...   opens the page in your browser (OWB or Meridian)
    google something                    searches the web
    shut down / restart                 asks first, then lists open apps
    .png  (or *.png)                    lists every png on Work:, RAM: and SYS:, scroll with Up/Down
    open X / play X / edit X            also finds files that have no icon
  Files open with: Directory Surfer (drawers), Media Player (pictures, audio, video),
  WordCraft, GridCraft, DeckCraft, PdfCraft (documents); "edit picture.png" uses PhotoCraft.
  Programs are found by name in the index. To pin the browser:  Echo "SYS:Programs/OWB/OWB" >ENVARC:Quick.browser


WORKBENCH WIDGETS
=================
SanpOS menu -> "Add widgets to the Workbench" opens a card with switches for: Clock, Calendar, System usage, Disk usage, Weather.
- Text only (Open Sans Bold): black text on a light wallpaper, white text on a dark one (chosen from the wallpaper under each widget).
- Drag a widget with the left button to move it; the place is remembered (ENVARC:SanpOS/Widgets.cfg). Right-click a widget to reopen the card.
- They sit behind your windows, like part of the Workbench. The wallpaper behind them is copied when they start / when you press Done, so press Done again
  after you change the wallpaper or move icons under a widget.
- Weather shows what SanpOS Weather saved (place and C/F come from it) and refreshes itself every 30 minutes over the network.
- CPU % is not shown: SanpOS has no public CPU counter yet. System usage shows memory, free memory and uptime.
- The side launcher no longer has a top/bottom position (see v6 notes).

WALLPAPER FOR THE GLASS
The bars, side launcher, Quick Search, drawer pop-ups and widgets read the bare Workbench wallpaper from Wanderer's own settings
(ENV:SYS/Wanderer/global.prefs: picture tiled or scaled, or a solid colour) instead of copying the screen, so icons and windows
never end up inside the glass. If the wallpaper cannot be read they fall back to copying the screen.

FREEZE WATCHDOG
A task beats every second; a VBlank interrupt handler counts the seconds since the last beat (it still runs when a task holds Forbid()
or spins). After 8 s it notes which task was running; when the system wakes up again it logs the stall to ENVARC:SanpOS/Watchdog.log
and shows a note. If it never wakes up for 30 s, the machine is reset. Settings in ENVARC:SanpOS/Watchdog.cfg:
  ENABLED=off   (turn it off)    REBOOT=off   (log only, never reset)    TIMEOUT=60   (seconds, 15..600)
It cannot help when the CPU is locked with interrupts disabled - nothing can run then.


v25 - ONE PAGE BAR, SIDE LAUNCHER QUICK MENU
--------------------------------------------
- The SanpOS Bar is one single page now.  There are no sections (Tools, Utilities ...), no paging with F2 / F3 or the mouse wheel,
  and the right-click menu of the bar has no page entries.  An older Iconbar.prefs that still has ;page lines keeps working: the page
  lines are ignored and every program stays on the one page, in the same order.  The bar settings window lost "Add page" and
  flattens an old file the next time you press Save.
- Right-click the side launcher: Settings..., SanpOS Bar settings..., Hide when not in use (tick), Small / Medium / Large icons (tick),
  Reload, Turn side launcher off.  Changes show at once.
- When the side launcher is switched on for the first time it fills itself with the power-user set that exists on the system
  (CLine, Variables, SysMon, Directory Surfer, Prefs, Edit, Guru, Clock).


v26 - ADD OR REMOVE PROGRAMS
----------------------------
- Right-click the SanpOS Bar or the side launcher and pick "Add or remove programs".  Every icon gets a small x at its top right.
  Click an x to take that icon off.  A + tile ends the programs: click it, choose a program in the requester, and it is added.
  On the SanpOS Bar a second + tile ends the drawers and adds a drawer (the side launcher has no drawers, so only the programs +).
- Nothing is started while you edit.  The mode ends when you click the Workbench or another window, press Esc, or pick
  "Done adding and removing" in the same menu.  Changes are written to Iconbar.prefs / Iconbar2.prefs (ENV: and ENVARC:) at once.


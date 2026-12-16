/* SanpOS Network Settings - network settings for SanpOS (AROS x86_64).
 * Lists network adapters, one-click setup for VMware / VirtualBox (DHCP),
 * restart of the AROSTCP stack, Wi-Fi hardware detection.
 * Uses only plain MUI + dos.library + files; no wireless API yet. */
#include <exec/types.h>
#include <exec/memory.h>
#include <utility/hooks.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <libraries/mui.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/intuition.h>
#include <proto/muimaster.h>
#include <proto/alib.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define IFNAME   "eth0"
#define MAXTXT   32768

enum { ID_RESCAN = 1, ID_VMW, ID_VBOX, ID_STATUS, ID_STARTNET, ID_STOPNET, ID_WIFIPREFS, ID_CLEARLOG };

static Object *app, *wnd, *cfgstr, *adlist, *loglist, *wifilist, *wifistat;
static Object *bRescan, *bVmw, *bVbox, *bStatus, *bStart, *bStop, *bWifiPrefs, *bClear, *bWifiScan, *bWifiConn;
static char cfgdir[256];
static char devnames[48][64];
static int  ndev;

/* ---------- small helpers ---------- */
static void logline(const char *s)
{
    DoMethod(loglist, MUIM_List_InsertSingle, (IPTR)s, MUIV_List_Insert_Bottom);
    set(loglist, MUIA_List_Active, MUIV_List_Active_Bottom);
}
static void logf1(const char *fmt, const char *a)
{
    char b[400]; snprintf(b, sizeof b, fmt, a); logline(b);
}
static int path_exists(const char *p)
{
    BPTR l = Lock((CONST_STRPTR)p, ACCESS_READ);
    if (!l) return 0;
    UnLock(l); return 1;
}
static int has_dev(const char *name)
{
    int i; for (i = 0; i < ndev; i++) if (!strcasecmp(devnames[i], name)) return 1; return 0;
}
static void run(const char *cmd)
{
    Execute((STRPTR)cmd, 0, 0);
}
static int readfile(const char *path, char *buf, int max)
{
    BPTR f = Open((CONST_STRPTR)path, MODE_OLDFILE); LONG n;
    if (!f) return -1;
    n = Read(f, buf, max - 1); Close(f);
    if (n < 0) n = 0;
    buf[n] = 0; return (int)n;
}
static int writefile(const char *path, const char *buf, int len)
{
    BPTR f = Open((CONST_STRPTR)path, MODE_NEWFILE); LONG n;
    if (!f) return 0;
    n = Write(f, (APTR)buf, len); Close(f);
    return n == len;
}
static void show_file_in_log(const char *path)
{
    static char t[MAXTXT]; char *p, *e; int n = readfile(path, t, sizeof t);
    if (n <= 0) { logline("(no output)"); return; }
    p = t;
    while (*p) {
        e = strchr(p, '\n');
        if (e) *e = 0;
        if (*p) logline(p);
        if (!e) break;
        p = e + 1;
    }
}

/* ---------- config directory ---------- */
static void find_cfgdir(void)
{
    static const char *cand[] = { "SYS:Extras/Networking/AROSTCP/db", "SYS:Network/db", "SYS:Extras/Network/AROSTCP/db",
                                  "SYS:Extras/AROSTCP/db", "SYS:AROSTCP/db", NULL };
    char v[256]; char t[300]; int i;
    cfgdir[0] = 0;
    if (GetVar((CONST_STRPTR)"AROSTCP/Config", (STRPTR)v, sizeof v, 0) > 0) {
        snprintf(t, sizeof t, "%s/interfaces", v);
        if (path_exists(t)) { strncpy(cfgdir, v, sizeof cfgdir - 1); cfgdir[sizeof cfgdir - 1] = 0; return; }
    }
    for (i = 0; cand[i]; i++) {
        snprintf(t, sizeof t, "%s/interfaces", cand[i]);
        if (path_exists(t)) { strncpy(cfgdir, cand[i], sizeof cfgdir - 1); return; }
    }
}

/* ---------- adapters ---------- */
static const char *wifi_words[] = { "prism", "wifi", "wlan", "wireless", "atheros", "ath9", "ath5", "iwl", "rt2x", "rt28", "rt30", "rt73",
                                    "rtl8187", "rtl8188", "rtl8192", "mt76", "brcm", "zd1211", NULL };
static int is_wifi_name(const char *n)
{
    char l[64]; int i; for (i = 0; n[i] && i < 63; i++) l[i] = (char)tolower((unsigned char)n[i]); l[i] = 0;
    for (i = 0; wifi_words[i]; i++) if (strstr(l, wifi_words[i])) return 1;
    return 0;
}
static void scan_adapters(void)
{
    BPTR lock; struct FileInfoBlock *fib; char wf[200]; int nw = 0;
    ndev = 0; wf[0] = 0;
    DoMethod(adlist, MUIM_List_Clear);
    lock = Lock((CONST_STRPTR)"DEVS:Networks", ACCESS_READ);
    if (lock) {
        fib = (struct FileInfoBlock *)AllocDosObject(DOS_FIB, NULL);
        if (fib) {
            if (Examine(lock, fib)) {
                while (ExNext(lock, fib) && ndev < 48) {
                    const char *n = (const char *)fib->fib_FileName; size_t l = strlen(n);
                    if (fib->fib_DirEntryType < 0 && l > 7 && !strcasecmp(n + l - 7, ".device") && l < 60) {
                        char row[120];
                        strcpy(devnames[ndev++], n);
                        snprintf(row, sizeof row, "%s%s", n, is_wifi_name(n) ? "   (Wi-Fi)" : "");
                        DoMethod(adlist, MUIM_List_InsertSingle, (IPTR)row, MUIV_List_Insert_Bottom);
                        if (is_wifi_name(n)) { nw++; if (strlen(wf) + strlen(n) + 3 < sizeof wf) { if (wf[0]) strcat(wf, ", "); strcat(wf, n); } }
                    }
                }
            }
            FreeDosObject(DOS_FIB, fib);
        }
        UnLock(lock);
    }
    if (!ndev) DoMethod(adlist, MUIM_List_InsertSingle, (IPTR)"(no drivers found in DEVS:Networks)", MUIV_List_Insert_Bottom);
    {
        char m[300];
        if (nw) snprintf(m, sizeof m, "Wi-Fi driver found: %s", wf);
        else snprintf(m, sizeof m, "No Wi-Fi driver found in DEVS:Networks");
        set(wifistat, MUIA_Text_Contents, (IPTR)m);
    }
}

/* ---------- interfaces file ---------- */
static int starts_with_if(const char *line)
{
    while (*line == ' ' || *line == '\t') line++;
    if (*line == ';' || *line == '#' || *line == '*') return 0;
    return !strncasecmp(line, IFNAME, strlen(IFNAME)) && (line[strlen(IFNAME)] == ' ' || line[strlen(IFNAME)] == '\t');
}
static int rewrite_interfaces(const char *path, const char *dev, int unit)
{
    static char in[MAXTXT], out[MAXTXT + 400]; char *p, *e; int n, ol = 0; char bak[300];
    n = readfile(path, in, sizeof in);
    if (n < 0) { in[0] = 0; }
    snprintf(bak, sizeof bak, "%s.sanpbak", path);
    if (n > 0 && !path_exists(bak)) writefile(bak, in, n);
    p = in; out[0] = 0;
    while (*p) {
        size_t l; e = strchr(p, '\n'); l = e ? (size_t)(e - p) : strlen(p);
        if (l && p[l - 1] == '\r') l--;
        {
            char line[400]; if (l > 390) l = 390; memcpy(line, p, l); line[l] = 0;
            if (!starts_with_if(line) && ol + (int)l + 2 < (int)sizeof out) { memcpy(out + ol, line, l); ol += (int)l; out[ol++] = '\n'; }
        }
        if (!e) break;
        p = e + 1;
    }
    ol += snprintf(out + ol, 400, "%s DEV=%s UNIT=%d IP=DHCP UP\n", IFNAME, dev, unit);
    return writefile(path, out, ol);
}
static int apply_interface(const char *dev)
{
    char path[320]; int ok;
    if (!cfgdir[0]) { logline("Config folder not found. Type it into the box at the top, then press Rescan."); return 0; }
    snprintf(path, sizeof path, "%s/interfaces", cfgdir);
    ok = rewrite_interfaces(path, dev, 0);
    logf1(ok ? "Wrote %s" : "COULD NOT WRITE %s", path);
    if (ok && !strncasecmp(cfgdir, "ENV:", 4)) {          /* keep it after a reboot too */
        char ap[320], ad[300]; snprintf(ad, sizeof ad, "ENVARC:%s", cfgdir + 4); snprintf(ap, sizeof ap, "%s/interfaces", ad);
        if (path_exists(ap) && rewrite_interfaces(ap, dev, 0)) logf1("Also saved %s", ap);
    }
    return ok;
}

/* ---------- stack control ---------- */
static void basedir(char *out, size_t max)
{
    size_t l; strncpy(out, cfgdir, max - 1); out[max - 1] = 0; l = strlen(out);
    if (l > 3 && !strcasecmp(out + l - 3, "/db")) out[l - 3] = 0;
}
static void stack_stop(void)
{
    run("StopNet >T:snet_out.txt 2>T:snet_out.txt");
    show_file_in_log("T:snet_out.txt");
}
static void stack_start(void)
{
    char b[300], s[700];
    if (!cfgdir[0]) { logline("Config folder not set."); return; }
    basedir(b, sizeof b);
    snprintf(s, sizeof s, "CD \"%s\"\nExecute S/StartNet\n", b);
    writefile("T:snet_start", s, (int)strlen(s));
    run("Execute T:snet_start >T:snet_out.txt 2>T:snet_out.txt");
    show_file_in_log("T:snet_out.txt");
}
static void show_status(void)
{
    logline("--- ifconfig -a ---");
    run("ifconfig -a >T:snet_if.txt 2>T:snet_if.txt");
    show_file_in_log("T:snet_if.txt");
}

/* ---------- VMware / VirtualBox ---------- */
static void connect_vm(int vbox)
{
    const char *pref_vmw[]  = { "e1000.device", "pcnet32.device", NULL };
    const char *pref_vbox[] = { "pcnet32.device", "e1000.device", NULL };
    const char **pref = vbox ? pref_vbox : pref_vmw; const char *pick = NULL; int i;
    logline(vbox ? "=== Connect to VirtualBox ===" : "=== Connect to VMware ===");
    for (i = 0; pref[i]; i++) if (has_dev(pref[i]) || path_exists(pref[i])) { pick = pref[i]; break; }
    if (!pick) { logline("No suitable network driver (e1000.device / pcnet32.device) in DEVS:Networks."); return; }
    logf1("Using driver %s with DHCP", pick);
    if (!apply_interface(pick)) return;
    run("SetEnv SAVE AROSTCP/AutoRun True");
    logline("Network will start automatically at boot.");
    stack_stop(); stack_start();
    show_status();
    if (vbox) logline("VirtualBox: Settings > Network > Adapter 1 = NAT (or Bridged), type = PCnet-FAST III (or Intel PRO/1000).");
    else      logline("VMware: Network adapter = NAT (or Bridged). e1000 or the default AMD adapter both work.");
}

/* ---------- handler ---------- */
static void handle(LONG id)
{
    IPTR s;
    switch (id) {
    case ID_RESCAN:
        get(cfgstr, MUIA_String_Contents, &s);
        if (s && ((char *)s)[0]) { strncpy(cfgdir, (char *)s, sizeof cfgdir - 1); cfgdir[sizeof cfgdir - 1] = 0; }
        else find_cfgdir();
        set(cfgstr, MUIA_String_Contents, (IPTR)cfgdir);
        scan_adapters();
        logf1("Config folder: %s", cfgdir[0] ? cfgdir : "(not found)");
        break;
    case ID_VMW:  get(cfgstr, MUIA_String_Contents, &s); if (s) { strncpy(cfgdir, (char *)s, sizeof cfgdir - 1); } connect_vm(0); break;
    case ID_VBOX: get(cfgstr, MUIA_String_Contents, &s); if (s) { strncpy(cfgdir, (char *)s, sizeof cfgdir - 1); } connect_vm(1); break;
    case ID_STATUS:   show_status(); break;
    case ID_STARTNET: stack_start(); break;
    case ID_STOPNET:  stack_stop(); break;
    case ID_CLEARLOG: DoMethod(loglist, MUIM_List_Clear); break;
    case ID_WIFIPREFS: {
        static const char *c[] = { "SYS:Prefs/WiFi", "SYS:Prefs/Wifi", "SYS:Prefs/Wireless", "SYS:Prefs/WirelessManager", NULL }; int i;
        for (i = 0; c[i]; i++) if (path_exists(c[i])) { char cmd[200]; snprintf(cmd, sizeof cmd, "Run >NIL: \"%s\"", c[i]); run(cmd); logf1("Opened %s", c[i]); return; }
        logline("Could not find the AROS Wi-Fi preferences program in SYS:Prefs.");
        break; }
    }
}

int main(void)
{
    ULONG sigs = 0; LONG id;
    app = ApplicationObject,
        MUIA_Application_Title,       "SanpOS Network Settings",
        MUIA_Application_Version,     "$VER: SanpOS Network Settings 0.1 (26.10.2026)",
        MUIA_Application_Description, "Network settings",
        MUIA_Application_Base,        "SANPOSNETSET",
        SubWindow, wnd = WindowObject,
            MUIA_Window_Title, "SanpOS Network Settings",
            MUIA_Window_ID,    MAKE_ID('S','N','E','T'),
            WindowContents, VGroup,
                Child, HGroup,
                    Child, Label2("Config folder:"),
                    Child, cfgstr = StringObject, StringFrame, MUIA_String_MaxLen, 250, End,
                    Child, bRescan = SimpleButton("Rescan"),
                End,
                Child, HGroup,
                    Child, bVmw  = SimpleButton("Connect to VMware"),
                    Child, bVbox = SimpleButton("Connect to VirtualBox"),
                End,
                Child, HGroup,
                    Child, VGroup, GroupFrameT("Network adapters"),
                        Child, ListviewObject, MUIA_Listview_List, adlist = ListObject, InputListFrame,
                            MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                    End,
                    Child, VGroup, GroupFrameT("Wi-Fi"),
                        Child, wifistat = TextObject, TextFrame, MUIA_Text_Contents, "", End,
                        Child, ListviewObject, MUIA_Listview_List, wifilist = ListObject, InputListFrame,
                            MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                        Child, HGroup,
                            Child, bWifiScan = SimpleButton("Scan"),
                            Child, bWifiConn = SimpleButton("Connect"),
                            Child, bWifiPrefs = SimpleButton("AROS Wi-Fi settings"),
                        End,
                    End,
                End,
                Child, VGroup, GroupFrameT("Log"),
                    Child, ListviewObject, MUIA_Listview_List, loglist = ListObject, ReadListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                    Child, HGroup,
                        Child, bStatus = SimpleButton("Status"),
                        Child, bStart  = SimpleButton("Start network"),
                        Child, bStop   = SimpleButton("Stop network"),
                        Child, bClear  = SimpleButton("Clear log"),
                    End,
                End,
            End,
        End,
    End;
    if (!app) { printf("Could not create the window (muimaster.library?)\n"); return 20; }

    DoMethod(wnd, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, app, 2, MUIM_Application_ReturnID, MUIV_Application_ReturnID_Quit);
    DoMethod(bRescan,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_RESCAN);
    DoMethod(bVmw,       MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_VMW);
    DoMethod(bVbox,      MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_VBOX);
    DoMethod(bStatus,    MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_STATUS);
    DoMethod(bStart,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_STARTNET);
    DoMethod(bStop,      MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_STOPNET);
    DoMethod(bClear,     MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_CLEARLOG);
    DoMethod(bWifiPrefs, MUIM_Notify, MUIA_Pressed, FALSE, app, 2, MUIM_Application_ReturnID, ID_WIFIPREFS);
    set(bWifiScan, MUIA_Disabled, TRUE);                       /* needs the wireless driver API: not wired up yet */
    set(bWifiConn, MUIA_Disabled, TRUE);
    DoMethod(wifilist, MUIM_List_InsertSingle, (IPTR)"(Wi-Fi scanning is not connected yet)", MUIV_List_Insert_Bottom);

    find_cfgdir();
    set(cfgstr, MUIA_String_Contents, (IPTR)cfgdir);
    scan_adapters();
    logf1("Config folder: %s", cfgdir[0] ? cfgdir : "(not found - type it above and press Rescan)");
    set(wnd, MUIA_Window_Open, TRUE);

    while ((id = (LONG)DoMethod(app, MUIM_Application_NewInput, &sigs)) != MUIV_Application_ReturnID_Quit) {
        if (id) handle(id);
        if (sigs) { sigs = Wait(sigs | SIGBREAKF_CTRL_C); if (sigs & SIGBREAKF_CTRL_C) break; }
    }
    set(wnd, MUIA_Window_Open, FALSE);
    MUI_DisposeObject(app);
    return 0;
}

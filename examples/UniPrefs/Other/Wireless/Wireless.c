/* Wireless - the Wi-Fi network: ENVARC:Sys/wireless.prefs (a wpa_supplicant network block). Page and
 * behaviour of WirelessSettings 1.2 (its source, github.com/TuKo1982/WirelessSettings): the file read at
 * start, Save writes it (WPA/WPA2 through C:wpa_passphrase, Open and WEP directly) and beeps, Scan runs
 * C:ListNetworks SHORT >ENV:WiFiNetworks, a chosen network fills the SSID without its band.
 * The editor only saves: Use is ghosted; Reset reads the file again, as its Load button.
 * Not copied (its bugs): long lines overflowing the SSID/password buffers; quotes in the SSID or the
 * password breaking the wpa_passphrase command line; a missing C:wpa_passphrase leaving an empty file;
 * a write failure shown as success. */
#include "kit.h"

#ifndef AP_NO_GUI

#define PREFS_PATH    "ENVARC:Sys/wireless.prefs"
#define NETWORKS_PATH "ENV:WiFiNetworks"
#define MAX_NETWORKS  50
#define MSG_CLICK     "Click SCAN to list networks"
#define MSG_NONE      "No networks found"

static const char *enc_lab[] = { "Open", "WEP", "WPA/WPA2", NULL };
static Object *cyc_net, *btn_scan, *str_ssid, *cyc_enc, *str_pass;
static char *nets[MAX_NETWORKS + 1];
static char net_buf[MAX_NETWORKS][128];
static int nnets;                            /* networks listed (0: only the message) */
static char ld_ssid[33], ld_pass[65];        /* as read from the file or last saved */
static LONG ld_enc;

static int exists(const char *path)
{
    BPTR l = Lock((STRPTR)path, SHARED_LOCK);
    if (l) UnLock(l);
    return l != 0;
}

/* the quoted value after key (bounded copy) */
static void quoted(const char *start, char *out, int len)
{
    const char *end = strchr(start, '"');
    int n = end ? (int)(end - start) : 0;
    if (!end) return;
    if (n > len - 1) n = len - 1;
    memcpy(out, start, n);
    out[n] = 0;
}

/* LoadWirelessPrefs: ssid="..", wep_key0=".." = WEP, #psk=".." = WPA (its passphrase), psk= = WPA */
static void prefs_read(void)
{
    BPTR fh = Open((STRPTR)PREFS_PATH, MODE_OLDFILE);
    char line[256], *s;
    ld_ssid[0] = ld_pass[0] = 0;
    ld_enc = 0;
    if (!fh) return;
    while (FGets(fh, (STRPTR)line, sizeof(line))) {
        if ((s = strstr(line, "ssid=\""))) quoted(s + 6, ld_ssid, sizeof(ld_ssid));
        else if ((s = strstr(line, "wep_key0=\""))) { ld_enc = 1; quoted(s + 10, ld_pass, sizeof(ld_pass)); }
        else if ((s = strstr(line, "#psk=\""))) { ld_enc = 2; quoted(s + 6, ld_pass, sizeof(ld_pass)); }
        else if (strstr(line, "psk=")) ld_enc = 2;
    }
    Close(fh);
}

static void prefs_show(void)
{
    set(str_ssid, MUIA_String_Contents, (ULONG)ld_ssid);
    set(str_pass, MUIA_String_Contents, (ULONG)ld_pass);
    set(cyc_enc, MUIA_Cycle_Active, ld_enc);
    set(str_pass, MUIA_Disabled, ld_enc == 0);
}

static void nets_message(const char *msg)
{
    snprintf(net_buf[0], sizeof(net_buf[0]), "%s", msg);
    nets[0] = net_buf[0];
    nets[1] = NULL;
    nnets = 0;
}

HOOK(enc_func)                               /* Open: no password */
{
    (void)h; (void)o;
    set(str_pass, MUIA_Disabled, args[0] == 0);
    return 0;
}
HOOKDEF(enc_hook, enc_func);

HOOK(scan_func)
{
    BPTR fh;
    char line[256];
    int unsupported = 0;
    (void)h; (void)o; (void)args;
    set(app, MUIA_Application_Sleep, TRUE);
    Execute((STRPTR)"C:ListNetworks SHORT >" NETWORKS_PATH, 0, 0);
    Delay(100);                              /* as the original: 2 s for the command */
    nnets = 0;
    if ((fh = Open((STRPTR)NETWORKS_PATH, MODE_OLDFILE)) != 0) {
        while (nnets < MAX_NETWORKS - 1 && FGets(fh, (STRPTR)line, sizeof(line))) {
            int i;
            for (i = 0; line[i]; i++) if (line[i] == '\n' || line[i] == '\r') { line[i] = 0; break; }
            if (!line[0]) continue;
            if (strstr(line, "does not support wireless network scanning")) { unsupported = 1; break; }
            snprintf(net_buf[nnets], sizeof(net_buf[0]), "%s", line);
            nets[nnets] = net_buf[nnets];
            nnets++;
        }
        Close(fh);
    }
    nets[nnets] = NULL;
    set(app, MUIA_Application_Sleep, FALSE);
    if (unsupported) {
        MUI_Request(app, win, 0, (STRPTR)"Scan Error", (STRPTR)"_OK",
                    (STRPTR)"This device does not support\nwireless network scanning.\n\nPlease enter the SSID manually.");
        nets_message(MSG_CLICK);
        set(cyc_net, MUIA_Cycle_Entries, (ULONG)nets);
        set(cyc_net, MUIA_Disabled, TRUE);   /* stays ghosted */
        return 0;
    }
    if (nnets > 0) {
        nnset(cyc_net, MUIA_Cycle_Entries, (ULONG)nets);
        set(cyc_net, MUIA_Cycle_Active, 0);
    } else {
        nets_message(MSG_NONE);
        nnset(cyc_net, MUIA_Cycle_Entries, (ULONG)nets);
    }
    set(cyc_net, MUIA_Disabled, FALSE);
    return 0;
}
HOOKDEF(scan_hook, scan_func);

HOOK(net_func)                               /* a network chosen: its name without " (5 GHz)" / " (2.4 GHz)" */
{
    LONG i = (LONG)args[0];
    char t[33], *q;
    int l;
    (void)h; (void)o;
    if (i < 0 || i >= nnets) return 0;
    snprintf(t, sizeof(t), "%s", nets[i]);
    if ((q = strstr(t, " (5 GHz)"))) *q = 0;
    if ((q = strstr(t, " (2.4 GHz)"))) *q = 0;
    l = strlen(t);
    while (l > 0 && t[l - 1] == ' ') t[--l] = 0;
    set(str_ssid, MUIA_String_Contents, (ULONG)t);
    return 0;
}
HOOKDEF(net_hook, net_func);

HOOK(about_func)                             /* its About requester */
{
    (void)h; (void)o; (void)args;
    if (MUI_Request(app, win, 0, (STRPTR)"About WirelessSettings", (STRPTR)"_Visit GitHub|_OK",
                    (STRPTR)"\33c\33bWirelessSettings v1.2\33n\nWiFi Configuration Tool for AmigaOS\n\n"
                    "Renaud Schweingruber\nrenaud.schweingruber@protonmail.com\n\n"
                    "https://github.com/TuKo1982/WirelessSettings") == 1)
        Execute((STRPTR)"C:OpenURL https://github.com/TuKo1982/WirelessSettings", 0, 0);
    return 0;
}
HOOKDEF(about_hook, about_func);

static LONG restore_func(register struct Hook *h __asm("a0"), register Object *o __asm("a2"),
                         register ULONG *args __asm("a1"))
{
    (void)h; (void)o; (void)args;
    prefs_read();                            /* its Load: the file again */
    prefs_show();
    return 0;
}
static struct Hook restore_hook = { { NULL, NULL }, (APTR)restore_func, NULL, NULL };

static void gadgets(char **s, char **pw, LONG *enc)
{
    *s = *pw = NULL;
    *enc = 0;
    get(str_ssid, MUIA_String_Contents, s);
    get(str_pass, MUIA_String_Contents, pw);
    get(cyc_enc, MUIA_Cycle_Active, enc);
    if (!*s) *s = "";
    if (!*pw) *pw = "";
}

static int pending(Page *p)
{
    char *s, *pw;
    LONG enc;
    (void)p;
    gadgets(&s, &pw, &enc);
    return strcmp(s, ld_ssid) || enc != ld_enc || (enc && strcmp(pw, ld_pass));
}

/* a shell argument in quotes: " and * escaped with * (AmigaDOS) */
static void dos_quote(char *out, int len, const char *in)
{
    int k = 0;
    for (; *in && k < len - 3; in++) {
        if (*in == '"' || *in == '*') out[k++] = '*';
        out[k++] = *in;
    }
    out[k] = 0;
}

static Object *page(Page *p)
{
    Object *g;
    p->buttons = PB_SAVEONLY;
    p->fileop[4] = &restore_hook;
    p->pending = pending;
    p->menu[0].label = "About..."; p->menu[0].key = NULL; p->menu[0].hook = &about_hook;
    prefs_read();
    nets_message(MSG_CLICK);
    g = VGroup,
        Child, ColGroup(2), GroupFrameT("Available Networks"),
            Child, cyc_net = CycleObject, MUIA_Cycle_Entries, (ULONG)nets, MUIA_Disabled, TRUE, End,
            Child, btn_scan = SimpleButton("_Scan"),
            End,
        Child, ColGroup(2), GroupFrameT("Settings"),
            Child, Label2("SSID :"),
            Child, str_ssid = StringObject, StringFrame, MUIA_String_MaxLen, 32, MUIA_CycleChain, 1, End,
            Child, Label1("Encryption :"),
            Child, cyc_enc = CycleObject, MUIA_Cycle_Entries, (ULONG)enc_lab, MUIA_CycleChain, 1, End,
            Child, Label2("Password :"),
            Child, str_pass = StringObject, StringFrame, MUIA_String_MaxLen, 64, MUIA_String_Secret, TRUE,
                MUIA_CycleChain, 1, End,
            End,
        Child, VSpace(0),
        End;
    if (!g) return NULL;
    set(btn_scan, MUIA_Disabled, !exists("C:ListNetworks"));
    DoMethod(btn_scan, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&scan_hook);
    DoMethod(cyc_net, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&net_hook, MUIV_TriggerValue);
    DoMethod(cyc_enc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&enc_hook, MUIV_TriggerValue);
    return g;
}

static void after(Page *p)
{
    (void)p;
    prefs_show();
}

/* Save: WPA/WPA2 through wpa_passphrase (8 characters at least), Open and WEP written here; a beep */
static const char *write_prefs(Page *p, int archive)
{
    static char err[200];
    char *s, *pw;
    LONG enc;
    (void)archive;
    if (!p->shown) return NULL;
    gadgets(&s, &pw, &enc);
    if (enc == 2) {
        char cmd[300], qs[80], qp[140];
        if (strlen(pw) < 8) {
            MUI_Request(app, win, 0, (STRPTR)"Wrong password", (STRPTR)"_OK",
                        (STRPTR)"The password must contain at least 8 characters.");
            return "";
        }
        if (!exists("C:wpa_passphrase")) return "C:wpa_passphrase is missing: the file was not written.";
        dos_quote(qs, sizeof(qs), s);
        dos_quote(qp, sizeof(qp), pw);
        snprintf(cmd, sizeof(cmd), "C:wpa_passphrase \"%s\" \"%s\" >" PREFS_PATH, qs, qp);
        Execute((STRPTR)cmd, 0, 0);
    } else {
        BPTR fh = Open((STRPTR)PREFS_PATH, MODE_NEWFILE);
        LONG ok;
        if (!fh) {
            char f[100];
            Fault(IoErr(), NULL, (STRPTR)f, sizeof(f));
            snprintf(err, sizeof(err), "Cannot write %s\n%s", PREFS_PATH, f);
            return err;
        }
        ok = FPrintf(fh, (STRPTR)"network={\n\tssid=\"%s\"\n\tscan_ssid=0\n\tkey_mgmt=NONE\n", (ULONG)s) >= 0;
        if (enc == 1) ok = ok && FPrintf(fh, (STRPTR)"\twep_key0=\"%s\"\n\twep_tx_keyidx=0\n", (ULONG)pw) >= 0;
        ok = ok && FPuts(fh, (STRPTR)"}\n") == 0;
        if (!Close(fh) || !ok) {
            snprintf(err, sizeof(err), "Cannot write %s", PREFS_PATH);
            return err;
        }
    }
    prefs_read();                            /* what is in the file now */
    DisplayBeep(NULL);
    return NULL;
}

static void wl_exit(void)
{
    cyc_net = btn_scan = str_ssid = cyc_enc = str_pass = NULL;
}

#endif

static const Module mod = {
    .name = "Wireless", .title = "Wireless", .version = "0.3", .kind = MK_ACTION,
    .editor = "DH0:Prefs/Network/WirelessSettings",
    .categories = AP_CATEGORY_NETWORK,
    .page = PAGE(page), .wintitle = "Wireless Settings", .after = AFTER(after),
    .write = WRITE(write_prefs), .exit = EXIT(wl_exit),
};

AP_INFO("Renaud Schweingruber",
        "WirelessSettings 1.2 (Renaud Schweingruber)",
        "The Wi-Fi network (ENVARC:Sys/wireless.prefs): scans the networks and saves the SSID and password for wpa_supplicant.")
AP_MODULE(mod, Wireless, "0.3 (25.11.2026)")

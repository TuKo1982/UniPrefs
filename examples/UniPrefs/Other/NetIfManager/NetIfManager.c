/* NetIfManager - the network interfaces Roadshow starts: the files of
 * DEVS:NetInterfaces, added from SYS:Storage/NetInterfaces. Page and
 * behaviour of the NetIfManager program (github.com/TuKo1982/NetIfManager): Add copies the file and its
 * icon, Delete removes them, at once, as the program does; Save/Use have nothing left to write (MK_ACTION).
 *
 * The module and the programs NetIfManager and EditInterface are kept in sync (user 17.12.2026): the blocks between
 * the "shared P1/P2/P3" markers are copied as they are into NetIfManager.c (P1, P2, P3) and EditInterface.c (P1, P2)
 * of the programs by tools/sync_apps.py, which also checks them (--check); NIM_VERSION below is the NetIfManager
 * program's version and EIF_VERSION (in P1) the EditInterface program's: change them together.
 *
 * Edit opens EditInterface 1.2 (Renaud Schweingruber, 09.02.2026, its source EditInterface.c) ported into the
 * module (user 30.11.2026): its window (General and Advanced tabs, Save and Cancel), its reader and writer of
 * DEVS:NetInterfaces/<name>, DEVS:Internet/routes and DEVS:Internet/name_resolution, its live DHCP values from
 * ShowNetStatus. Before, Edit ran C:EditInterface (and was ghosted without it). docs/editinterface-spec-2026-11-30.md
 * has its behaviour.
 *
 * Original bugs not copied (spec section 4): 1 Save dropped every line it does not know (other keywords of the
 * interface file, other routes, other name_resolution lines, a 4th nameserver): kept here, after the known ones;
 * 2 lines over 511 characters read in pieces (whole lines here); 3 a failed write (fclose) not detected (checked
 * here).
 */
#include "kit.h"

#define NIM_VERSION "1.5"                /* the NetIfManager program this module is in step with */

/* ==== shared P1 EditInterface core (UniPrefs module, NetIfManager, EditInterface): begin */

/* ---- EditInterface's reader and writer (pure: tested on the PC) ---------------------------------------------- */

#define EIF_VERSION "1.3"                /* the EditInterface program this code is in step with: its About, the header */
#define EIF_VER  "EditInterface " EIF_VERSION   /* the header line written (1.2 wrote 1.2) */
#define EIF_STR  256                     /* MAX_STR */
#define EIF_KEEP 2048                    /* the lines kept of one file */

enum { EIF_STATIC, EIF_DHCP, EIF_AUTO, EIF_FASTAUTO };
enum { EIF_FLT_NONE, EIF_FLT_LOCAL, EIF_FLT_IPANDARP, EIF_FLT_EVERYTHING };

typedef struct {                          /* struct InterfaceConfig and struct NetworkConfig */
    char device[EIF_STR];
    long unit;
    char address[EIF_STR], netmask[EIF_STR];
    int configure, debug;
    long ipreq, wreq;
    int filter, initdelay;
    char gateway[EIF_STR], dns[3][EIF_STR], domain[EIF_STR];
    int live;                             /* g_IsLive */
    char keep_if[EIF_KEEP], keep_rt[EIF_KEEP], keep_ns[EIF_KEEP];   /* bug 1: the lines it does not know */
} EifCfg;

static int eif_ieq(const char *a, const char *b)          /* stricmp() == 0 */
{
    for (; *a && *b; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
    }
    return !*a && !*b;
}

static int eif_ineq(const char *a, const char *b, int n)  /* strnicmp(a, b, n) == 0 */
{
    for (; n > 0; n--, a++, b++) {
        char x = *a, y = *b;
        if (x >= 'A' && x <= 'Z') x = (char)(x + 32);
        if (y >= 'A' && y <= 'Z') y = (char)(y + 32);
        if (x != y) return 0;
        if (!x) return 1;
    }
    return 1;
}

static char *eif_trim(char *s)                            /* TrimString */
{
    char *end;
    while (*s == ' ' || *s == '\t') s++;
    if (!*s) return s;
    end = s + strlen(s) - 1;
    while (end > s && (*end == ' ' || *end == '\t' || *end == '\n' || *end == '\r')) end--;
    end[1] = 0;
    return s;
}

static void eif_cpy(char *d, const char *s)               /* strncpy(d, s, MAX_STR - 1) on a zeroed field */
{
    strncpy(d, s, EIF_STR - 1);
    d[EIF_STR - 1] = 0;
}

static long eif_atol(const char *s)
{
    return strtol(s, NULL, 10);
}

/* the next line of b (whole, bug 2) into line; 0 = none left */
static int eif_line(const u8 *b, u32 len, u32 *pos, char *line, int size)
{
    int k = 0;
    if (*pos >= len) return 0;
    while (*pos < len && b[*pos] != '\n') {
        if (k < size - 1) line[k++] = (char)b[*pos];
        (*pos)++;
    }
    if (*pos < len) (*pos)++;
    line[k] = 0;
    return 1;
}

static void eif_keep(char *keep, const char *line)       /* bug 1: the line kept as it was (trimmed) */
{
    size_t l = strlen(keep), n = strlen(line);
    if (l + n + 2 > EIF_KEEP) return;
    memcpy(keep + l, line, n);
    keep[l + n] = '\n';
    keep[l + n + 1] = 0;
}

/* ParseConfigFile's defaults */
void eif_defaults(EifCfg *c)
{
    memset(c, 0, sizeof *c);
    c->ipreq = c->wreq = 32;
}

/* ParseConfigFile: the interface file */
void eif_parse_if(EifCfg *c, const u8 *b, u32 len)
{
    char line[512], *key, *value, *eq;
    u32 pos = 0;
    while (eif_line(b, len, &pos, line, sizeof line)) {
        key = eif_trim(line);
        if (!*key) continue;
        if (*key == '#') {                                /* only #address= and #netmask= */
            char *ck = eif_trim(key + 1), *ceq = strchr(ck, '=');
            if (ceq) {
                *ceq = 0;
                ck = eif_trim(ck);
                if (eif_ieq(ck, "address") && !c->address[0]) eif_cpy(c->address, eif_trim(ceq + 1));
                else if (eif_ieq(ck, "netmask") && !c->netmask[0]) eif_cpy(c->netmask, eif_trim(ceq + 1));
            }
            continue;
        }
        if (!(eq = strchr(key, '='))) { eif_keep(c->keep_if, key); continue; }
        {
            char whole[512];
            strcpy(whole, key);
            *eq = 0;
            value = eif_trim(eq + 1);
            key = eif_trim(key);
            if (eif_ieq(key, "device")) eif_cpy(c->device, value);
            else if (eif_ieq(key, "unit")) c->unit = eif_atol(value);
            else if (eif_ieq(key, "address")) eif_cpy(c->address, value);
            else if (eif_ieq(key, "netmask")) eif_cpy(c->netmask, value);
            else if (eif_ieq(key, "configure")) {
                if (eif_ieq(value, "dhcp")) c->configure = EIF_DHCP;
                else if (eif_ieq(value, "auto")) c->configure = EIF_AUTO;
                else if (eif_ieq(value, "fastauto")) c->configure = EIF_FASTAUTO;
            } else if (eif_ieq(key, "debug")) c->debug = eif_ieq(value, "yes");
            else if (eif_ieq(key, "iprequests")) c->ipreq = eif_atol(value);
            else if (eif_ieq(key, "writerequests")) c->wreq = eif_atol(value);
            else if (eif_ieq(key, "filter")) {
                if (eif_ieq(value, "local")) c->filter = EIF_FLT_LOCAL;
                else if (eif_ieq(value, "ipandarp")) c->filter = EIF_FLT_IPANDARP;
                else if (eif_ieq(value, "everything")) c->filter = EIF_FLT_EVERYTHING;
            } else if (eif_ieq(key, "requiresinitdelay")) c->initdelay = eif_ieq(value, "yes");
            else eif_keep(c->keep_if, whole);
        }
    }
}

/* ParseRoutesFile: the first DEFAULT line */
void eif_parse_routes(EifCfg *c, const u8 *b, u32 len)
{
    char line[512], *p;
    u32 pos = 0;
    int got = 0;
    c->gateway[0] = 0;
    c->keep_rt[0] = 0;
    while (eif_line(b, len, &pos, line, sizeof line)) {
        p = eif_trim(line);
        if (!*p || *p == '#') continue;
        if (!got && eif_ineq(p, "DEFAULT", 7) && (p[7] == ' ' || p[7] == '\t')) {
            eif_cpy(c->gateway, eif_trim(p + 7));
            got = 1;                                      /* the original stops here */
        } else eif_keep(c->keep_rt, p);
    }
}

/* ParseNameResFile: three nameserver lines and the domain */
void eif_parse_nameres(EifCfg *c, const u8 *b, u32 len)
{
    char line[512], *p;
    u32 pos = 0;
    int n = 0;
    c->dns[0][0] = c->dns[1][0] = c->dns[2][0] = c->domain[0] = 0;
    c->keep_ns[0] = 0;
    while (eif_line(b, len, &pos, line, sizeof line)) {
        p = eif_trim(line);
        if (!*p || *p == '#') continue;
        if (eif_ineq(p, "nameserver", 10) && (p[10] == ' ' || p[10] == '\t') && n < 3)
            eif_cpy(c->dns[n++], eif_trim(p + 10));
        else if (eif_ineq(p, "domain", 6) && (p[6] == ' ' || p[6] == '\t'))
            eif_cpy(c->domain, eif_trim(p + 6));
        else eif_keep(c->keep_ns, p);
    }
}

typedef struct { char *b; u32 len, max; } EifOut;

static void eo_put(EifOut *o, const char *fmt, ...)
{
    va_list ap;
    int n;
    if (!o->b) return;
    va_start(ap, fmt);
    n = vsnprintf(o->b + o->len, o->max - o->len, fmt, ap);
    va_end(ap);
    if (n < 0 || o->len + (u32)n >= o->max) { free(o->b); o->b = NULL; return; }
    o->len += (u32)n;
}

static u8 *eo_done(EifOut *o, u32 *len)
{
    *len = o->b ? o->len : 0;
    return (u8 *)o->b;
}

static void eo_kept(EifOut *o, const char *keep)
{
    if (keep[0]) eo_put(o, "\n# Other settings\n%s", keep);
}

/* WriteConfigFile; NULL = out of memory */
u8 *eif_build_if(const EifCfg *c, const char *ifname, u32 *len)
{
    EifOut o;
    o.max = 4096 + EIF_KEEP;
    o.len = 0;
    o.b = malloc(o.max);
    eo_put(&o, "# Configuration for interface: %s\n# Edited by " EIF_VER "\n\n", ifname);
    eo_put(&o, "# The device name is mandatory\ndevice=%s\n\n", c->device);
    if (c->unit != 0) eo_put(&o, "unit=%ld\n", c->unit);
    else eo_put(&o, "#unit=0\n");
    eo_put(&o, "\n# IP address configuration\n");
    if (c->address[0]) eo_put(&o, "%saddress=%s\n", c->configure == EIF_DHCP ? "#" : "", c->address);
    else eo_put(&o, "#address=\n");
    if (c->netmask[0]) eo_put(&o, "%snetmask=%s\n", c->configure == EIF_DHCP ? "#" : "", c->netmask);
    else eo_put(&o, "#netmask=\n");
    eo_put(&o, "\n");
    eo_put(&o, "%s\n\n", c->configure == EIF_DHCP ? "configure=dhcp" : c->configure == EIF_AUTO ? "configure=auto"
                         : c->configure == EIF_FASTAUTO ? "configure=fastauto" : "#configure=dhcp");
    eo_put(&o, "%s\n\n", c->debug ? "debug=yes" : "#debug=yes");
    eo_put(&o, "# Network buffer configuration\n");
    if (c->ipreq != 32) eo_put(&o, "iprequests=%ld\n", c->ipreq);
    else eo_put(&o, "#iprequests=32\n");
    if (c->wreq != 32) eo_put(&o, "writerequests=%ld\n", c->wreq);
    else eo_put(&o, "#writerequests=32\n");
    eo_put(&o, "\n# Traffic capture filter\n%s\n\n", c->filter == EIF_FLT_LOCAL ? "filter=local"
                         : c->filter == EIF_FLT_IPANDARP ? "filter=ipandarp"
                         : c->filter == EIF_FLT_EVERYTHING ? "filter=everything" : "#filter=local");
    eo_put(&o, "requiresinitdelay=%s\n", c->initdelay ? "yes" : "no");
    eo_kept(&o, c->keep_if);
    return eo_done(&o, len);
}

/* WriteRoutesFile */
u8 *eif_build_routes(const EifCfg *c, u32 *len)
{
    EifOut o;
    o.max = 1024 + EIF_KEEP;
    o.len = 0;
    o.b = malloc(o.max);
    eo_put(&o, "# Routes configuration\n# Edited by " EIF_VER "\n\n");
    if (c->gateway[0]) eo_put(&o, "DEFAULT %s\n", c->gateway);
    else eo_put(&o, "#DEFAULT localhost\n");
    eo_kept(&o, c->keep_rt);
    return eo_done(&o, len);
}

/* WriteNameResFile */
u8 *eif_build_nameres(const EifCfg *c, u32 *len)
{
    EifOut o;
    int i;
    o.max = 2048 + EIF_KEEP;
    o.len = 0;
    o.b = malloc(o.max);
    eo_put(&o, "# Name resolution configuration\n# Edited by " EIF_VER "\n\n");
    for (i = 0; i < 3; i++)
        if (c->dns[i][0]) eo_put(&o, "nameserver %s\n", c->dns[i]);
        else eo_put(&o, "#nameserver\n");
    eo_put(&o, "\n");
    if (c->domain[0]) eo_put(&o, "domain %s\n", c->domain);
    else eo_put(&o, "#domain\n");
    eo_kept(&o, c->keep_ns);
    return eo_done(&o, len);
}

static int eif_ipv4(const char *s)                        /* IsIPv4Address: digits and three dots */
{
    int dots = 0;
    if (!s || !*s) return 0;
    for (; *s; s++) {
        if (*s == '.') dots++;
        else if (*s < '0' || *s > '9') return 0;
    }
    return dots == 3;
}

/* QueryLiveInterface, phase 1: "ShowNetStatus <ifname>": the first bare address of a "label = value" line, the
 * next one the netmask; 1 = an address found (the interface is up) */
int eif_live_if(EifCfg *c, const u8 *b, u32 len)
{
    char line[512], *eq, *val;
    u32 pos = 0;
    int got = 0;
    while (eif_line(b, len, &pos, line, sizeof line)) {
        if (!(eq = strchr(line, '='))) continue;
        val = eif_trim(eq + 1);
        if (!eif_ipv4(val)) continue;
        if (!got) {
            eif_cpy(c->address, val);
            c->live = got = 1;
        } else {
            eif_cpy(c->netmask, val);
            break;
        }
    }
    return got;
}

/* QueryLiveInterface, phase 2: "ShowNetStatus": after the line that names 'ifname', the first "=" line the gateway,
 * the second the DNS servers, separated by commas */
void eif_live_summary(EifCfg *c, const char *ifname, const u8 *b, u32 len)
{
    char line[512], q[140], *p, *eq;
    u32 pos = 0;
    int after = 0;
    snprintf(q, sizeof q, "'%s'", ifname);
    while (eif_line(b, len, &pos, line, sizeof line)) {
        p = eif_trim(line);
        if (!(eq = strchr(p, '='))) continue;
        if (after == 0) {
            if (strstr(p, q)) after = 1;
        } else if (after == 1) {
            eif_cpy(c->gateway, eif_trim(eq + 1));
            after = 2;
        } else {
            char *dns = eif_trim(eq + 1), *comma;
            int n = 0;
            while (*dns && n < 3) {
                if ((comma = strchr(dns, ',')) != NULL) *comma = 0;
                eif_cpy(c->dns[n++], eif_trim(dns));
                if (!comma) break;
                dns = comma + 1;
            }
            break;
        }
    }
}

/* ==== shared P1 EditInterface core (UniPrefs module, NetIfManager, EditInterface): end */

#ifdef AP_NO_GUI
/* host tests: the files read as EditInterface reads them (defaults, the interface file, routes, name_resolution),
 * then one written as its Save writes it: which 0 the interface file, 1 routes, 2 name_resolution */
u8 *eif_rebuild(const char *ifpath, const char *routes, const char *nameres, const char *ifname, int which, u32 *len)
{
    static EifCfg c;
    u8 *b = NULL;
    u32 l = 0;
    eif_defaults(&c);
    if (!io_load(ifpath, &b, &l)) return NULL;
    eif_parse_if(&c, b, l);
    free(b);
    if (io_load(routes, &b, &l)) { eif_parse_routes(&c, b, l); free(b); }
    if (io_load(nameres, &b, &l)) { eif_parse_nameres(&c, b, l); free(b); }
    return which == 0 ? eif_build_if(&c, ifname, len) : which == 1 ? eif_build_routes(&c, len) : eif_build_nameres(&c, len);
}

/* host tests: QueryLiveInterface on two ShowNetStatus outputs given as text; "address|netmask|gateway|dns1|dns2|dns3"
 * into out, the result of phase 1 returned */
int eif_live_test(const char *sns_if, const char *sns_sum, const char *ifname, char *out, int size)
{
    static EifCfg c;
    int up;
    eif_defaults(&c);
    up = eif_live_if(&c, (const u8 *)sns_if, (u32)strlen(sns_if));
    if (up) eif_live_summary(&c, ifname, (const u8 *)sns_sum, (u32)strlen(sns_sum));
    snprintf(out, (size_t)size, "%s|%s|%s|%s|%s|%s", c.address, c.netmask, c.gateway, c.dns[0], c.dns[1], c.dns[2]);
    return up;
}
#endif

#ifndef AP_NO_GUI
#include <dos/dostags.h>
#include <libraries/gadtools.h>

#define PATH_STORAGE "SYS:Storage/NetInterfaces"
#define PATH_DEVS    "DEVS:NetInterfaces"

/* ==== shared P2 EditInterface window (UniPrefs module, NetIfManager, EditInterface): begin */

/* a command run and waited for, its input and output on NIL:: a failing command (ShowNetStatus on an interface
 * that is not up, Version, Copy) opens no output window when the program was started from Workbench; a ">file" in
 * the command still goes to that file. Its return code, -1 = not started */
static LONG run_quiet(const char *cmd)
{
    BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE), out = Open((STRPTR)"NIL:", MODE_NEWFILE);
    LONG rc = -1;
    if (in && out) rc = SystemTags((STRPTR)cmd, SYS_Input, in, SYS_Output, out, TAG_DONE);
    if (in) Close(in);
    if (out) Close(out);
    return rc;
}

/* ---- EditInterface's window ------------------------------------------------------------------------------- */

#define EIF_ROUTES  "DEVS:Internet/routes"
#define EIF_NAMERES "DEVS:Internet/name_resolution"
#define EIF_TMP     "T:EditInterface_sns.tmp"

static const char *eif_cfg_labels[] = { "Static IP", "DHCP", "Auto (ZeroConf)", "Fast Auto (Wireless)", NULL };
static const char *eif_flt_labels[] = { "Disabled", "Local", "IP and ARP", "Everything", NULL };
static const char *eif_tabs[] = { "General", "Advanced", NULL };

static EifCfg ecfg;
static char e_path[300], e_name[128], e_title[160];
static Object *ew, *e_dev, *e_unit, *e_addr, *e_mask, *e_cfg, *e_gw, *e_dns[3], *e_dom, *e_dbg, *e_ipr, *e_wr,
    *e_flt, *e_init;

/* a file into a config part; 0 = not read */
static int eif_load(const char *path, void (*parse)(EifCfg *, const u8 *, u32))
{
    u8 *b = NULL;
    u32 l = 0;
    if (!io_load(path, &b, &l)) return 0;
    parse(&ecfg, b, l);
    free(b);
    return 1;
}

/* "ShowNetStatus [ifname]" into T: and read back; NULL = it failed */
static u8 *eif_sns(const char *ifname, u32 *len)
{
    char cmd[200];
    u8 *b = NULL;
    snprintf(cmd, sizeof cmd, ifname ? "ShowNetStatus %s >" EIF_TMP : "ShowNetStatus >" EIF_TMP, ifname);
    *len = 0;
    if (run_quiet(cmd) != 0 || !io_load(EIF_TMP, &b, len)) b = NULL;
    DeleteFile((STRPTR)EIF_TMP);
    return b;
}

/* QueryLiveInterface: only with DHCP */
static void eif_live(void)
{
    u8 *b;
    u32 l;
    int up;
    if (ecfg.configure != EIF_DHCP || !(b = eif_sns(e_name, &l))) return;
    up = eif_live_if(&ecfg, b, l);
    free(b);
    if (up && (b = eif_sns(NULL, &l)) != NULL) {
        eif_live_summary(&ecfg, e_name, b, l);
        free(b);
    }
}

/* UpdateNetFieldsState: with DHCP the stack sets them */
static void eif_fields(LONG mode)
{
    int i;
    set(e_addr, MUIA_Disabled, mode == EIF_DHCP);
    set(e_mask, MUIA_Disabled, mode == EIF_DHCP);
    set(e_gw, MUIA_Disabled, mode == EIF_DHCP);
    for (i = 0; i < 3; i++) set(e_dns[i], MUIA_Disabled, mode == EIF_DHCP);
    set(e_dom, MUIA_Disabled, mode == EIF_DHCP);
}

static void sets(Object *o, const char *v) { set(o, MUIA_String_Contents, (ULONG)v); }
static const char *gets_(Object *o) { char *v = NULL; get(o, MUIA_String_Contents, &v); return v ? v : ""; }
static LONG getv(Object *o, ULONG attr) { LONG v = 0; get(o, attr, &v); return v; }

static void eif_to_gui(void)                              /* ConfigToGUI */
{
    char b[32];
    int i;
    sets(e_dev, ecfg.device);
    snprintf(b, sizeof b, "%ld", ecfg.unit); sets(e_unit, b);
    sets(e_addr, ecfg.address);
    sets(e_mask, ecfg.netmask);
    set(e_cfg, MUIA_Cycle_Active, ecfg.configure);
    set(e_dbg, MUIA_Selected, ecfg.debug);
    snprintf(b, sizeof b, "%ld", ecfg.ipreq); sets(e_ipr, b);
    snprintf(b, sizeof b, "%ld", ecfg.wreq); sets(e_wr, b);
    set(e_flt, MUIA_Cycle_Active, ecfg.filter);
    set(e_init, MUIA_Selected, ecfg.initdelay);
    sets(e_gw, ecfg.gateway);
    for (i = 0; i < 3; i++) sets(e_dns[i], ecfg.dns[i]);
    sets(e_dom, ecfg.domain);
    eif_fields(ecfg.configure);
}

static void eif_from_gui(void)                            /* GUIToConfig */
{
    int i;
    eif_cpy(ecfg.device, gets_(e_dev));
    ecfg.unit = eif_atol(gets_(e_unit));
    eif_cpy(ecfg.address, gets_(e_addr));
    eif_cpy(ecfg.netmask, gets_(e_mask));
    ecfg.configure = (int)getv(e_cfg, MUIA_Cycle_Active);
    ecfg.debug = getv(e_dbg, MUIA_Selected) != 0;
    ecfg.ipreq = eif_atol(gets_(e_ipr));
    ecfg.wreq = eif_atol(gets_(e_wr));
    ecfg.filter = (int)getv(e_flt, MUIA_Cycle_Active);
    ecfg.initdelay = getv(e_init, MUIA_Selected) != 0;
    eif_cpy(ecfg.gateway, gets_(e_gw));
    for (i = 0; i < 3; i++) eif_cpy(ecfg.dns[i], gets_(e_dns[i]));
    eif_cpy(ecfg.domain, gets_(e_dom));
}

/* one file written; 1 = done (bug 3: a failed write is seen) */
static int eif_write(const char *path, u8 *b, u32 l)
{
    BPTR f;
    LONG w = -1;
    if (!b) return 0;
    if ((f = Open((STRPTR)path, MODE_NEWFILE)) != 0) {
        w = Write(f, b, (LONG)l);
        if (!Close(f)) w = -1;
    }
    free(b);
    return w == (LONG)l;
}

HOOK(eif_close_func)
{
    (void)h; (void)o; (void)args;
    if (!ew) return 0;
    set(ew, MUIA_Window_Open, FALSE);
    DoMethod(app, OM_REMMEMBER, (ULONG)ew);
    MUI_DisposeObject(ew);
    ew = NULL;
    return 0;
}
HOOKDEF(eif_close_hook, eif_close_func);

HOOK(eif_cancel_func)                    /* Cancel, the close gadget: after the notification, not inside it */
{
    (void)h; (void)o; (void)args;
    DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 2, MUIM_CallHook, (ULONG)&eif_close_hook);
    return 0;
}
HOOKDEF(eif_cancel_hook, eif_cancel_func);

HOOK(eif_mode_func)
{
    (void)h; (void)o;
    eif_fields((LONG)args[0]);
    return 0;
}
HOOKDEF(eif_mode_hook, eif_mode_func);

HOOK(eif_save_func)                      /* the SAVE return id of EditInterface's loop */
{
    u32 l;
    int ok;
    (void)h; (void)o; (void)args;
    eif_from_gui();
    if (!ecfg.device[0]) {
        MUI_Request(app, ew, 0, (STRPTR)"Error", (STRPTR)"*_OK", (STRPTR)"Device name is mandatory!");
        return 0;
    }
    if (ecfg.live && !MUI_Request(app, ew, 0, (STRPTR)"Warning", (STRPTR)"*_Save|_Cancel",
                                  (STRPTR)"The interface is currently active.\nChanges will only take effect after\n"
                                          "restarting the network stack."))
        return 0;
    ok = eif_write(e_path, eif_build_if(&ecfg, e_name, &l), l);
    if (ok && ecfg.configure != EIF_DHCP)                 /* with DHCP the network-wide files stay */
        ok = eif_write(EIF_ROUTES, eif_build_routes(&ecfg, &l), l)
          && eif_write(EIF_NAMERES, eif_build_nameres(&ecfg, &l), l);
    if (ok) MUI_Request(app, ew, 0, (STRPTR)"EditInterface", (STRPTR)"*_OK", (STRPTR)"Configuration saved successfully.");
    else MUI_Request(app, ew, 0, (STRPTR)"Error", (STRPTR)"*_OK", (STRPTR)"Failed to write configuration file!");
    return 0;
}
HOOKDEF(eif_save_hook, eif_save_func);

static Object *eif_str(Object **o, const char *accept, int max, const char *help)
{
    return *o = StringObject, StringFrame, MUIA_String_MaxLen, max, MUIA_CycleChain, 1,
        accept ? MUIA_String_Accept : TAG_IGNORE, (ULONG)accept, MUIA_ShortHelp, (ULONG)help, End;
}

static Object *eif_row(const char *label, Object *o)
{
    return HGroup, Child, Label2(label), Child, o, End;
}

static Object *eif_check(Object **o)
{
    *o = MUI_MakeObject(MUIO_Checkmark, NULL);
    if (*o) set(*o, MUIA_CycleChain, 1);
    return HGroup, Child, *o, Child, HSpace(0), End;
}

#define EIF_IP "0123456789."
#define EIF_NUM "0123456789"

/* EditInterface <path>: its window on that interface file; the interface's name is the file's name */
static void eif_open(const char *path)
{
    Object *save, *cancel;
    const char *name = path, *c;
    if (ew) eif_close_func(&eif_close_hook, NULL, NULL);  /* one at a time: the other one, unsaved, goes */
    for (c = path; *c; c++)
        if (*c == '/' || *c == ':') name = c + 1;
    snprintf(e_name, sizeof e_name, "%s", name);
    snprintf(e_path, sizeof e_path, "%s", path);
    eif_defaults(&ecfg);
    if (!eif_load(e_path, eif_parse_if)) {
        MUI_Request(app, win, 0, (STRPTR)"EditInterface", (STRPTR)"*_OK", (STRPTR)"Cannot read %s", (ULONG)e_path);
        return;
    }
    eif_load(EIF_ROUTES, eif_parse_routes);
    eif_load(EIF_NAMERES, eif_parse_nameres);
    eif_live();
    snprintf(e_title, sizeof e_title, "EditInterface: %s", e_name);
    ew = WindowObject, MUIA_Window_Title, (ULONG)e_title, MUIA_Window_ID, MAKE_ID('E','D','I','F'),
        MUIA_Window_RefWindow, win,
        WindowContents, VGroup,
            Child, RegisterGroup(eif_tabs), MUIA_CycleChain, 1,
                Child, VGroup,
                    Child, VGroup, GroupFrameT("Device"),
                        Child, eif_row("Device:", eif_str(&e_dev, NULL, EIF_STR, "SANA-II device driver name (e.g. v4net.device)")),
                        Child, eif_row("Unit:", eif_str(&e_unit, EIF_NUM, 8, "Device unit number (default: 0)")),
                        End,
                    Child, VGroup, GroupFrameT("IP Configuration"),
                        Child, eif_row("Configure:", e_cfg = CycleObject, MUIA_Cycle_Entries, (ULONG)eif_cfg_labels,
                            MUIA_CycleChain, 1, MUIA_ShortHelp, (ULONG)"IP address assignment method", End),
                        Child, eif_row("Address:", eif_str(&e_addr, EIF_IP, 16, "Static IPv4 address (e.g. 192.168.10.10)")),
                        Child, eif_row("Netmask:", eif_str(&e_mask, EIF_IP, 16, "Subnet mask (e.g. 255.255.255.0)")),
                        End,
                    Child, VGroup, GroupFrameT("Network"),
                        Child, eif_row("Gateway:", eif_str(&e_gw, EIF_IP, 16, "Default gateway IP address")),
                        Child, eif_row("DNS 1:", eif_str(&e_dns[0], EIF_IP, 16, "Primary DNS server")),
                        Child, eif_row("DNS 2:", eif_str(&e_dns[1], EIF_IP, 16, "Secondary DNS server")),
                        Child, eif_row("DNS 3:", eif_str(&e_dns[2], EIF_IP, 16, "Tertiary DNS server")),
                        Child, eif_row("Domain:", eif_str(&e_dom, NULL, EIF_STR, "Default domain name for lookups")),
                        End,
                    End,
                Child, VGroup,
                    Child, VGroup, GroupFrameT("Performance"),
                        Child, eif_row("IP Requests:", eif_str(&e_ipr, EIF_NUM, 8, "Number of inbound buffers (default: 32)")),
                        Child, eif_row("Write Requests:", eif_str(&e_wr, EIF_NUM, 8, "Number of outbound buffers (default: 32)")),
                        End,
                    Child, VGroup, GroupFrameT("Diagnostics"),
                        Child, eif_row("Debug:", eif_check(&e_dbg)),
                        Child, eif_row("Filter:", e_flt = CycleObject, MUIA_Cycle_Entries, (ULONG)eif_flt_labels,
                            MUIA_CycleChain, 1, MUIA_ShortHelp, (ULONG)"Traffic capture filter for monitoring", End),
                        End,
                    Child, VGroup, GroupFrameT("Compatibility"),
                        Child, eif_row("Init Delay:", eif_check(&e_init)),
                        End,
                    Child, VSpace(0),
                    End,
                End,
            Child, HGroup, MUIA_Group_SameSize, TRUE,
                Child, save = SimpleButton("_Save"),
                Child, HSpace(0),
                Child, cancel = SimpleButton("_Cancel"),
                End,
            End,
        End;
    if (!ew) return;
    DoMethod(app, OM_ADDMEMBER, (ULONG)ew);
    eif_to_gui();
    DoMethod(ew, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (ULONG)app, 2, MUIM_CallHook, (ULONG)&eif_cancel_hook);
    DoMethod(cancel, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 2, MUIM_CallHook, (ULONG)&eif_cancel_hook);
    DoMethod(save, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 2, MUIM_CallHook, (ULONG)&eif_save_hook);
    DoMethod(e_cfg, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, (ULONG)app, 3, MUIM_CallHook, (ULONG)&eif_mode_hook,
             MUIV_TriggerValue);
    set(save, MUIA_CycleChain, 1);
    set(cancel, MUIA_CycleChain, 1);
    set(ew, MUIA_Window_Open, TRUE);
}

/* About EditInterface... (its About requester) */
HOOK(eif_about_func)
{
    (void)h; (void)o; (void)args;
    if (!MUI_Request(app, win, 0, (STRPTR)"About EditInterface", (STRPTR)"*_OK|_GitHub",
                     (STRPTR)"EditInterface " EIF_VERSION "\n\nRoadshow network interface editor\n\nAuthor: Renaud Schweingruber\n"
                             "Email: renaud.schweingruber@protonmail.com\nGitHub: https://github.com/TuKo1982/EditInterface"))
        run_quiet("OpenURL https://github.com/TuKo1982/EditInterface");
    return 0;
}
HOOKDEF(eif_about_hook, eif_about_func);

/* ==== shared P2 EditInterface window (UniPrefs module, NetIfManager, EditInterface): end */

/* ==== shared P3 NetIfManager page (UniPrefs module, NetIfManager): begin */

static Object *lst_storage, *lst_devs, *txt_storage, *txt_devs, *btn_delete, *btn_edit;
static char sel_txt[2][300];

/* the device= line of an interface file */
static int device_name(const char *ifname, const char *dir, char *dev, int len)
{
    char path[256], line[256];
    BPTR fh;
    int found = 0;
    snprintf(path, sizeof(path), "%s/%s", dir, ifname);
    if (!(fh = Open((STRPTR)path, MODE_OLDFILE))) return 0;
    while (FGets(fh, (STRPTR)line, sizeof(line))) {
        if (!Strnicmp((STRPTR)line, (STRPTR)"device=", 7)) {
            char *p = line + 7;
            int l = strlen(p);
            while (l > 0 && (p[l - 1] == '\n' || p[l - 1] == '\r' || p[l - 1] == ' ')) p[--l] = 0;
            snprintf(dev, len, "%s", p);
            found = 1;
            break;
        }
    }
    Close(fh);
    return found;
}

/* "ethernet.device 4.372": what Version says of DEVS:Networks/<device> */
static int device_version(const char *dev, char *ver, int len)
{
    static const char tmp[] = "T:netifmgr_ver.tmp";
    char cmd[256], line[256];
    BPTR fh;
    int found = 0;
    snprintf(cmd, sizeof(cmd), "Version DEVS:Networks/%s >%s", dev, tmp);
    run_quiet(cmd);
    if ((fh = Open((STRPTR)tmp, MODE_OLDFILE)) != 0) {
        if (FGets(fh, (STRPTR)line, sizeof(line))) {
            int l = strlen(line);
            while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r' || line[l - 1] == ' ')) line[--l] = 0;
            snprintf(ver, len, "%s", line);
            found = 1;
        }
        Close(fh);
    }
    DeleteFile((STRPTR)tmp);
    return found;
}

static int real_entry(const char *e)
{
    return e && strcmp(e, "(empty)") && strcmp(e, "(directory not found)");
}

static void devs_buttons(void)
{
    char *e = NULL;
    LONG n = 0;
    int has = 0;
    get(lst_devs, MUIA_List_Entries, &n);
    if (n > 0) {
        DoMethod(lst_devs, MUIM_List_GetEntry, 0, (ULONG)&e);
        has = real_entry(e);
    }
    set(btn_delete, MUIA_Disabled, !has);
    set(btn_edit, MUIA_Disabled, !has);
}

static void scan(Object *list, const char *path)
{
    struct FileInfoBlock *fib;
    BPTR lock;
    int count = 0;
    DoMethod(list, MUIM_List_Clear);
    if (!(lock = Lock((STRPTR)path, ACCESS_READ))) {
        DoMethod(list, MUIM_List_InsertSingle, (ULONG)"(directory not found)", MUIV_List_Insert_Bottom);
        return;
    }
    if ((fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(lock, fib))
            while (ExNext(lock, fib)) {
                int l = strlen((char *)fib->fib_FileName);
                if (fib->fib_DirEntryType >= 0) continue;
                if (l > 5 && !Stricmp((STRPTR)fib->fib_FileName + l - 5, (STRPTR)".info")) continue;
                DoMethod(list, MUIM_List_InsertSingle, (ULONG)fib->fib_FileName, MUIV_List_Insert_Sorted);
                count++;
            }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(lock);
    if (!count) DoMethod(list, MUIM_List_InsertSingle, (ULONG)"(empty)", MUIV_List_Insert_Bottom);
}

static void sel_clear(Object *t)
{
    set(t, MUIA_Text_Contents, (ULONG)"\33c(no selection)");
}

HOOK(refresh_func)
{
    (void)h; (void)o; (void)args;
    scan(lst_storage, PATH_STORAGE);
    scan(lst_devs, PATH_DEVS);
    devs_buttons();
    sel_clear(txt_storage);
    sel_clear(txt_devs);
    return 0;
}
HOOKDEF(refresh_hook, refresh_func);

HOOK(sel_func)                           /* 0: the storage list, 1: DEVS: */
{
    int i = (int)args[0];
    Object *l = i ? lst_devs : lst_storage;
    char *e = NULL, dev[128], ver[256];
    (void)h; (void)o;
    DoMethod(l, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&e);
    if (!e) return 0;
    if (device_name(e, i ? PATH_DEVS : PATH_STORAGE, dev, sizeof(dev)))
        snprintf(sel_txt[i], sizeof(sel_txt[i]), "\33c\33b%s", device_version(dev, ver, sizeof(ver)) ? ver : dev);
    else
        snprintf(sel_txt[i], sizeof(sel_txt[i]), "\33c\33b%s", e);
    set(i ? txt_devs : txt_storage, MUIA_Text_Contents, (ULONG)sel_txt[i]);
    return 0;
}
HOOKDEF(sel_hook, sel_func);

HOOK(add_func)                           /* the file and its icon into DEVS:NetInterfaces */
{
    char *e = NULL, cmd[600];
    (void)h; (void)o; (void)args;
    DoMethod(lst_storage, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&e);
    if (!real_entry(e)) return 0;
    snprintf(cmd, sizeof(cmd), "Copy \"%s/%s\" \"%s/%s\" QUIET", PATH_STORAGE, e, PATH_DEVS, e);
    if (run_quiet(cmd) == 0) {
        snprintf(cmd, sizeof(cmd), "Copy \"%s/%s.info\" \"%s/%s.info\" QUIET", PATH_STORAGE, e, PATH_DEVS, e);
        run_quiet(cmd);
    }
    scan(lst_devs, PATH_DEVS);
    devs_buttons();
    sel_clear(txt_devs);
    return 0;
}
HOOKDEF(add_hook, add_func);

HOOK(delete_func)                        /* the file and its icon out of DEVS:NetInterfaces */
{
    char *e = NULL, path[300];
    (void)h; (void)o; (void)args;
    DoMethod(lst_devs, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&e);
    if (!real_entry(e)) return 0;
    snprintf(path, sizeof(path), "%s/%s", PATH_DEVS, e);
    DeleteFile((STRPTR)path);
    snprintf(path, sizeof(path), "%s/%s.info", PATH_DEVS, e);
    DeleteFile((STRPTR)path);
    scan(lst_devs, PATH_DEVS);
    devs_buttons();
    sel_clear(txt_devs);
    return 0;
}
HOOKDEF(delete_hook, delete_func);

HOOK(edit_func)                          /* Edit, a double-click on the right list: EditInterface on that file */
{
    char *e = NULL, path[300];
    (void)h; (void)o; (void)args;
    DoMethod(lst_devs, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&e);
    if (!real_entry(e)) return 0;
    snprintf(path, sizeof path, "%s/%s", PATH_DEVS, e);
    eif_open(path);
    return 0;
}
HOOKDEF(edit_hook, edit_func);

static Object *string_list(void)
{
    return ListviewObject, MUIA_Listview_List, ListObject, InputListFrame,
        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
        MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End;
}

static Object *sel_label(void)
{
    return TextObject, MUIA_Text_Contents, "\33bSelected:", MUIA_Text_SetMin, FALSE, End;
}

/* About... (the NetIfManager program's own window) */
static Object *about_w;
HOOK(about_close_func)
{
    (void)h; (void)o; (void)args;
    if (!about_w) return 0;
    set(about_w, MUIA_Window_Open, FALSE);
    DoMethod(app, OM_REMMEMBER, (ULONG)about_w);
    MUI_DisposeObject(about_w);
    about_w = NULL;
    return 0;
}
HOOKDEF(about_close_hook, about_close_func);

HOOK(about_btn_func)                     /* 0: OK, 1: Visit GitHub */
{
    (void)h; (void)o;
    if (args[0]) run_quiet("C:OpenURL https://github.com/TuKo1982/NetIfManager");
    DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 2, MUIM_CallHook, (ULONG)&about_close_hook);
    return 0;
}
HOOKDEF(about_btn_hook, about_btn_func);

HOOK(about_func)
{
    Object *ok, *gh;
    (void)h; (void)o; (void)args;
    if (about_w) return 0;
    about_w = WindowObject, MUIA_Window_Title, "About NetIfManager", MUIA_Window_ID, MAKE_ID('A','B','O','T'),
        MUIA_Window_RefWindow, win,
        WindowContents, VGroup,
            Child, TextObject, MUIA_Text_Contents,
                "\33c\33bNetIfManager " NIM_VERSION "\33n\nNetwork Interface Manager\n\nRenaud Schweingruber\n"
                "renaud.schweingruber@protonmail.com\n\nhttps://github.com/TuKo1982/NetIfManager",
                MUIA_Text_SetMin, TRUE, End,
            Child, HGroup, MUIA_Group_SameSize, TRUE,
                Child, gh = SimpleButton("_Visit GitHub"),
                Child, ok = SimpleButton("_OK"),
                End,
            End,
        End;
    if (!about_w) return 0;
    DoMethod(app, OM_ADDMEMBER, (ULONG)about_w);
    DoMethod(about_w, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&about_btn_hook, 0);
    DoMethod(ok, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&about_btn_hook, 0);
    DoMethod(gh, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&about_btn_hook, 1);
    set(about_w, MUIA_Window_Open, TRUE);
    return 0;
}
HOOKDEF(about_hook, about_func);

/* ==== shared P3 NetIfManager page (UniPrefs module, NetIfManager): end */

static Object *page(Page *p)
{
    Object *btn_add, *btn_refresh, *lv_s, *lv_d;
    p->buttons = PB_NOWRITE;                 /* it acts at once: Save/Use/Reset ghosted */
    /* its Project menu: About... (?), Refresh (R) */
    p->menu[0].label = "About..."; p->menu[0].key = "?"; p->menu[0].hook = &about_hook;
    p->menu[1].label = (const char *)NM_BARLABEL; p->menu[1].key = NULL; p->menu[1].hook = NULL;
    p->menu[2].label = "Refresh"; p->menu[2].key = "R"; p->menu[2].hook = &refresh_hook;
    p->menu[3].label = (const char *)NM_BARLABEL; p->menu[3].key = NULL; p->menu[3].hook = NULL;
    p->menu[4].label = "About EditInterface..."; p->menu[4].key = NULL; p->menu[4].hook = &eif_about_hook;
    lv_s = string_list();
    lv_d = string_list();
    get(lv_s, MUIA_Listview_List, &lst_storage);
    get(lv_d, MUIA_Listview_List, &lst_devs);
    txt_storage = TextObject, TextFrame, MUIA_Text_Contents, "\33c(no selection)", MUIA_Text_SetMin, FALSE, End;
    txt_devs = TextObject, TextFrame, MUIA_Text_Contents, "\33c(no selection)", MUIA_Text_SetMin, FALSE, End;
    btn_add = SimpleButton("_Add >>");
    btn_delete = SimpleButton("<< _Delete");
    btn_edit = SimpleButton("_Edit");
    btn_refresh = SimpleButton("_Refresh");
    set(btn_edit, MUIA_Disabled, TRUE);
    DoMethod(lst_storage, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&sel_hook, 0);
    DoMethod(lst_devs, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&sel_hook, 1);
    DoMethod(btn_refresh, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&refresh_hook);
    DoMethod(btn_add, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&add_hook);
    DoMethod(btn_delete, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&delete_hook);
    DoMethod(btn_edit, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&edit_hook);
    /* double-click: on the left list Add, on the right list Edit (as the program) */
    DoMethod(lv_s, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&add_hook);
    DoMethod(lv_d, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&edit_hook);
    return VGroup,
        Child, TextObject, MUIA_Text_Contents, "\33b\33cNetwork Interface Manager", MUIA_Text_SetMin, FALSE,
            MUIA_Font, MUIV_Font_Big, End,
        Child, RectangleObject, MUIA_Rectangle_HBar, TRUE, MUIA_FixHeight, 8, End,
        Child, HGroup,
            Child, VGroup, GroupFrameT(PATH_STORAGE),
                Child, lv_s,
                Child, VGroup, Child, sel_label(), Child, txt_storage, End,
                Child, HGroup, Child, btn_refresh, Child, btn_add, End,
                End,
            Child, RectangleObject, MUIA_Rectangle_VBar, TRUE, MUIA_FixWidth, 8, End,
            Child, VGroup, GroupFrameT(PATH_DEVS),
                Child, lv_d,
                Child, VGroup, Child, sel_label(), Child, txt_devs, End,
                Child, HGroup, Child, btn_delete, Child, btn_edit, End,
                End,
            End,
        End;
}

static void after(Page *p)
{
    (void)p;
    refresh_func(&refresh_hook, NULL, NULL);
}

/* Add, Delete and Edit act at once, as in the original: nothing left to write */
static const char *write_none(Page *p, int archive)
{
    (void)p; (void)archive;
    return NULL;
}

#endif

static const Module mod = {
    .name = "NetIfManager", .title = "Interfaces", .version = "0.8", .kind = MK_ACTION,
    .editor = "SYS:Prefs/Network/NetIfManager",
    .categories = AP_CATEGORY_NETWORK,
    .page = PAGE(page), .wintitle = "NetIfManager - Network Interfaces", .after = AFTER(after),
    .write = WRITE(write_none),
};

AP_INFO("Renaud Schweingruber",
        "NetIfManager " NIM_VERSION " and EditInterface " EIF_VERSION " (Renaud Schweingruber)",
        "The network interfaces Roadshow starts: adds and removes the files of DEVS:NetInterfaces, edits them with "
        "EditInterface built in (device, IP, gateway, DNS).")
AP_MODULE(mod, NetIfManager, "0.8 (17.12.2026)")

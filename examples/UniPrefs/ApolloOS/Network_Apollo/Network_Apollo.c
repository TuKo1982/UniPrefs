/* Network_Apollo - the ApolloOS Network preferences (SYS:Prefs/Network, workbench/prefs/network, ApolloOS git
 * 6230dc2a, "Network 1.22 (19.5.2014)"): the AROSTCP set-up (ENV:AROSTCP), the wireless networks
 * (ENV:Sys/Wireless.prefs), mobile broadband (ENV:MobileBroadband.prefs) and the SMB shares (mount files).
 * Spec: docs/network-apollo-spec-2026-11-25.md (every fact with its file:line).
 *
 * No prefs file of its own: the editor writes about fifteen text files and restarts the stack (MK_ACTION). The
 * readers and writers below do what prefsdata.c does, in its order; the page is netpeditor.c's five tabs and its
 * four edit windows.
 *
 * Original bugs not copied (spec section 8): 1 HOSTNAME without a dot or at the end of general.config reads
 * through NULL; 2 the 15th interface, 30th host and 100th network lose the rest of their line; 3 a Wireless.prefs
 * value without its closing quote, or a line before any network=, writes through NULL; 4 the AT commands of
 * MobileBroadband.prefs are added to the defaults (a removed default comes back); 5 more than 10 share files
 * overflow the share table; 6 a smb-handler mount file without Control reads strlen(NULL); 7 a share is active
 * when its name is a substring of ServerAutoMounts; 8 added interfaces and shares after the 10th are named
 * "net:", "SMB:"...; 9 removed or renamed shares keep their mount file and come back; 10 Import, Export, Test,
 * Revert and Reset to Defaults do not work (see the spec); 11 selecting an Automatic interface resets its address
 * and mask; 12 the CLI's USE and SAVE ignore every error.
 */
#include "kit.h"
#include "netap.h"

#ifndef AP_NO_GUI
#include <dos/dostags.h>
#include <dos/exall.h>
#define CATALOG "System/Prefs/Network.catalog"       /* locale.c:12, catalogs/mmakefile.src:9-11 */
#endif

#define PATH_ENV       "ENV:AROSTCP"                 /* prefsdata.h:129-131, 156-165 */
#define PATH_ENVARC    "ENVARC:AROSTCP"
#define PKG_VAR        "SYS/Packages/AROSTCP"
#define WL_ENV         "ENV:Sys"
#define WL_ENVARC      "ENVARC:Sys"
#define MB_ENV         "ENV:"
#define MB_ENVARC      "ENVARC:"
#define SRV_STORAGE    "SYS:Storage/DOSDrivers"
#define SRV_ENV        "ENV:SMB"
#define AUTOMOUNT_VAR  "AROSTCP/ServerAutoMounts"
#define IPCHARS        "0123456789."
#define NAMECHARS      "0123456789abcdefghijklmnopqrstuvwxyz-"
#define DEF_NAME       "net0"
#define DEF_IP         "192.168.0.188"
#define DEF_MASK       "255.255.255.0"
#define DEF_GATE       "192.168.0.1"
#define DEF_DNS        "192.168.0.1"
#define DEF_DEVICE     "DEVS:networks/pcnet32.device"
#define DEF_HOST       "arosbox"
#define DEF_DOMAIN     "arosnet"

static const NaFs *na_fs;
void netap_fs(const NaFs *f) { na_fs = f; }

/* ---- setters (prefsdata.c:1537-2124) ----------------------------------------------------------- */

static void cpy(char *d, const char *s, size_t n)            /* strlcpy */
{
    size_t l = s ? strlen(s) : 0;
    if (l >= n) l = n - 1;
    if (l) memcpy(d, s, l);
    d[l] = 0;
}

static int legal(const char *s, const char *acc)              /* IsLegal (1538-1556) */
{
    if (!s || !*s) return 0;
    for (; *s; s++) if (!strchr(acc, *s)) return 0;
    return 1;
}

static void set_ip(char *d, const char *w, const char *def) { cpy(d, legal(w, IPCHARS) ? w : def, NA_IPLEN); }
static void set_nm(char *d, const char *w, const char *def) { cpy(d, legal(w, NAMECHARS) ? w : def, NA_NAMELEN); }
static void set_dev(char *d, const char *w) { cpy(d, w && *w ? w : DEF_DEVICE, NA_NAMELEN); }   /* 1686-1693 */

void netap_set_if(NaIf *f, const char *name, int dhcp, const char *ip, const char *mask, const char *dev, long unit,
                  int up)
{
    set_nm(f->name, name, DEF_NAME);
    f->dhcp = dhcp;
    set_ip(f->ip, ip, DEF_IP);
    set_ip(f->mask, mask, DEF_MASK);
    set_dev(f->device, dev);
    f->unit = unit;
    f->up = up;
}

void netap_set_globals(NaPrefs *p, const char *gate, const char *dns0, const char *dns1, const char *host,
                       const char *domain)
{
    set_ip(p->gate, gate, DEF_GATE);
    set_ip(p->dns[0], dns0, DEF_DNS);
    set_ip(p->dns[1], dns1, DEF_DNS);
    set_nm(p->host, host, DEF_HOST);
    set_nm(p->domain, domain, DEF_DOMAIN);
}

static void set_at(NaPrefs *p, long i, const char *w)       /* SetMobile_atcommand (2037-2041) */
{
    if (strlen(w) < NA_NAMELEN && i >= 0 && i < NA_MAXAT) strcpy(p->mat[i], w);
}

static void set_mstr(char *d, const char *w) { if (strlen(w) < NA_NAMELEN) strcpy(d, w); }   /* 2043-2059 */

void netap_defaults(NaPrefs *p)
{
    int i;
    memset(p, 0, sizeof *p);
    for (i = 0; i < NA_MAXIF; i++) netap_set_if(&p->ifs[i], DEF_NAME, 1, DEF_IP, DEF_MASK, DEF_DEVICE, 0, 0);
    netap_set_globals(p, DEF_GATE, DEF_DNS, DEF_DNS, DEF_HOST, DEF_DOMAIN);   /* 195-217 */
    set_at(p, 0, "AT+CGDCONT=1,\"IP\",\"insert.your.apn.here\"");                /* 231-246 */
    set_at(p, 1, "ATDT*99***1#");
    p->mtimeout = 10;
    set_mstr(p->mdev, "usbmodem.device");
}

/* ---- the tokenizer (prefsdata.c:125-193): fgets lines of 8192, strtok ---------------------------- */

typedef struct {
    u8 *buf; u32 len, pos;
    char line[8192];
    char *save, *token;
    int newline, fend, eof;
} Tok;

static char *tk_strtok(char *s, const char *delim, char **save)
{
    char *e;
    if (!s) s = *save;
    if (!s) return NULL;
    s += strspn(s, delim);
    if (!*s) { *save = s; return NULL; }
    e = s + strcspn(s, delim);
    if (*e) *e++ = 0;
    *save = e;
    return s;
}

static Tok tok;                          /* one file at a time, its 8 KB line off the stack */

static void tk_open(Tok *t, const char *path)                 /* OpenTokenFile (140-153) */
{
    memset(t, 0, sizeof *t);
    t->newline = 1;
    if (!io_load(path, &t->buf, &t->len)) { t->buf = NULL; t->fend = 1; }
}

static void tk_close(Tok *t) { free(t->buf); t->buf = NULL; t->fend = 1; t->token = NULL; }

static void tk_next(Tok *t, const char *delim)                /* GetNextToken (166-193) */
{
    t->newline = 0;
    if (t->token) {
        t->token = tk_strtok(NULL, delim, &t->save);
        if (!t->token) tk_next(t, delim);
        return;
    }
    t->newline = 1;
    if (t->eof) { t->fend = 1; return; }
    {                                                         /* fgets(line, 8192): feof after a short read */
        u32 n = 0;
        t->line[0] = 0;
        if (t->pos >= t->len) t->eof = 1;
        while (t->pos < t->len && n < sizeof t->line - 1) {
            char c = (char)t->buf[t->pos++];
            t->line[n++] = c;
            if (c == '\n') break;
        }
        t->line[n] = 0;
        if (n && t->line[n - 1] != '\n' && t->pos >= t->len) t->eof = 1;
        t->token = tk_strtok(t->line, delim, &t->save);
    }
}

/* ---- AmigaDOS paths and ReadArgs ------------------------------------------------------------------ */

static void addpart(char *d, int len, const char *part)      /* AddPart, as CombinePath uses it (333-352) */
{
    int l = (int)strlen(d);
    if (strchr(part, ':') || !l) { snprintf(d, len, "%s", part); return; }
    if (d[l - 1] != ':' && d[l - 1] != '/' && l < len - 1) { d[l++] = '/'; d[l] = 0; }
    snprintf(d + l, len - l, "%s", part);
}

static void path2(char *d, int len, const char *a, const char *b) { d[0] = 0; addpart(d, len, a); addpart(d, len, b); }
static void path3(char *d, int len, const char *a, const char *b, const char *c) { path2(d, len, a, b); addpart(d, len, c); }

/* ReadItem (rom/dos/readitem.c): 0 nothing, 1 '=', 2 unquoted, 3 quoted, -1 error */
static int ra_item(const char *b, long len, long *pos, char *out, int max)
{
    long i = *pos;
    int n = 0, c;
    while (i < len && (b[i] == ' ' || b[i] == '\t')) i++;
    if (i >= len || !b[i] || b[i] == '\n' || b[i] == ';') { *pos = i; out[0] = 0; return 0; }
    if (b[i] == '=') { *pos = i + 1; out[0] = 0; return 1; }
    if (b[i] == '"') {
        for (i++; ; ) {
            if (i >= len || !b[i] || b[i] == '\n') { *pos = i; out[0] = 0; return -1; }
            c = (unsigned char)b[i++];
            if (c == '*') {
                if (i >= len || !b[i] || b[i] == '\n') { *pos = i; out[0] = 0; return -1; }
                c = (unsigned char)b[i++];
                if (c == 'n' || c == 'N') c = '\n';
                else if (c == 'e' || c == 'E') c = 0x1b;
            } else if (c == '"') { out[n] = 0; *pos = i; return 3; }
            if (n < max - 1) out[n++] = (char)c;
        }
    }
    while (i < len && b[i] && b[i] != ' ' && b[i] != '\t' && b[i] != '\n' && b[i] != '=') {
        if (n < max - 1) out[n++] = b[i];
        i++;
    }
    out[n] = 0;
    if (i < len && (b[i] == ' ' || b[i] == '\t' || b[i] == '=')) i++;   /* the separator is not unread */
    *pos = i;
    return 2;
}

static int ieqn(const char *a, const char *b, int n)        /* Strnicmp == 0 */
{
    for (; n > 0; n--, a++, b++) {
        int x = *a >= 'A' && *a <= 'Z' ? *a + 32 : *a, y = *b >= 'A' && *b <= 'Z' ? *b + 32 : *b;
        if (x != y) return 0;
        if (!x) return 1;
    }
    return 1;
}

/* FindArg on a template: the index of the item one of whose names is `key' */
static int ra_find(const char *const *tmpl, int n, const char *key)
{
    int i;
    for (i = 0; i < n; i++) {
        const char *s = tmpl[i];
        while (*s && *s != '/') {
            int l = (int)strcspn(s, "=/");
            if ((int)strlen(key) == l && ieqn(s, key, l)) return i;
            s += l;
            if (*s == '=') s++;
        }
    }
    return -1;
}

#define RA_MAX 30
#define RA_LEN 300
/* ReadArgs (rom/dos/readargs.c:513-790) for templates of /K, /S, /N and one positional /A: 0 = error */
static int ra_args(const char *const *tmpl, int n, const char *b, long len, char vals[][RA_LEN], int *set)
{
    long pos = 0;
    char item[RA_LEN];
    int i, it, pa = -1;
    for (i = 0; i < n; i++) {
        set[i] = 0;
        vals[i][0] = 0;
        if (!strstr(tmpl[i], "/K") && !strstr(tmpl[i], "/S") && pa < 0) pa = i;   /* the positional item */
    }
    for (;;) {
        int k;
        it = ra_item(b, len, &pos, item, sizeof item);
        if (it == 0) break;
        if (it == 1 || it < 0) return 0;                       /* ERROR_BAD_TEMPLATE, ERROR_LINE_TOO_LONG */
        k = it == 2 ? ra_find(tmpl, n, item) : -1;
        if (k >= 0 && !set[k]) {
            set[k] = 1;
            if (strstr(tmpl[k], "/S")) { strcpy(vals[k], "1"); }
            else {
                it = ra_item(b, len, &pos, item, sizeof item);
                if (it == 1) it = ra_item(b, len, &pos, item, sizeof item);
                if (it != 2 && it != 3) return 0;              /* ERROR_KEY_NEEDS_ARG */
                cpy(vals[k], item, RA_LEN);
            }
        } else if (pa >= 0 && !set[pa]) {
            set[pa] = 1;
            cpy(vals[pa], item, RA_LEN);
        } else return 0;                                       /* ERROR_TOO_MANY_ARGS */
        if (pos >= len) break;
    }
    for (i = 0; i < n; i++) {
        if (strstr(tmpl[i], "/A") && !set[i]) return 0;      /* ERROR_REQUIRED_ARG_MISSING */
        if (set[i] && strstr(tmpl[i], "/N")) {                 /* ERROR_BAD_NUMBER */
            const char *s = vals[i];
            if (*s == '-' || *s == '+') s++;
            if (!*s || strspn(s, "0123456789") != strlen(s)) return 0;
        }
    }
    return 1;
}

/* the templates of prefsdata.c:51-80, 104-121 */
static const char *const mount_tmpl[] = { "HANDLER/K", "EHANDLER/K", "FILESYSTEM/K", "DEVICE/K", "UNIT/K", "FLAGS/K",
    "SECTORSIZE=BLOCKSIZE/K", "SURFACES/K", "SECTORSPERTRACK=BLOCKSPERTRACK/K", "SECTORSPERBLOCK/K", "RESERVED/K",
    "PREALLOC/K", "INTERLEAVE/K", "LOWCYL/K", "HIGHCYL/K", "BUFFERS/K", "BUFMEMTYPE/K", "MAXTRANSFER/K", "MASK/K",
    "BOOTPRI/K", "DOSTYPE/K", "BAUD/K", "CONTROL/K", "STACKSIZE/K", "PRIORITY/K", "GLOBVEC/K", "STARTUP/K",
    "MOUNT=ACTIVATE/K", "FORCELOAD/K" };
static const char *const ctrl_tmpl[] = { "DOMAIN=WORKGROUP/K", "USER=USERNAME/K", "PASSWORD/K", "CHANGECASE/S",
    "CASE=CASESENSITIVE/S", "OMITHIDDEN/S", "QUIET/S", "CLIENT=CLIENTNAME/K", "SERVER=SERVERNAME/K",
    "DEVICE=DEVICENAME/K", "VOLUME=VOLUMENAME/K", "CACHE=CACHESIZE/N/K", "DEBUGLEVEL=DEBUG/N/K",
    "TZ=TIMEZONEOFFSET/N/K", "DST=DSTOFFSET/N/K", "TRANSLATE=TRANSLATIONFILE/K", "SERVICE/A" };

static char ra_vals[RA_MAX][RA_LEN];
static int ra_set[RA_MAX];

/* ReadServer (1412-1511): the whole file, its newlines as spaces, plus the NUL of the buffer; EHANDLER smb-handler;
 * CONTROL parsed again; SERVICE "//host/share": FilePart is the share, what is between the first two characters
 * and it the host */
int netap_server(NaSrv *s, const u8 *file, long size)
{
    char *b, ctrl[RA_LEN], *svc, *fp, *q;
    long i;
    if (size <= 0 || !(b = calloc(1, (size_t)size + 100))) return 0;   /* FRead of 0 bytes fails */
    memcpy(b, file, (size_t)size);
    for (i = 0; i < size; i++) if (b[i] == '\n') b[i] = ' ';
    if (!ra_args(mount_tmpl, (int)SIZEOF(mount_tmpl), b, size + 1, ra_vals, ra_set)
        || !ra_set[1] || str_ieq(ra_vals[1], "smb-handler") == 0 || !ra_set[22]) {   /* bug 6 */
        free(b);
        return 0;
    }
    free(b);
    cpy(ctrl, ra_vals[22], sizeof ctrl);
    if (!ra_args(ctrl_tmpl, (int)SIZEOF(ctrl_tmpl), ctrl, (long)strlen(ctrl), ra_vals, ra_set)) return 0;
    svc = ra_vals[16];
    for (fp = svc, q = svc; *q; q++) if (*q == '/' || *q == ':') fp = q + 1;    /* FilePart */
    cpy(s->service, fp, NA_SMBLEN);
    if (fp > svc) fp[-1] = 0;
    cpy(s->host, strlen(svc) >= 2 ? svc + 2 : "", NA_NAMELEN);
    cpy(s->user, ra_set[1] ? ra_vals[1] : "", NA_SMBLEN);
    cpy(s->group, ra_set[0] ? ra_vals[0] : "", NA_SMBLEN);
    cpy(s->pass, ra_set[2] ? ra_vals[2] : "", NA_SMBLEN);
    s->active = 0;
    return 1;
}

/* ---- the readers (prefsdata.c:986-1408) -------------------------------------------------------- */

static void read_network(NaPrefs *p, const char *dir)
{
    char fn[300];
    Tok *t = &tok;
    int comment = 0, n, dnsc = 0;
    NaIf *f = NULL;
    NaHost *h = NULL;
    p->dhcp = 0;
    path3(fn, sizeof fn, dir, "db", "general.config");          /* 1001-1021 */
    tk_open(t, fn);
    while (!t->fend) {
        if (t->newline && t->token && !strcmp(t->token, "HOSTNAME")) {
            char *dot;
            tk_next(t, "=\n");
            if (t->token) {                                     /* bug 1: at the end of the file, nothing */
                if ((dot = strchr(t->token, '.')) != NULL) {
                    set_nm(p->domain, dot + 1, DEF_DOMAIN);
                    *dot = 0;
                } else set_nm(p->domain, NULL, DEF_DOMAIN);    /* bug 1: what the NULL read gives */
                set_nm(p->host, t->token, DEF_HOST);
            }
        }
        tk_next(t, "=\n");
    }
    tk_close(t);

    path3(fn, sizeof fn, dir, "db", "interfaces");              /* 1023-1083 */
    tk_open(t, fn);
    p->nif = n = 0;
    while (!t->fend) {
        tk_next(t, " \n");
        if (!t->token) continue;
        if (t->newline) comment = 0;
        if (t->token[0] == '#') comment = 1;
        if (comment) continue;
        if (t->newline) {
            if (n >= NA_MAXIF) break;                          /* bug 2: the 15th line read whole */
            f = &p->ifs[n++];
            set_nm(f->name, t->token, DEF_NAME);
            p->nif = n;
        } else if (!f) continue;
        else if (!strncmp(t->token, "DEV=", 4)) set_dev(f->device, t->token + 4);
        else if (!strncmp(t->token, "UNIT=", 5)) f->unit = atol(t->token + 5);
        else if (!strncmp(t->token, "IP=", 3)) {
            if (!strncmp(t->token + 3, "DHCP", 4) || strstr(f->device, "ppp.device")) {
                f->dhcp = 1;
                set_ip(f->ip, DEF_IP, DEF_IP);
            } else {
                set_ip(f->ip, t->token + 3, DEF_IP);
                f->dhcp = 0;
            }
        } else if (!strncmp(t->token, "NETMASK=", 8)) set_ip(f->mask, t->token + 8, DEF_MASK);
        else if (!strncmp(t->token, "UP", 2)) f->up = 1;
    }
    tk_close(t);

    path3(fn, sizeof fn, dir, "db", "netdb-myhost");            /* 1085-1108 */
    tk_open(t, fn);
    while (!t->fend) {
        tk_next(t, " \n");
        if (t->token && !strncmp(t->token, "NAMESERVER", 10)) {
            tk_next(t, " \n");
            set_ip(p->dns[dnsc], t->token, DEF_DNS);
            if (++dnsc > 1) dnsc = 1;
        }
    }
    if (dnsc == 0) p->dhcp = 1;                                /* no name server: DHCP */
    tk_close(t);

    path3(fn, sizeof fn, dir, "db", "static-routes");           /* 1110-1128 */
    tk_open(t, fn);
    while (!t->fend) {
        tk_next(t, " \n");
        if (t->token && !strncmp(t->token, "DEFAULT", 7)) {
            tk_next(t, " \n");
            if (t->token && !strncmp(t->token, "GATEWAY", 7)) {
                tk_next(t, " \n");
                set_ip(p->gate, t->token, DEF_GATE);
            }
        }
    }
    tk_close(t);

    path2(fn, sizeof fn, dir, "Autorun");                       /* 1130-1149 */
    tk_open(t, fn);
    while (!t->fend) {
        tk_next(t, " \n");
        if (t->token) { p->autostart = !strncmp(t->token, "True", 4); break; }
    }
    tk_close(t);

    path3(fn, sizeof fn, dir, "db", "hosts");                   /* 1151-1181 */
    tk_open(t, fn);
    p->nhost = n = 0;
    while (!t->fend) {
        tk_next(t, " \n");
        if (!t->token) continue;
        if (t->newline) comment = 0;
        if (t->token[0] == '#') comment = 1;
        if (comment) continue;
        if (t->newline) {
            if (n >= NA_MAXHOST) break;                        /* bug 2 */
            h = &p->hosts[n++];
            cpy(h->addr, t->token, NA_IPLEN);
            p->nhost = n;
        } else if (h) {                                        /* AddHostName (1961-1966) */
            if (h->names[0]) strncat(h->names, " ", NA_NAMELEN - 1 - strlen(h->names));
            strncat(h->names, t->token, NA_NAMELEN - 1 - strlen(h->names));
        }
    }
    tk_close(t);
}

/* a quoted value: after the quote, up to the next one (bug 3: to the end when there is none) */
static char *unquote(char *v)
{
    char *q = strchr(v, '"');
    if (q) *q = 0;
    return v;
}

static void read_wireless(NaPrefs *p, const char *dir)        /* 1184-1254 */
{
    char fn[300];
    Tok *t = &tok;
    int comment = 0, n = 0;
    NaNet *w = NULL;
    path2(fn, sizeof fn, dir, "Wireless.prefs");
    tk_open(t, fn);
    p->nnet = 0;
    while (!t->fend) {
        tk_next(t, "\n\t");
        if (!t->token) continue;
        if (t->newline) comment = 0;
        if (t->token[0] == '#') comment = 1;
        if (comment) continue;
        if (!strncmp(t->token, "network=", 8)) {
            if (n >= NA_MAXNET) break;                         /* bug 2 */
            w = &p->nets[n++];
            w->adhoc = w->hidden = 0;
            p->nnet = n;
        } else if (!w) continue;                               /* bug 3 */
        else if (!strncmp(t->token, "ssid=", 5)) {
            char *v = t->token + 5;
            cpy(w->name, unquote(*v ? v + 1 : v), NA_SSIDLEN);
        } else if (!strncmp(t->token, "psk=", 4) || !strncmp(t->token, "wep_key0=", 9)) {
            char *v = strchr(t->token, '=') + 1;
            int hex = *v != '"';
            if (!hex) v = unquote(v + 1);
            cpy(w->key, v, NA_KEYLEN);
            w->hex = hex;
            w->enc = t->token[0] == 'p' ? 2 : 1;
        } else if (!strncmp(t->token, "scan_ssid=", 10)) w->hidden = t->token[10] == '1';
        else if (!strncmp(t->token, "mode=", 5)) w->adhoc = t->token[5] == '1';
    }
    tk_close(t);
}

static void read_mobile(NaPrefs *p, const char *dir)          /* 1257-1319 */
{
    char fn[300];
    Tok *t = &tok;
    long cmd = 0;
    path2(fn, sizeof fn, dir, "MobileBroadband.prefs");
    tk_open(t, fn);
    if (!t->fend) memset(p->mat, 0, sizeof p->mat);              /* bug 4: the file's commands only */
    while (!t->fend) {
        tk_next(t, " \n");
        if (!t->token || !t->newline || t->token[0] == '#') continue;
        if (str_ieq(t->token, "SEND")) {
            tk_next(t, "\n");
            if (t->token && !t->newline) set_at(p, cmd++, t->token);
        } else if (str_ieq(t->token, "DEVICE")) {
            tk_next(t, " \n");
            if (t->token && !t->newline) set_mstr(p->mdev, t->token);
        } else if (str_ieq(t->token, "USERNAME")) {
            tk_next(t, " \n");
            if (t->token && !t->newline) set_mstr(p->muser, t->token);
        } else if (str_ieq(t->token, "PASSWORD")) {
            tk_next(t, " \n");
            if (t->token && !t->newline) set_mstr(p->mpass, t->token);
        } else if (str_ieq(t->token, "UNIT")) {
            tk_next(t, " \n");
            if (t->token && !t->newline) p->munit = atoi(t->token);
        }
    }
    tk_close(t);
}


/* "NAME:" is an entry of ServerAutoMounts (bug 7: strstr matched any substring) */
static int automounted(const char *var, const char *name)
{
    size_t l = strlen(name);
    const char *s = var;
    while ((s = strstr(s, name)) != NULL) {
        if ((s == var || s[-1] == ' ') && s[l] == ':') return 1;
        s++;
    }
    return 0;
}

static int na_getvar(const char *name, char *buf, int len)
{
#ifndef AP_NO_GUI
    return GetVar((STRPTR)name, (STRPTR)buf, len, LV_VAR) >= 0;   /* LV_VAR: local, then global (690, 871) */
#else
    return io_getvar(name, buf, len);
#endif
}

static void read_servers(NaPrefs *p)                          /* ReadServers (1322-1408) */
{
    static char names[64][108];
    char fn[300], act[256];
    const char *dir = SRV_ENV;
    int n, i;
    act[0] = 0;
    if (!na_fs || !na_fs->list) return;
    if ((n = na_fs->list(dir, names, 64)) < 0 && (n = na_fs->list(dir = SRV_STORAGE, names, 64)) < 0) return;
    na_getvar(AUTOMOUNT_VAR, act, sizeof act);
    p->nsrv = p->nsrvold = 0;
    for (i = 0; i < n && p->nsrv < NA_MAXSRV; i++) {           /* bug 5 */
        u8 *b;
        u32 l;
        NaSrv *s = &p->srv[p->nsrv];
        path2(fn, sizeof fn, dir, names[i]);
        if (!io_load(fn, &b, &l)) continue;
        if (netap_server(s, b, (long)l)) {
            cpy(s->device, names[i], NA_SMBLEN);
            s->active = automounted(act, names[i]);
            cpy(p->srvold[p->nsrvold++], names[i], NA_SMBLEN);
            p->nsrv++;
        }
        free(b);
    }
}

void netap_read(NaPrefs *p, const char *dir)
{
    read_network(p, dir);
    read_wireless(p, WL_ENV);
    read_mobile(p, MB_ENV);
    read_servers(p);
}

/* ---- the writers (prefsdata.c:354-983) ---------------------------------------------------------- */

typedef struct { char *b; long n, cap; int err; } Buf;

static void bput(Buf *b, const char *fmt, ...)
{
    va_list ap;
    int k;
    if (b->err) return;
    for (;;) {
        va_start(ap, fmt);
        k = vsnprintf(b->b ? b->b + b->n : NULL, b->b ? (size_t)(b->cap - b->n) : 0, fmt, ap);
        va_end(ap);
        if (k < 0) { b->err = 1; return; }
        if (b->b && b->n + k < b->cap) { b->n += k; return; }
        {
            long nc = b->cap + k + 512;
            char *nb = realloc(b->b, (size_t)nc);
            if (!nb) { b->err = 1; return; }
            b->b = nb;
            b->cap = nc;
        }
    }
}

/* fopen "w" (MODE_NEWFILE), the bytes, fclose: 0 = failed */
static int na_save(const char *path, const u8 *b, u32 n)
{
#ifndef AP_NO_GUI
    BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
    LONG w;
    if (!fh) return 0;
    w = n ? Write(fh, (APTR)b, (LONG)n) : 0;
    if (!Close(fh)) return 0;
    return w == (LONG)n;
#else
    return io_save(path, b, n);
#endif
}

/* fopen "w", fprintf, fclose: the text written, 0 = failed */
static int bsave(const char *path, Buf *b)
{
    int ok = !b->err && na_save(path, (const u8 *)(b->b ? b->b : ""), (u32)b->n);
    free(b->b);
    memset(b, 0, sizeof *b);
    return ok;
}

static int mkdirs(const char *path) { return na_fs && na_fs->mkdir ? na_fs->mkdir(path) : 0; }

static int notracking(const char *dev)                        /* GetNoTracking (314-331): case-blind */
{
    char u[NA_NAMELEN];
    int i;
    for (i = 0; dev[i] && i < NA_NAMELEN - 1; i++) u[i] = (char)((dev[i] >= 'a' && dev[i] <= 'z') ? dev[i] - 32 : dev[i]);
    u[i] = 0;
    return strstr(u, "PRM-RTL8029.DEVICE") != NULL;
}

static int write_network(NaPrefs *p, const char *dir)         /* WriteNetworkPrefs (354-505) */
{
    char fn[300], db[300];
    Buf b = { 0 };
    int i;
    path2(db, sizeof db, dir, "db");
    if (!mkdirs(dir) || !mkdirs(db)) return 0;
    path2(fn, sizeof fn, db, "general.config");
    bput(&b, "USELOOPBACK=YES\nDEBUGSANA=NO\nUSENS=SECOND\nGATEWAY=NO\nHOSTNAME=%s.%s\nLOG FILTERFILE=5\n"
         "GUI PANEL=MUI\nOPENGUI=YES\n", p->host, p->domain);
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, db, "interfaces");
    for (i = 0; i < p->nif; i++) {
        NaIf *f = &p->ifs[i];
        bput(&b, "%s DEV=%s UNIT=%d %s IP=%s NETMASK=%s %s\n", f->name, f->device, (int)f->unit,
             notracking(f->device) ? "NOTRACKING" : "",
             f->dhcp ? (strstr(f->device, "ppp.device") ? "0.0.0.0" : "DHCP") : f->ip, f->mask, f->up ? "UP" : "");
        if (strstr(f->device, "atheros5000.device") || strstr(f->device, "prism2.device")
            || strstr(f->device, "realtek8180.device")) {
            p->wdev = i + 1;
            p->wunit = f->unit;
        } else if (strstr(f->device, "ppp.device")) p->mauto = 1;
    }
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, db, "netdb-myhost");
    for (i = 0; i < p->nif; i++)
        if (!p->ifs[i].dhcp) bput(&b, "HOST %s %s.%s %s\n", p->ifs[i].ip, p->host, p->domain, p->host);
    if (!p->dhcp)
        bput(&b, "HOST %s gateway\n; Domain names\n; Name servers\nNAMESERVER %s\nNAMESERVER %s\n", p->gate, p->dns[0],
             p->dns[1]);
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, db, "static-routes");
    if (!p->dhcp) bput(&b, "DEFAULT GATEWAY %s\n", p->gate);
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, dir, "Config");
    bput(&b, "%s/db", PATH_ENV);
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, dir, "AutoRun");
    bput(&b, "%s", p->autostart ? "True" : "False");
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, dir, "MobileAutorun");
    bput(&b, "%s", p->mauto ? "True" : "False");
    if (!bsave(fn, &b)) return 0;
    path2(fn, sizeof fn, dir, "WirelessAutoRun");
    bput(&b, "%s", p->wdev ? "True" : "False");
    if (!bsave(fn, &b)) return 0;
    if (p->wdev) {
        path2(fn, sizeof fn, dir, "WirelessDevice");
        bput(&b, "%s UNIT %ld", p->ifs[p->wdev - 1].device, (long)p->wunit);
        if (!bsave(fn, &b)) return 0;
    }
    path2(fn, sizeof fn, db, "hosts");
    for (i = 0; i < p->nhost; i++) bput(&b, "%s %s\n", p->hosts[i].addr, p->hosts[i].names);
    return bsave(fn, &b);
}

static int write_wireless(NaPrefs *p, const char *dir)        /* WriteWirelessPrefs (507-559) */
{
    char fn[300];
    Buf b = { 0 };
    int i;
    path2(fn, sizeof fn, dir, "Wireless.prefs");
    if (p->nnet <= 0) {
        if (na_fs && na_fs->del) na_fs->del(fn);
        return 1;
    }
    for (i = 0; i < p->nnet; i++) {
        NaNet *w = &p->nets[i];
        bput(&b, "network={\n");
        if (w->name[0]) bput(&b, "\tssid=\"%s\"\n", w->name);
        switch (w->enc) {
        case 2:
            bput(&b, w->hex ? "\tpsk=%s\n" : "\tpsk=\"%s\"\n", w->key);
            bput(&b, "\tkey_mgmt=WPA-PSK\n");
            break;
        case 1:
            bput(&b, w->hex ? "\twep_key0=%s\n" : "\twep_key0=\"%s\"\n", w->key);
            bput(&b, "\twep_tx_keyidx=0\n");
            /* fall through - WEP is key_mgmt NONE (543-544) */
        default:
            bput(&b, "\tkey_mgmt=NONE\n");
        }
        if (w->hidden) bput(&b, "\tscan_ssid=1\n");
        if (w->adhoc) bput(&b, "\tmode=1\n");
        bput(&b, "}\n\n");
    }
    return bsave(fn, &b);
}

static int write_mobile(NaPrefs *p, const char *dir)          /* WriteMobilePrefs (562-590) */
{
    char fn[300];
    Buf b = { 0 };
    int i;
    path2(fn, sizeof fn, dir, "MobileBroadband.prefs");
    if (p->mdev[0]) bput(&b, "DEVICE %s\n", p->mdev);
    bput(&b, "UNIT %d\n", (int)p->munit);
    if (p->muser[0]) bput(&b, "USERNAME %s\n", p->muser);
    if (p->mpass[0]) bput(&b, "PASSWORD %s\n", p->mpass);
    for (i = 0; i < NA_MAXAT; i++) if (p->mat[i][0]) bput(&b, "SEND %s\n", p->mat[i]);
    return bsave(fn, &b);
}

static int write_servers(NaPrefs *p, const char *dest, const char *envdir)   /* WriteServers (593-635) */
{
    char fn[300];
    Buf e = { 0 }, m = { 0 };
    int i, k;
    path2(fn, sizeof fn, envdir, "ServerAutoMounts");
    for (i = 0; i < p->nsrv; i++) {
        char mf[300];
        NaSrv *s = &p->srv[i];
        path2(mf, sizeof mf, dest, s->device);
        bput(&m, "EHandler = smb-handler\nActivate = 1\nControl = \"");
        if (s->user[0]) bput(&m, "USER=*\"%s*\" ", s->user);
        if (s->group[0]) bput(&m, "WORKGROUP=*\"%s*\" ", s->group);
        if (s->pass[0]) bput(&m, "PASSWORD=*\"%s*\" ", s->pass);
        bput(&m, "SERVICE=*\"//%s/%s*\"\"\n", s->host, s->service);
        if (!bsave(mf, &m)) { free(e.b); return 0; }
        if (s->active) bput(&e, "%s: ", s->device);
    }
    for (k = 0; k < p->nsrvold; k++) {                         /* bug 9: a share removed or renamed */
        for (i = 0; i < p->nsrv && str_ieq(p->srv[i].device, p->srvold[k]) == 0; i++) ;
        if (i == p->nsrv && na_fs && na_fs->del) {
            char mf[300];
            path2(mf, sizeof mf, dest, p->srvold[k]);
            na_fs->del(mf);
        }
    }
    return bsave(fn, &e);
}

/* AddFileFromDefaultStackLocation, CopyDefaultConfiguration (906-949): copied only when missing */
static int copy_defaults(const char *dest)
{
    static const char *const f[5] = { "inet.access", "netdb", "networks", "protocols", "services" };
    static char pkg[1024], src[1300];
    char dst[300], db[300];
    int i;
    pkg[0] = 0;
    na_getvar(PKG_VAR, pkg, sizeof pkg);
    path2(db, sizeof db, dest, "db");
    if (!mkdirs(dest) || !mkdirs(db)) return 0;
    for (i = 0; i < 5; i++) {
        u8 *b;
        u32 l;
        int ok;
        path3(src, sizeof src, pkg, "db", f[i]);
        path3(dst, sizeof dst, dest, "db", f[i]);
        if (io_exists(dst)) continue;
        if (!io_load(src, &b, &l)) return 0;
        ok = na_save(dst, b, l);
        free(b);
        if (!ok) return 0;
    }
    return 1;
}

/* SaveNetworkPrefs (951-961) and the files of UseNetworkPrefs (963-971); the editor run again each time:
 * wirelessDevice and the mobile autostart start NULL and FALSE (prefsdata.c:228, 241) */
int netap_write(NaPrefs *p, int archive)
{
    p->wdev = 0;
    p->wunit = 0;
    p->mauto = 0;
    if (archive) {
        if (!copy_defaults(PATH_ENVARC)) return NA_NOT_COPIED_ENVARC;
        if (!write_network(p, PATH_ENVARC) || !write_wireless(p, WL_ENVARC) || !write_mobile(p, MB_ENVARC)
            || !write_servers(p, SRV_STORAGE, PATH_ENVARC))
            return NA_NOT_SAVED_ENVARC;
    }
    if (!copy_defaults(PATH_ENV)) return NA_NOT_COPIED_ENV;
    if (!write_network(p, PATH_ENV) || !write_wireless(p, WL_ENV) || !write_mobile(p, MB_ENV) || !mkdirs(SRV_ENV)
        || !write_servers(p, SRV_ENV, PATH_ENV))
        return NA_NOT_SAVED_ENV;
    return NA_OK;
}

/* ---- what Use starts (UseNetworkPrefs 973-980): wireless, the stack, the modem, the shares ---------- */

#ifndef AP_NO_GUI
static int na_system(const char *cmd, BPTR dir)
{
    BPTR in = Open((STRPTR)"NIL:", MODE_OLDFILE), out = Open((STRPTR)"NIL:", MODE_NEWFILE);
    LONG rc;
    struct TagItem t[] = { { SYS_Input, (ULONG)in }, { SYS_Output, (ULONG)out }, { SYS_Asynch, TRUE },
                           { dir ? NP_CurrentDir : TAG_IGNORE, (ULONG)dir }, { TAG_DONE, 0 } };
    rc = SystemTagList((STRPTR)cmd, t);
    if (rc == -1) { if (in) Close(in); if (out) Close(out); if (dir) UnLock(dir); }
    return rc != -1;
}

static int wait_task(const char *name, int gone, int tries)  /* the loops of 711-716, 739-744 */
{
    int n = 0;
    while ((FindTask((STRPTR)name) != NULL) == gone) {
        if (n > tries) return 0;
        Delay(50);
        n++;
    }
    return 1;
}

static int stop_task(const char *name)
{
    struct Task *t;
    Forbid();
    if ((t = FindTask((STRPTR)name)) != NULL) Signal(t, SIGBREAKF_CTRL_C);
    Permit();
    return wait_task(name, 1, 4);
}

/* the live part (stopping and starting the stack, WirelessManager, ModemManager) only on ApolloOS: on AmigaOS a
 * task named "bsdsocket.library" may be another stack (lead, 25.11.2026); found by aros.library in the library
 * list, as the host's installed_os() does */
static int on_apolloos(void)
{
    struct Node *n;
    Forbid();
    n = FindName(&SysBase->LibList, (STRPTR)"aros.library");
    Permit();
    return n != NULL;
}

static int na_live(NaPrefs *p)
{
    static char cmd[1100], pkg[1024];
    BPTR dir;
    if (!on_apolloos()) return NA_OK;                          /* files written, nothing stopped or started */
    if (stop_task("C:WirelessManager") && p->wdev) {          /* StopWireless, StartWireless (750-806) */
        snprintf(cmd, 80, "C:WirelessManager \"%s\" UNIT %ld\n", p->ifs[p->wdev - 1].device, (long)p->wunit);
        na_system(cmd, 0);
        if (!wait_task("C:WirelessManager", 0, 9)) return NA_NOT_RESTARTED_WIRELESS;
    }
    if (!stop_task("bsdsocket.library")) return NA_NOT_RESTARTED_STACK;   /* RestartStack (697-748) */
    pkg[0] = 0;
    na_getvar(PKG_VAR, pkg, sizeof pkg);
    path3(cmd, sizeof cmd, pkg, "C", "AROSTCP");
    na_system(cmd, 0);
    if (!wait_task("bsdsocket.library", 0, 9)) return NA_NOT_RESTARTED_STACK;
    if (stop_task("C:ModemManager") && p->mauto) {            /* StopMobile, StartMobile (808-861) */
        na_system("C:ModemManager", 0);
        if (!wait_task("C:ModemManager", 0, 9)) return NA_NOT_RESTARTED_MOBILE;
    }
    if ((dir = Lock((STRPTR)SRV_ENV, SHARED_LOCK)) != 0) {     /* MountServers (877-903) */
        if (p->nsrv > 0) na_system("C:Mount ${AROSTCP/ServerAutoMounts}\n", dir);
        else UnLock(dir);
    }
    return NA_OK;
}

/* dos.library's drawer services */
static int fs_del(const char *path) { return DeleteFile((STRPTR)path) != 0; }

static int fs_mkdir(const char *path)                         /* RecursiveCreateDir (260-311) */
{
    char t[300];
    int i = 0, len = (int)strlen(path);
    BPTR l = 0;
    snprintf(t, sizeof t, "%s", path);
    while (i < len) {
        char c;
        for (; i < len && t[i] != '/'; i++) ;
        c = t[i];
        t[i] = 0;
        if (l) { UnLock(l); l = 0; }
        if (!(l = Lock((STRPTR)t, SHARED_LOCK)) && !(l = CreateDir((STRPTR)t))) break;
        t[i] = c;
        i++;
    }
    if (!l) return 0;
    UnLock(l);
    return 1;
}

static int fs_list(const char *dir, char (*names)[108], int max)   /* the files of the drawer (ExAll, 1359-1396) */
{
    BPTR l = Lock((STRPTR)dir, SHARED_LOCK);
    struct FileInfoBlock *fib;
    int n = 0;
    if (!l) return -1;
    if ((fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(l, fib))
            while (n < max && ExNext(l, fib))
                if (fib->fib_DirEntryType < 0) snprintf(names[n++], 108, "%s", (char *)fib->fib_FileName);
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(l);
    return n;
}

static const NaFs amiga_fs = { fs_del, fs_mkdir, fs_list };
#endif

/* ---- the CLI (main.c:21-35, args.c:85): FROM (a drawer, default ENV:AROSTCP), USE/S, SAVE/S ---------- */

static char na_cli_dir[256];
static NaPrefs np;                       /* the settings (prefsdata.c:123) */

static const char *na_msg(int e, char *buf, int len)          /* DisplayErrorMessage (626-677) */
{
    const char *t = NULL, *x = NULL;
    switch (e) {
    case NA_UNKNOWN: t = "Unknown error"; break;
    case NA_NOT_RESTARTED_WIRELESS: t = "Failed to restart wireless networking"; break;
    case NA_NOT_RESTARTED_MOBILE: t = "Failed to restart ModemManager"; break;
    case NA_NOT_RESTARTED_STACK: t = "Failed to restart network stack"; break;
    case NA_NOT_SAVED_ENV: t = "Network preferences not saved to %s"; x = PATH_ENV; break;
    case NA_NOT_SAVED_ENVARC: t = "Network preferences not saved to %s"; x = PATH_ENVARC; break;
    case NA_NOT_COPIED_ENV: t = "Additional files not copied to %s"; x = PATH_ENV; break;
    case NA_NOT_COPIED_ENVARC: t = "Additional files not copied to %s"; x = PATH_ENVARC; break;
    default: buf[0] = 0; return buf;
    }
#ifndef AP_NO_GUI
    {
        static const LONG id[] = { 0, 36, 48, 48, 49, 49, 37, 38, 39 };
        t = TR(id[e], t);
    }
#endif
    snprintf(buf, len, t, x ? x : "");
    return buf;
}

static int na_cli(const char *from, int save, char *msg, int msglen)
{
    int e;
    msg[0] = 0;
    if (save == 2) {                                          /* neither USE nor SAVE: the window (35-66) */
        snprintf(na_cli_dir, sizeof na_cli_dir, "%s", from ? from : "");
        return -1;
    }
#ifndef AP_NO_GUI
    netap_fs(&amiga_fs);
#endif
    netap_defaults(&np);
    netap_read(&np, from ? from : PATH_ENV);
    e = netap_write(&np, save);                               /* InitNetworkPrefs (1525-1534) */
#ifndef AP_NO_GUI
    if (e == NA_OK) e = na_live(&np);
#endif
    if (e == NA_OK) return 0;
    na_msg(e, msg, msglen);                                   /* bug 12 */
    return 20;
}

#ifndef AP_NO_GUI
/* ---- the page ----------------------------------------------------------------------------------- */

static NaPrefs np_start, np_a, np_b;     /* the start state (Restore); two scratch copies (changes) */
static Object *lst[4], *b_edit[4], *b_rem[4];
static Object *cyc_dhcp, *s_gate, *s_dns[2], *s_host, *s_domain, *ck_auto;
static Object *s_mdev, *n_munit, *s_muser, *s_mpass, *s_init[NA_MAXAT];
static Object *w_sub[4];                 /* the Interface, Host, Wireless and Share windows (969-1206) */
static Object *i_name, *i_up, *i_dev, *i_unit, *i_dhcp, *i_ip, *i_mask;
static Object *h_addr, *h_names;
static Object *n_ssid, *n_enc, *n_ktype, *n_key, *n_hidden, *n_adhoc;
static Object *v_type, *v_dev, *v_active, *v_host, *v_group, *v_service, *v_user, *v_pass;
static const char *lab_dhcp[3], *lab_enc[4], *lab_key[3], *lab_svc[2], *lab_tabs[6];

static ULONG xget(Object *o, ULONG a) { ULONG v = 0; if (o) get(o, a, &v); return v; }
static const char *sget(Object *o) { const char *s = (const char *)xget(o, MUIA_String_Contents); return s ? s : ""; }

static void request(const char *title, const char *text)
{
    MUI_Request(app, win, 0, (STRPTR)title, (STRPTR)TR(40, "Ok"), (STRPTR)"%s", (ULONG)text);
}

static void show_error(int e)
{
    char m[200];
    if (e == NA_OK) return;
    request(TR(46, "Error"), na_msg(e, m, sizeof m));
}

/* the list displays (netpeditor.c:162-368) */
HOOK(disp_func)
{
    static char unit[20];
    char **a = (char **)o;
    int which = (int)(LONG)h->h_Data;
    void *e = (void *)args;
    switch (which) {
    case 0: {
        NaIf *f = e;
        if (!f) { a[0] = (char *)TR(2, "Name"); a[1] = (char *)TR(3, "Active"); a[2] = (char *)TR(4, "Device");
                  a[3] = (char *)TR(5, "Unit"); a[4] = (char *)TR(7, "Address"); break; }
        snprintf(unit, sizeof unit, "%d", (int)f->unit);
        a[0] = f->name; a[1] = (char *)(f->up ? "*" : ""); a[2] = (char *)FilePart((STRPTR)f->device); a[3] = unit;
        a[4] = f->dhcp ? (char *)TR(18, "Automatic") : f->ip;
        break;
    }
    case 1: {
        NaHost *s = e;
        if (!s) { a[0] = (char *)TR(7, "Address"); a[1] = (char *)TR(13, "Host Name and Aliases"); break; }
        a[0] = s->addr; a[1] = s->names;
        break;
    }
    case 2: {
        NaNet *w = e;
        if (!w) { a[0] = (char *)TR(24, "Network Name"); a[1] = (char *)TR(25, "Encryption"); a[2] = (char *)TR(28, "Hidden");
                  a[3] = (char *)TR(29, "Ad-hoc"); break; }
        a[0] = w->name;
        a[1] = (char *)(w->enc == 2 ? TR(21, "WPA") : w->enc == 1 ? TR(20, "WEP") : TR(19, "None"));
        a[2] = (char *)(w->hidden ? "Yes" : "No");           /* L_(YESSTR/NOSTR): locale.library's own texts (locale.c:31-37) */
        a[3] = (char *)(w->adhoc ? "Yes" : "No");
        break;
    }
    default: {
        NaSrv *s = e;
        if (!s) { a[0] = (char *)TR(4, "Device"); a[1] = (char *)TR(3, "Active"); a[2] = (char *)TR(12, "Host Name");
                  a[3] = (char *)TR(59, "Domain/Workgroup"); a[4] = (char *)TR(60, "Share Name");
                  a[5] = (char *)TR(57, "Username"); break; }
        a[0] = s->device; a[1] = (char *)(s->active ? "*" : ""); a[2] = s->host; a[3] = s->group; a[4] = s->service;
        a[5] = s->user;
        break;
    }
    }
    return 0;
}
static struct Hook disp_hook[4];

static int count(int w) { return w == 0 ? np.nif : w == 1 ? np.nhost : w == 2 ? np.nnet : np.nsrv; }
static void *entry(int w, int i)
{
    return w == 0 ? (void *)&np.ifs[i] : w == 1 ? (void *)&np.hosts[i] : w == 2 ? (void *)&np.nets[i] : (void *)&np.srv[i];
}

/* the list shows the table again, entry `active' chosen (MUIV_List_Active_Off: none) */
static void fill(int w, LONG active)
{
    int i;
    set(lst[w], MUIA_List_Quiet, TRUE);
    DoMethod(lst[w], MUIM_List_Clear);
    for (i = 0; i < count(w); i++) DoMethod(lst[w], MUIM_List_InsertSingle, (ULONG)entry(w, i), MUIV_List_Insert_Bottom);
    set(lst[w], MUIA_List_Quiet, FALSE);
    set(lst[w], MUIA_List_Active, active);
}

static LONG active_of(int w) { return (LONG)xget(lst[w], MUIA_List_Active); }

/* IPModeChanged (1668-1760): Automatic empties and ghosts the fields and keeps their values for later */
static void ip_main(int dhcp)
{
    int i;
    if (dhcp) {
        set_ip(np.gate, sget(s_gate), DEF_GATE);
        set_ip(np.dns[0], sget(s_dns[0]), DEF_DNS);
        set_ip(np.dns[1], sget(s_dns[1]), DEF_DNS);
    }
    nnset(s_gate, MUIA_String_Contents, (ULONG)(dhcp ? "" : np.gate));
    for (i = 0; i < 2; i++) nnset(s_dns[i], MUIA_String_Contents, (ULONG)(dhcp ? "" : np.dns[i]));
    set(s_gate, MUIA_Disabled, dhcp);
    for (i = 0; i < 2; i++) set(s_dns[i], MUIA_Disabled, dhcp);
}

static void ip_if(int dhcp)
{
    LONG a = active_of(0);
    if (a < 0 || a >= np.nif) return;
    if (dhcp) {
        set_ip(np.ifs[a].ip, sget(i_ip), DEF_IP);
        set_ip(np.ifs[a].mask, sget(i_mask), DEF_MASK);
    }
    nnset(i_ip, MUIA_String_Contents, (ULONG)(dhcp ? "" : np.ifs[a].ip));
    nnset(i_mask, MUIA_String_Contents, (ULONG)(dhcp ? "" : np.ifs[a].mask));
    set(i_ip, MUIA_Disabled, dhcp);
    set(i_mask, MUIA_Disabled, dhcp);
}

HOOK(ipmode_func)
{
    (void)h; (void)o;
    if (args[0]) ip_if((int)args[1]);
    else ip_main((int)args[1]);
    return 0;
}
HOOKDEF(ipmode_hook, ipmode_func);

/* ShowEntry, ShowHostEntry, ShowNetEntry, ShowServerEntry (1765-2136): the window shows the chosen entry; bug 11:
 * the cycle set without its notification */
static void show_entry(int w)
{
    LONG a = active_of(w);
    int on = a >= 0 && a < count(w);
    set(b_rem[w], MUIA_Disabled, !on);
    set(b_edit[w], MUIA_Disabled, !on);
    if (!on) {
        if (w_sub[w]) set(w_sub[w], MUIA_Window_Open, FALSE);
        return;
    }
    if (!w_sub[w]) return;
    switch (w) {
    case 0: {
        NaIf *f = &np.ifs[a];
        nnset(i_ip, MUIA_String_Contents, (ULONG)(f->dhcp ? "" : f->ip));
        nnset(i_mask, MUIA_String_Contents, (ULONG)(f->dhcp ? "" : f->mask));
        set(i_ip, MUIA_Disabled, f->dhcp);
        set(i_mask, MUIA_Disabled, f->dhcp);
        nnset(i_name, MUIA_String_Contents, (ULONG)f->name);
        nnset(i_up, MUIA_Selected, f->up);
        nnset(i_dhcp, MUIA_Cycle_Active, f->dhcp ? 1 : 0);
        nnset(i_dev, MUIA_String_Contents, (ULONG)f->device);
        nnset(i_unit, MUIA_String_Integer, f->unit);
        break;
    }
    case 1:
        nnset(h_addr, MUIA_String_Contents, (ULONG)np.hosts[a].addr);
        nnset(h_names, MUIA_String_Contents, (ULONG)np.hosts[a].names);
        break;
    case 2: {
        NaNet *n = &np.nets[a];
        nnset(n_ssid, MUIA_String_Contents, (ULONG)n->name);
        nnset(n_enc, MUIA_Cycle_Active, n->enc);
        nnset(n_ktype, MUIA_Cycle_Active, n->hex ? 1 : 0);
        nnset(n_key, MUIA_String_Contents, (ULONG)n->key);
        nnset(n_adhoc, MUIA_Selected, n->adhoc);
        nnset(n_hidden, MUIA_Selected, n->hidden);
        break;
    }
    default: {
        NaSrv *s = &np.srv[a];
        nnset(v_dev, MUIA_String_Contents, (ULONG)s->device);
        nnset(v_active, MUIA_Selected, s->active);
        nnset(v_host, MUIA_String_Contents, (ULONG)s->host);
        nnset(v_service, MUIA_String_Contents, (ULONG)s->service);
        nnset(v_user, MUIA_String_Contents, (ULONG)s->user);
        nnset(v_group, MUIA_String_Contents, (ULONG)s->group);
        nnset(v_pass, MUIA_String_Contents, (ULONG)s->pass);
        break;
    }
    }
}

HOOK(show_func)
{
    (void)o; (void)args;
    show_entry((int)(LONG)h->h_Data);
    return 0;
}
static struct Hook show_hook[4];

/* Apply (1856-2209): the window's fields into the chosen entry, through the setters */
HOOK(apply_func)
{
    int w = (int)args[0];
    LONG a = active_of(w);
    (void)h; (void)o;
    if (a < 0 || a >= count(w)) return 0;
    switch (w) {
    case 0:
        netap_set_if(&np.ifs[a], sget(i_name), (int)xget(i_dhcp, MUIA_Cycle_Active), sget(i_ip), sget(i_mask),
                     sget(i_dev), (long)xget(i_unit, MUIA_String_Integer), xget(i_up, MUIA_Selected) != 0);
        break;
    case 1:
        cpy(np.hosts[a].names, sget(h_names), NA_NAMELEN);    /* SetHost: names, then address (1947-1954) */
        cpy(np.hosts[a].addr, sget(h_addr), NA_IPLEN);
        break;
    case 2: {
        NaNet *n = &np.nets[a];
        cpy(n->name, sget(n_ssid), NA_SSIDLEN);
        n->enc = (int)xget(n_enc, MUIA_Cycle_Active);
        cpy(n->key, sget(n_key), NA_KEYLEN);
        n->hex = (int)xget(n_ktype, MUIA_Cycle_Active);
        n->hidden = xget(n_hidden, MUIA_Selected) != 0;
        n->adhoc = xget(n_adhoc, MUIA_Selected) != 0;
        break;
    }
    default: {
        NaSrv *s = &np.srv[a];
        cpy(s->device, sget(v_dev), NA_SMBLEN);
        cpy(s->host, sget(v_host), NA_NAMELEN);
        cpy(s->service, sget(v_service), NA_SMBLEN);
        cpy(s->user, sget(v_user), NA_SMBLEN);
        cpy(s->group, sget(v_group), NA_SMBLEN);
        cpy(s->pass, sget(v_pass), NA_SMBLEN);
        s->active = xget(v_active, MUIA_Selected) != 0;
        break;
    }
    }
    fill(w, a);
    return 0;
}
HOOKDEF(apply_hook, apply_func);

static Object *apply_row(int w)
{
    Object *ap = SimpleButton(TR(44, "Apply")), *cl = SimpleButton(TR(45, "Close"));
    DoMethod(ap, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&apply_hook, w);
    DoMethod(cl, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)w_sub[w], 3, MUIM_Set, MUIA_Window_Open, FALSE);
    return HGroup, Child, ap, Child, cl, End;
}

static Object *str(const char *accept, int secret)
{
    return StringObject, StringFrame, MUIA_CycleChain, 1, accept ? MUIA_String_Accept : TAG_IGNORE, (ULONG)accept,
        MUIA_String_Secret, secret, End;
}

static Object *ipstr(void)
{
    return StringObject, StringFrame, MUIA_String_Accept, (ULONG)IPCHARS, MUIA_CycleChain, 1,
        MUIA_FixWidthTxt, (ULONG)"255.255.255.255 ", End;
}

static Object *check(void) { return MUI_MakeObject(MUIO_Checkmark, NULL); }

/* the edit windows (969-1206), made the first time one is needed; the pictures of AROS_IMAGES are left out */
static Object *window_of(int w)
{
    static const ULONG wid[4] = { MAKE_ID('I','P','W','I'), MAKE_ID('H','O','S','T'), MAKE_ID('W','I','F','I'),
                                  MAKE_ID('S','H','R','E') };
    Object *body = NULL;
    if (w_sub[w]) return w_sub[w];
    w_sub[w] = WindowObject, MUIA_Window_ID, wid[w], MUIA_Window_CloseGadget, FALSE,
        MUIA_Window_RefWindow, win,
        MUIA_Window_Title, (ULONG)(w == 0 ? TR(53, "Interface") : w == 1 ? TR(13, "Host Name and Aliases")
                                   : w == 2 ? TR(55, "Wireless Network") : TR(56, "Mount Share")),
        WindowContents, body = VGroup, GroupFrame, End,
        End;
    if (!w_sub[w]) return NULL;
    switch (w) {
    case 0:
        i_name = str(NAMECHARS, 0); i_up = check(); i_dhcp = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_dhcp, End;
        i_unit = StringObject, StringFrame, MUIA_String_Accept, (ULONG)"0123456789", MUIA_CycleChain, 1,
            MUIA_FixWidthTxt, (ULONG)"0", End;
        i_ip = ipstr(); i_mask = ipstr();
        DoMethod(body, OM_ADDMEMBER, (ULONG)ColGroup(2), GroupFrame,
            Child, Label2(TR(2, "Name")),
            Child, HGroup, Child, i_name, Child, i_up, Child, Label2(TR(3, "Active")), Child, HSpace(0), End,
            Child, Label2(TR(4, "Device")),
            Child, PopaslObject, MUIA_Popasl_Type, ASL_FileRequest, ASLFO_MaxHeight, 100,
                MUIA_Popstring_String, (ULONG)(i_dev = str(NULL, 0)), MUIA_Popstring_Button, (ULONG)PopButton(MUII_PopUp), End,
            Child, Label2(TR(5, "Unit")), Child, HGroup, Child, i_unit, Child, HSpace(0), End,
            End);
        DoMethod(body, OM_ADDMEMBER, (ULONG)ColGroup(4), GroupFrame,
            Child, Label2(TR(6, "IP Mode")), Child, i_dhcp, Child, Label2(TR(7, "Address")), Child, i_ip,
            Child, HSpace(0), Child, HSpace(0), Child, Label2(TR(8, "Net Mask")), Child, i_mask,
            End);
        DoMethod(i_dhcp, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
                 (ULONG)&ipmode_hook, 1, MUIV_TriggerValue);
        break;
    case 1:
        h_addr = str(NULL, 0); h_names = str(NULL, 0);
        DoMethod(body, OM_ADDMEMBER, (ULONG)ColGroup(2), GroupFrame,
            Child, Label2(TR(7, "Address")), Child, h_addr, Child, Label2(TR(54, "Host Name(s)")), Child, h_names, End);
        break;
    case 2:
        n_ssid = str(NULL, 0); n_key = str(NULL, 1); n_hidden = check(); n_adhoc = check();
        n_enc = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_enc, End;
        n_ktype = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_key, End;
        DoMethod(body, OM_ADDMEMBER, (ULONG)ColGroup(2), GroupFrame,
            Child, Label2(TR(24, "Network Name")), Child, n_ssid,
            Child, Label2(TR(25, "Encryption")), Child, n_enc,
            Child, Label2(TR(26, "Key Type")), Child, n_ktype,
            Child, Label2(TR(27, "Key")), Child, n_key,
            Child, HGroup, Child, n_hidden, Child, Label2(TR(28, "Hidden")), Child, HSpace(0), End,
            Child, HGroup, Child, n_adhoc, Child, Label2(TR(29, "Ad-hoc")), Child, HSpace(0), End,
            End);
        break;
    default:
        v_type = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_svc, End;
        v_dev = str(NULL, 0); v_active = check(); v_host = str(NULL, 0); v_group = str(NULL, 0);
        v_service = str(NULL, 0); v_user = str(NULL, 0); v_pass = str(NULL, 1);
        DoMethod(body, OM_ADDMEMBER, (ULONG)ColGroup(2), GroupFrame,
            Child, Label2(TR(61, "Service Type")), Child, v_type,
            Child, Label2(TR(4, "Device")), Child, v_dev,
            Child, HSpace(0), Child, HGroup, Child, v_active, Child, Label2(TR(3, "Active")), Child, HSpace(0), End,
            Child, Label2(TR(12, "Host Name")), Child, v_host,
            Child, Label2(TR(59, "Domain/Workgroup")), Child, v_group,
            Child, Label2(TR(60, "Share Name")), Child, v_service,
            Child, Label2(TR(57, "Username")), Child, v_user,
            Child, Label2(TR(58, "Password")), Child, v_pass,
            End);
        break;
    }
    DoMethod(body, OM_ADDMEMBER, (ULONG)apply_row(w));
    DoMethod(app, OM_ADDMEMBER, (ULONG)w_sub[w]);
    return w_sub[w];
}

/* EditEntry, EditHostEntry, EditNetEntry, EditServerEntry (1810-2174): args[1] = Add */
HOOK(edit_func)
{
    int w = (int)args[0], n = count(w);
    (void)h; (void)o;
    if (!window_of(w)) return 0;
    if (args[1]) {
        static const int max[4] = { NA_MAXIF, NA_MAXHOST, NA_MAXNET, NA_MAXSRV };
        if (n < max[w]) {
            void *e = entry(w, n);
            switch (w) {
            case 0: {                                          /* InitInterface, up (1826-1829); bug 8: netN */
                char nm[16];
                snprintf(nm, sizeof nm, "net%d", n);
                netap_set_if(e, nm, 1, DEF_IP, DEF_MASK, DEF_DEVICE, 0, 1);
                np.nif++;
                break;
            }
            case 1: memset(e, 0, sizeof(NaHost)); np.nhost++; break;   /* InitHost */
            case 2: memset(e, 0, sizeof(NaNet)); np.nnet++; break;     /* InitNetwork */
            default: {                                         /* InitServer (1770-1782); bug 8: SMBn */
                NaSrv *s = e;
                memset(s, 0, sizeof *s);
                snprintf(s->device, NA_SMBLEN, "SMB%d", n);
                cpy(s->group, sget(s_domain), NA_SMBLEN);
                cpy(s->service, "share", NA_SMBLEN);
                cpy(s->user, "guest", NA_SMBLEN);
                s->active = 1;
                np.nsrv++;
                break;
            }
            }
        }
        if (w == 0 && n == 1) request(TR(47, "Warning"), TR(50, "DHCP does not work reliably when multiple interfaces are configured"));
        fill(w, count(w) - 1);                                 /* entries + 1, which the list makes its last one */
    }
    show_entry(w);
    if (active_of(w) >= 0) set(w_sub[w], MUIA_Window_Open, TRUE);
    return 0;
}
HOOKDEF(edit_hook, edit_func);

HOOK(remove_func)                                              /* MUIM_List_Remove, MUIV_List_Remove_Active */
{
    int w = (int)args[0], n = count(w);
    LONG a = active_of(w);
    (void)h; (void)o;
    if (a < 0 || a >= n) return 0;
    switch (w) {
    case 0: memmove(&np.ifs[a], &np.ifs[a + 1], (n - a - 1) * sizeof(NaIf)); np.nif--;
            netap_set_if(&np.ifs[np.nif], DEF_NAME, 1, DEF_IP, DEF_MASK, DEF_DEVICE, 0, 0); break;
    case 1: memmove(&np.hosts[a], &np.hosts[a + 1], (n - a - 1) * sizeof(NaHost)); np.nhost--; break;
    case 2: memmove(&np.nets[a], &np.nets[a + 1], (n - a - 1) * sizeof(NaNet)); np.nnet--; break;
    default: memmove(&np.srv[a], &np.srv[a + 1], (n - a - 1) * sizeof(NaSrv)); np.nsrv--; break;
    }
    fill(w, a < n - 1 ? a : n - 2 >= 0 ? n - 2 : MUIV_List_Active_Off);
    show_entry(w);
    return 0;
}
HOOKDEF(remove_hook, remove_func);

/* a list with Add, Edit, Remove beside it (756-773 and the three other tabs) */
static Object *list_tab(int w)
{
    static const char *const fmt[4] = { "BAR,P=\33c BAR,BAR,BAR,", "BAR,", "BAR,BAR,BAR,", "BAR,P=\33c BAR,BAR,BAR,BAR," };
    Object *lv, *add;
    disp_hook[w].h_Entry = (APTR)disp_func;
    disp_hook[w].h_Data = (APTR)(LONG)w;
    show_hook[w].h_Entry = (APTR)show_func;
    show_hook[w].h_Data = (APTR)(LONG)w;
    lv = ListviewObject, MUIA_Listview_List, (ULONG)(lst[w] = ListObject, ReadListFrame, MUIA_List_Title, TRUE,
            MUIA_List_Format, (ULONG)fmt[w], MUIA_List_DisplayHook, (ULONG)&disp_hook[w], End),
        End;
    add = SimpleButton(TR(41, "Add"));
    b_edit[w] = SimpleButton(TR(42, "Edit"));
    b_rem[w] = SimpleButton(TR(43, "Remove"));
    set(b_edit[w], MUIA_Disabled, TRUE);
    set(b_rem[w], MUIA_Disabled, TRUE);
    DoMethod(lst[w], MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&show_hook[w]);
    DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
             (ULONG)&edit_hook, w, FALSE);
    DoMethod(add, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 4, MUIM_CallHook, (ULONG)&edit_hook, w, TRUE);
    DoMethod(b_edit[w], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 4, MUIM_CallHook, (ULONG)&edit_hook, w, FALSE);
    DoMethod(b_rem[w], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&remove_hook, w);
    return HGroup, GroupFrame, Child, lv,
        Child, VGroup, MUIA_HorizWeight, 0, Child, add, Child, b_edit[w], Child, b_rem[w], Child, HVSpace, End,
        End;
}

static Object *page(Page *p)
{
    static const LONG tid[5] = { 30, 31, 32, 33, 34 };
    static const char *const tdef[5] = { "IPv4 Configuration", "Local Host Entries", "Wireless Networks",
                                         "Mobile Broadband", "Mounted Shares" };
    Object *t1, *t4, *ig;
    int i;
    p->wintitle = TR(0, "Network Preferences");
    for (i = 0; i < 5; i++) lab_tabs[i] = TR(tid[i], tdef[i]);
    lab_tabs[5] = NULL;
    lab_dhcp[0] = TR(17, "Manual"); lab_dhcp[1] = TR(18, "Automatic"); lab_dhcp[2] = NULL;
    lab_enc[0] = TR(19, "None"); lab_enc[1] = TR(20, "WEP"); lab_enc[2] = TR(21, "WPA"); lab_enc[3] = NULL;
    lab_key[0] = TR(22, "Passphrase"); lab_key[1] = TR(23, "Hexadecimal"); lab_key[2] = NULL;
    lab_svc[0] = TR(62, "CIFS/SMB"); lab_svc[1] = NULL;
    cyc_dhcp = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_dhcp, End;
    s_gate = ipstr(); s_dns[0] = ipstr(); s_dns[1] = ipstr();
    s_host = str(NAMECHARS, 0); s_domain = str(NAMECHARS, 0);
    ck_auto = check();
    ig = ColGroup(4), GroupFrame,
        Child, Label2(TR(6, "IP Mode")), Child, cyc_dhcp, Child, Label2(TR(9, "Gateway")), Child, s_gate,
        Child, Label2(TR(12, "Host Name")), Child, s_host, Child, Label2(TR(10, "Primary DNS")), Child, s_dns[0],
        Child, Label2(TR(14, "Domain/Workgroup")), Child, s_domain, Child, Label2(TR(11, "Secondary DNS")), Child, s_dns[1],
        End;
    t1 = VGroup, Child, list_tab(0), Child, ig,
        Child, ColGroup(2), Child, ck_auto,
            Child, HGroup, Child, Label2(TR(35, "Start networking during system boot")), Child, HVSpace, End, End,
        End;
    DoMethod(cyc_dhcp, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
             (ULONG)&ipmode_hook, 0, MUIV_TriggerValue);
    s_mdev = str(NULL, 0); s_muser = str(NULL, 0); s_mpass = str(NULL, 1);
    n_munit = NumericbuttonObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, End;
    for (i = 0; i < NA_MAXAT; i++) s_init[i] = str(NULL, 0);
    t4 = VGroup,
        Child, ColGroup(2), GroupFrame, Child, HGroup, Child, Label2(TR(15, "Serial Device")), Child, s_mdev,
            Child, Label2(TR(16, "Unit")), Child, n_munit, End, End,
        Child, ColGroup(2), GroupFrame, Child, HGroup, Child, Label2(TR(57, "Username")), Child, s_muser,
            Child, Label2(TR(58, "Password")), Child, s_mpass, End, End,
        Child, ColGroup(2), GroupFrame,
            Child, Label2("Init1"), Child, s_init[0], Child, Label2("Init2"), Child, s_init[1],
            Child, Label2("Init3"), Child, s_init[2], Child, Label2("Init4"), Child, s_init[3],
            Child, Label2("Init5"), Child, s_init[4], End,
        End;
    return RegisterGroup(lab_tabs), MUIA_CycleChain, 1,
        Child, t1,
        Child, VGroup, Child, list_tab(1), End,
        Child, VGroup, Child, list_tab(2), End,
        Child, t4,
        Child, VGroup, Child, list_tab(3), End,
        End;
}

/* NetworkPrefs2Gadgets (484-624), then IPModeChanged for the main fields (1645-1646) */
static void show_all(void)
{
    int i, n = 0;
    for (i = 0; i < 4; i++) { fill(i, MUIV_List_Active_Off); show_entry(i); }
    nnset(s_gate, MUIA_String_Contents, (ULONG)np.gate);
    nnset(s_dns[0], MUIA_String_Contents, (ULONG)np.dns[0]);
    nnset(s_dns[1], MUIA_String_Contents, (ULONG)np.dns[1]);
    nnset(s_host, MUIA_String_Contents, (ULONG)np.host);
    nnset(s_domain, MUIA_String_Contents, (ULONG)np.domain);
    nnset(ck_auto, MUIA_Selected, np.autostart);
    nnset(cyc_dhcp, MUIA_Cycle_Active, np.dhcp ? 1 : 0);
    for (i = 0; i < NA_MAXAT; i++) { nnset(s_init[i], MUIA_String_Contents, (ULONG)""); if (np.mat[i][0]) n++; }
    for (i = 0; i < n; i++)                                    /* the last n fields (586) */
        nnset(s_init[i + NA_MAXAT - n], MUIA_String_Contents, (ULONG)np.mat[i]);
    nnset(s_mdev, MUIA_String_Contents, (ULONG)np.mdev);
    nnset(n_munit, MUIA_Numeric_Value, np.munit);
    nnset(s_muser, MUIA_String_Contents, (ULONG)np.muser);
    nnset(s_mpass, MUIA_String_Contents, (ULONG)np.mpass);
    ip_main(np.dhcp);
}

/* Gadgets2NetworkPrefs (370-482) into d, from the settings and the gadgets */
static void collect(NaPrefs *d)
{
    int i, a = 0;
    *d = np;
    netap_set_globals(d, sget(s_gate), sget(s_dns[0]), sget(s_dns[1]), sget(s_host), sget(s_domain));
    d->autostart = xget(ck_auto, MUIA_Selected) != 0;
    d->dhcp = (int)xget(cyc_dhcp, MUIA_Cycle_Active);
    memset(d->mat, 0, sizeof d->mat);
    for (i = 0; i < NA_MAXAT; i++) if (sget(s_init[i])[0]) set_at(d, a++, sget(s_init[i]));
    set_mstr(d->mdev, sget(s_mdev));
    d->munit = (long)xget(n_munit, MUIA_Numeric_Value);
    set_mstr(d->muser, sget(s_muser));
    set_mstr(d->mpass, sget(s_mpass));
}

static void after(Page *p)
{
    (void)p;
    if (!lst[0]) return;
    netap_fs(&amiga_fs);
    netap_defaults(&np);                                       /* InitNetworkPrefs (1514-1523) */
    netap_read(&np, na_cli_dir[0] ? na_cli_dir : PATH_ENV);
    na_cli_dir[0] = 0;
    np_start = np;
    show_all();
    collect(&np_b);
}

static int pending(Page *p)
{
    (void)p;
    if (!lst[0]) return 0;
    collect(&np_a);
    return memcmp(&np_a, &np_b, sizeof np_a) != 0;
}

/* Save and Use (1575-1632): an error is shown and the window stays; Save with the stack not restarted says where
 * the files are and counts as done */
static const char *write_net(Page *p, int archive)
{
    int e;
    if (!lst[0] || (!p->shown && !pending(p))) return NULL;
    collect(&np);
    e = netap_write(&np, archive);
    if (e == NA_OK) e = na_live(&np);
    collect(&np_b);
    if (e == NA_OK) return NULL;
    show_error(e);
    if (archive && e == NA_NOT_RESTARTED_STACK) {
        char m[300];
        snprintf(m, sizeof m, TR(52, "Preferences have been saved to %s.\nRestart AROS for them to take effect."),
                 PATH_ENVARC);
        request(TR(51, "Information"), m);
        return NULL;
    }
    return "";
}

/* Reset To Defaults: the editor's own defaults; Restore: the settings read at start (bug 10) */
static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"), register char *path __asm("a1"))
{
    int i;
    (void)p; (void)path;
    if ((LONG)h->h_Data == 2) {
        netap_defaults(&np);
        memcpy(np.srvold, np_start.srvold, sizeof np.srvold);
        np.nsrvold = np_start.nsrvold;
    } else np = np_start;
    for (i = 0; i < 4; i++) if (w_sub[i]) set(w_sub[i], MUIA_Window_Open, FALSE);
    show_all();
    return 0;
}
static struct Hook fileop_hook[5];

static Object *page_fo(Page *p)
{
    Object *o = page(p);
    fileop_hook[2].h_Entry = fileop_hook[4].h_Entry = (APTR)fileop_func;
    fileop_hook[2].h_Data = (APTR)2;
    fileop_hook[4].h_Data = (APTR)4;
    p->fileop[2] = &fileop_hook[2];
    p->fileop[4] = &fileop_hook[4];
    p->pending = pending;
    return o;
}

static void ex(void)
{
    memset(w_sub, 0, sizeof w_sub);       /* disposed with the application */
    memset(lst, 0, sizeof lst);
}

#endif

static const Module mod = {
    .name = "Network_Apollo", .title = "Network", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/Network",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page_fo), .wintitle = "Network Preferences", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_net),
    .mflags = MF_EXT | MF_NOICON, .cli = na_cli,
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Network 1.22",
        "TCP/IP (AROSTCP), wireless networks, mobile broadband and SMB shares: writes ENV:AROSTCP and the other "
        "files, then restarts the network stack.",
        "ApolloOS")
AP_MODULE(mod, Network_Apollo, "0.1 (25.11.2026)")

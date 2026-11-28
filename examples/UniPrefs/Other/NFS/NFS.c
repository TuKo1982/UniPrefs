/* NFS - an nfs-handler DOSDriver (default SYS:Storage/DOSDrivers/NFS0), Mount and FbxDismount; page like
 * NFS-GUI 1.1 (11.10.2026, Renaud Schweingruber), installed as SYS:Prefs/Network/NFS-GUI.
 * docs/nfs-spec-2026-11-24.md has the editor's behaviour, from its source (NFS-GUI-1.1.tar.gz, nfsgui.c: every
 * string of it is in the installed binary; the binary itself was built natively with gcc 2.95, so the code was
 * not rebuilt byte for byte).
 *
 * The reader and the writer are NFS-GUI's own (nfsgui.c: TrimBoth, SameKey, IsDottedQuad, BuildTargetPath,
 * BuildStartup, FormatDriver, DoSave, ApplyOption, ParseStartup, DoLoad, CheckReadable, DoMount, DoDismount,
 * RunDOSCommand, MakeIcon), reused by the author's leave on gadget-free data.
 *
 * Original bugs not copied (spec section 6): 1 a load keeps every Startup value the file does not give (the
 * GUI defaults UID/GID 1000 and /export/amiga, or the previous file's) and Save writes them (empty here);
 * 2 lines over 510 characters read in pieces (whole lines here); 3 StackSize, Priority, UID and GID written
 * unchecked (an empty or "-" value breaks the DOSDriver; refused here); 4 a '"' in a Startup field ends the
 * quoted line early (refused here); 5 a failed Close() of the DOSDriver not detected (checked here).
 */
#include "kit.h"

#define NFS_VER "NFS-GUI 1.2"   /* the header line NFS-GUI writes (1.2 since 24.11: 1.1 crashed on Save) */

static const char *const nfs_sizes[] = { "4096", "8192", "16384", "32768", "65536", "131072", NULL };
#define NFS_32768 3
#define NFS_65536 4

/* one string per gadget, sized as its MUIA_String_MaxLen (MaxLen - 1 characters) */
typedef struct {
    char handler[120], stack[10], prio[6];
    int activate;
    char name[30], drawer[200];
    int icon;
    char host[60], exp[200], vol[30], uid[10], gid[10], tz[8];
    int ro, rsize, wsize, depth;
} NfsCfg;

static void (*nfs_logfn)(const char *);
static char nfs_lastlog[512];          /* the last line logged: the error a refused Save shows */
#ifdef AP_NO_GUI
const char *nfs_last_log(void) { return nfs_lastlog; }
#endif

static void nlog(const char *fmt, ...)
{
    char b[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    strcpy(nfs_lastlog, b);
    if (nfs_logfn) nfs_logfn(b);
}

/* a gadget's set(MUIA_String_Contents): cut to MaxLen - 1, the rest of the buffer zero */
static void sset(char *d, int size, const char *s)
{
    strncpy(d, s, (size_t)size);
    d[size - 1] = 0;
}

/* BuildGUI's initial values */
void nfs_defaults(NfsCfg *c)
{
    memset(c, 0, sizeof *c);
    sset(c->handler, sizeof c->handler, "L:nfs-handler");
    sset(c->stack, sizeof c->stack, "65536");
    sset(c->prio, sizeof c->prio, "5");
    c->activate = 1;
    sset(c->name, sizeof c->name, "NFS0");
    sset(c->drawer, sizeof c->drawer, "SYS:Storage/DOSDrivers");
    c->icon = 1;
    sset(c->host, sizeof c->host, "192.168.0.1");
    sset(c->exp, sizeof c->exp, "/export/amiga");
    sset(c->uid, sizeof c->uid, "1000");
    sset(c->gid, sizeof c->gid, "1000");
    c->rsize = NFS_65536;
    c->wsize = NFS_32768;
    c->depth = 1;
}

static void trim(char *s)                    /* TrimBoth */
{
    char *p = s;
    int n;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\n' || s[n - 1] == '\r')) s[--n] = 0;
}

static int samekey(const char *a, const char *b)   /* SameKey: ASCII letters, case ignored */
{
    while (*a && *b) {
        char x = *a++, y = *b++;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
    }
    return !*a && !*b;
}

static int size_index(const char *v)
{
    int i;
    for (i = 0; nfs_sizes[i]; i++) if (!strcmp(nfs_sizes[i], v)) return i;
    return -1;
}

static int dotted_quad(const char *s)       /* IsDottedQuad */
{
    int parts = 0, digits = 0, value = 0;
    for (;;) {
        if (*s >= '0' && *s <= '9') {
            value = value * 10 + (*s - '0');
            if (++digits > 3 || value > 255) return 0;
        } else if (*s == '.' || !*s) {
            if (!digits) return 0;
            parts++;
            if (!*s) break;
            digits = value = 0;
        } else return 0;
        s++;
    }
    return parts == 4;
}

/* BuildTargetPath: <drawer>/<name>, both trimmed (AddPart for a plain name: '/' unless the drawer ends in
 * ':' or '/') */
int nfs_path(const NfsCfg *c, char *out, int size)
{
    char d[256], n[64];
    size_t l;
    sset(d, sizeof d, c->drawer);
    sset(n, sizeof n, c->name);
    trim(d);
    trim(n);
    if (!*n) { nlog("Error: the DOSDriver name is empty."); return 0; }
    if (strchr(n, ':') || strchr(n, '/')) { nlog("Error: '%s' is not a valid DOSDriver name (no ':' or '/').", n); return 0; }
    if (!*d) { nlog("Error: no destination drawer given."); return 0; }
    l = strlen(d);
    if (l + 1 + strlen(n) + 1 > (size_t)size) { nlog("Error: path too long."); return 0; }
    snprintf(out, (size_t)size, "%s%s%s", d, d[l - 1] == ':' || d[l - 1] == '/' ? "" : "/", n);
    return 1;
}

/* ApplyOption */
static void option(NfsCfg *c, const char *k, const char *v)
{
    int i;
    if (samekey(k, "VOLUME")) sset(c->vol, sizeof c->vol, v);
    else if (samekey(k, "UID")) sset(c->uid, sizeof c->uid, v);
    else if (samekey(k, "GID")) sset(c->gid, sizeof c->gid, v);
    else if (samekey(k, "TZ")) sset(c->tz, sizeof c->tz, v);
    else if (samekey(k, "RSIZE")) {
        if ((i = size_index(v)) >= 0) c->rsize = i; else nlog("Warning: unsupported RSIZE=%s ignored.", v);
    } else if (samekey(k, "WSIZE")) {
        if ((i = size_index(v)) >= 0) c->wsize = i; else nlog("Warning: unsupported WSIZE=%s ignored.", v);
    } else if (samekey(k, "DEPTH")) {
        int d = atoi(v);
        if (d >= 1 && d <= 8) c->depth = d; else nlog("Warning: DEPTH=%s out of range, ignored.", v);
    } else nlog("Warning: unknown Startup option '%s' ignored.", k);
}

static int keyword(const char *s)
{
    static const char *const kw[] = { "VOLUME", "UID", "GID", "RSIZE", "WSIZE", "DEPTH", "TZ", NULL };
    int i;
    for (i = 0; kw[i]; i++) if (samekey(s, kw[i])) return 1;
    return 0;
}

/* ParseStartup: HOST EXPORT KEY=v | KEY v ... READONLY, or AmiNFSv3's host:/export */
static void parse_startup(NfsCfg *c, char *s)
{
    char *tok, *argv[48], *eq, *colon;
    int argc = 0, i, got_host = 0, got_exp = 0;
    c->ro = 0;
    tok = strtok(s, " \t");
    while (tok && argc < 48) { argv[argc++] = tok; tok = strtok(NULL, " \t"); }
    for (i = 0; i < argc; i++) {
        char *a = argv[i];
        if (samekey(a, "READONLY")) { c->ro = 1; continue; }
        if ((eq = strchr(a, '=')) != NULL) { *eq = 0; option(c, a, eq + 1); continue; }
        if (keyword(a)) {
            if (i + 1 < argc) option(c, a, argv[++i]);
            else nlog("Warning: option '%s' has no value.", a);
            continue;
        }
        if (!got_host) {
            if ((colon = strchr(a, ':')) != NULL) {
                *colon = 0;
                sset(c->exp, sizeof c->exp, colon + 1);
                got_exp = 1;
            }
            sset(c->host, sizeof c->host, a);
            got_host = 1;
            continue;
        }
        if (!got_exp) { sset(c->exp, sizeof c->exp, a); got_exp = 1; continue; }
        nlog("Warning: unexpected word '%s' in Startup, ignored.", a);
    }
    if (!got_exp) nlog("Warning: no export path found in the Startup line.");
}

/* DoLoad on bytes already read, on top of the defaults. Bug 1: the Startup values start empty (not the GUI's
 * defaults nor the previous file's); bug 2: whole lines */
void nfs_parse(NfsCfg *c, const u8 *b, u32 len)
{
    u32 i = 0;
    memset(c->host, 0, sizeof c->host); memset(c->exp, 0, sizeof c->exp); memset(c->vol, 0, sizeof c->vol);
    memset(c->uid, 0, sizeof c->uid); memset(c->gid, 0, sizeof c->gid); memset(c->tz, 0, sizeof c->tz);
    c->ro = 0;
    while (i < len) {
        u32 s = i, n;
        char *line, *eq, *k, *v, *q;
        while (i < len && b[i] != '\n') i++;
        n = i - s;
        if (i < len) i++;
        if (!(line = malloc(n + 1))) return;
        memcpy(line, b + s, n);
        line[n] = 0;
        trim(line);
        if (!*line || line[0] == '#' || line[0] == ';' || (line[0] == '/' && line[1] == '*') || !(eq = strchr(line, '='))) {
            free(line);
            continue;
        }
        *eq = 0;
        k = line;
        v = eq + 1;
        trim(k);
        trim(v);
        if (v[0] == '"') { v++; if ((q = strrchr(v, '"')) != NULL) *q = 0; }
        if (samekey(k, "Handler")) sset(c->handler, sizeof c->handler, v);
        else if (samekey(k, "StackSize")) sset(c->stack, sizeof c->stack, v);
        else if (samekey(k, "Priority")) sset(c->prio, sizeof c->prio, v);
        else if (samekey(k, "Activate")) c->activate = atoi(v) != 0;
        else if (samekey(k, "GlobVec")) { if (atoi(v) != -1) nlog("Warning: GlobVec was %s, rewritten as -1.", v); }
        else if (samekey(k, "Startup")) parse_startup(c, v);
        free(line);
    }
}

/* [-]digits within lo..hi (bug 3) */
static int number(const char *s, long lo, long hi)
{
    long v = 0;
    int neg = *s == '-', d = 0;
    if (neg) s++;
    while (*s >= '0' && *s <= '9') { if (v < 100000000L) v = v * 10 + (*s - '0'); s++; d++; }
    if (!d || *s) return 0;
    if (neg) v = -v;
    return v >= lo && v <= hi;
}

/* BuildStartup (+ bugs 3, 4); 0 = refused, the error logged */
static int startup(const NfsCfg *c, char *out, int size)
{
    char host[128], path[256], vol[64], uid[16], gid[16], tz[16], t[512];
    sset(host, sizeof host, c->host); sset(path, sizeof path, c->exp); sset(vol, sizeof vol, c->vol);
    sset(uid, sizeof uid, c->uid); sset(gid, sizeof gid, c->gid); sset(tz, sizeof tz, c->tz);
    trim(host); trim(path); trim(vol); trim(uid); trim(gid); trim(tz);
    if (!*host) { nlog("Error: no server address given."); return 0; }
    if (!*path) { nlog("Error: no export path given."); return 0; }
    if (strchr(host, '"') || strchr(path, '"') || strchr(vol, '"') || strchr(tz, '"')) {
        nlog("Error: a Startup value contains '\"', which would end the quoted Startup line.");
        return 0;
    }
    if (*uid && !number(uid, -2147483647L, 2147483647L)) { nlog("Error: the user ID is not a number."); return 0; }
    if (*gid && !number(gid, -2147483647L, 2147483647L)) { nlog("Error: the group ID is not a number."); return 0; }
    if (!dotted_quad(host)) nlog("Warning: '%s' is not a dotted quad - the handler expects an IP address for now.", host);
    if (path[0] != '/') nlog("Warning: the export path should start with '/' (Unix side path).");
    if (strchr(path, ' '))
        nlog("Warning: the export path contains a space - the Startup line is already quoted, so ReadArgs cannot be "
             "given a quoted path here.");
    snprintf(t, sizeof t, "%s %s", host, path);
    if (*vol) snprintf(t + strlen(t), sizeof t - strlen(t), " VOLUME=%s", vol);
    if (*uid) snprintf(t + strlen(t), sizeof t - strlen(t), " UID=%s", uid);
    if (*gid) snprintf(t + strlen(t), sizeof t - strlen(t), " GID=%s", gid);
    if (*tz) snprintf(t + strlen(t), sizeof t - strlen(t), " TZ=%s", tz);
    snprintf(t + strlen(t), sizeof t - strlen(t), " RSIZE=%s WSIZE=%s DEPTH=%ld", nfs_sizes[c->rsize], nfs_sizes[c->wsize],
             (long)c->depth);
    if (c->ro) strcat(t, " READONLY");
    if ((int)strlen(t) >= size) { nlog("Error: the Startup string is too long."); return 0; }
    strcpy(out, t);
    return 1;
}

/* the whole DOSDriver (FormatDriver: GlobVec always -1); NULL = refused, logged. *st gets the Startup line */
u8 *nfs_build(const NfsCfg *c, u32 *len, char *st, int stlen)
{
    char *b;
    if (!number(c->stack, 1, 2147483647L)) { nlog("Error: the stack size is not a number."); return NULL; }   /* bug 3 */
    if (!number(c->prio, -128, 127)) { nlog("Error: the priority must be a number from -128 to 127."); return NULL; }
    if (!startup(c, st, stlen)) return NULL;
    if (!(b = malloc(1024))) return NULL;
    *len = (u32)snprintf(b, 1024, "/* %s - NFSv3 mount for AmigaOS 3 */\nHandler    = %s\nStackSize  = %s\nPriority   = %s\n"
                         "GlobVec    = -1\nActivate   = %d\nStartup    = \"%s\"\n", NFS_VER, c->handler, c->stack, c->prio,
                         c->activate ? 1 : 0, st);
    return (u8 *)b;
}

#ifdef AP_NO_GUI
/* host test: a DOSDriver read on top of the defaults (BuildGUI + AutoLoad), then written as Save writes it;
 * NULL = refused (nfs_last_log() has why) */
u8 *nfs_rebuild(const u8 *b, u32 len, u32 *olen, char *stline, int stlen)
{
    static NfsCfg c;
    nfs_defaults(&c);
    if (b) nfs_parse(&c, b, len);
    return nfs_build(&c, olen, stline, stlen);
}
#endif

#ifndef AP_NO_GUI
#include <dos/dostags.h>
#include <workbench/workbench.h>
#include <proto/icon.h>

struct Library *IconBase;
static NfsCfg cur, snap, start;
static int built;
static Object *s_handler, *s_stack, *s_prio, *k_act, *s_name, *s_drawer, *k_icon, *s_host, *s_exp, *s_vol, *s_uid,
              *s_gid, *s_tz, *k_ro, *c_rsize, *c_wsize, *l_depth, *lst;

static void log_line(const char *t)
{
    if (!lst) return;
    DoMethod(lst, MUIM_List_InsertSingle, (ULONG)t, MUIV_List_Insert_Bottom);
    set(lst, MUIA_List_Active, MUIV_List_Active_Bottom);
}

static void show(void)
{
    nnset(s_handler, MUIA_String_Contents, (ULONG)cur.handler);
    nnset(s_stack, MUIA_String_Contents, (ULONG)cur.stack);
    nnset(s_prio, MUIA_String_Contents, (ULONG)cur.prio);
    nnset(k_act, MUIA_Selected, cur.activate);
    nnset(s_name, MUIA_String_Contents, (ULONG)cur.name);
    nnset(s_drawer, MUIA_String_Contents, (ULONG)cur.drawer);
    nnset(k_icon, MUIA_Selected, cur.icon);
    nnset(s_host, MUIA_String_Contents, (ULONG)cur.host);
    nnset(s_exp, MUIA_String_Contents, (ULONG)cur.exp);
    nnset(s_vol, MUIA_String_Contents, (ULONG)cur.vol);
    nnset(s_uid, MUIA_String_Contents, (ULONG)cur.uid);
    nnset(s_gid, MUIA_String_Contents, (ULONG)cur.gid);
    nnset(s_tz, MUIA_String_Contents, (ULONG)cur.tz);
    nnset(k_ro, MUIA_Selected, cur.ro);
    nnset(c_rsize, MUIA_Cycle_Active, cur.rsize);
    nnset(c_wsize, MUIA_Cycle_Active, cur.wsize);
    nnset(l_depth, MUIA_Numeric_Value, cur.depth);
}

static void gs(Object *o, char *d, int size)
{
    LONG v = 0;
    get(o, MUIA_String_Contents, &v);
    sset(d, size, v ? (char *)v : "");
}

static int gv(Object *o, ULONG attr)
{
    LONG v = 0;
    get(o, attr, &v);
    return (int)v;
}

static void collect(void)
{
    if (!built) return;
    gs(s_handler, cur.handler, sizeof cur.handler);
    gs(s_stack, cur.stack, sizeof cur.stack);
    gs(s_prio, cur.prio, sizeof cur.prio);
    cur.activate = gv(k_act, MUIA_Selected) != 0;
    gs(s_name, cur.name, sizeof cur.name);
    gs(s_drawer, cur.drawer, sizeof cur.drawer);
    cur.icon = gv(k_icon, MUIA_Selected) != 0;
    gs(s_host, cur.host, sizeof cur.host);
    gs(s_exp, cur.exp, sizeof cur.exp);
    gs(s_vol, cur.vol, sizeof cur.vol);
    gs(s_uid, cur.uid, sizeof cur.uid);
    gs(s_gid, cur.gid, sizeof cur.gid);
    gs(s_tz, cur.tz, sizeof cur.tz);
    cur.ro = gv(k_ro, MUIA_Selected) != 0;
    cur.rsize = gv(c_rsize, MUIA_Cycle_Active);
    cur.wsize = gv(c_wsize, MUIA_Cycle_Active);
    cur.depth = gv(l_depth, MUIA_Numeric_Value);
}

static int pending(Page *p) { (void)p; if (!built) return 0; collect(); return memcmp(&cur, &snap, sizeof cur) != 0; }

/* the file read on top of the defaults; name and drawer stay as given (DoLoad reads <drawer>/<name>) */
static int load_file(NfsCfg *c, const char *path)
{
    u8 *b = NULL;
    u32 len = 0;
    if (!io_load(path, &b, &len)) { nlog("Error: cannot read %s (error %ld).", path, (long)IoErr()); return 0; }
    nfs_parse(c, b, len);
    free(b);
    nlog("Loaded %s", path);
    return 1;
}

/* Load / AutoLoad: <drawer>/<name> of c */
static void load_target(NfsCfg *c, int quiet_missing)
{
    char path[300];
    NfsCfg n;
    nfs_defaults(&n);
    strcpy(n.name, c->name);
    strcpy(n.drawer, c->drawer);
    n.icon = c->icon;
    if (!nfs_path(&n, path, sizeof path)) return;
    if (quiet_missing && !io_exists(path)) { nlog("No %s yet - starting from the defaults.", path); return; }
    if (load_file(&n, path)) *c = n;
}

/* MakeIcon: a project icon, default tool C:Mount, tool type ACTIVATE=1; an icon already there is kept */
static void make_icon(const char *path)
{
    static char *tt[] = { (char *)"ACTIVATE=1", NULL };
    char ip[310];
    struct DiskObject *d;
    BPTR l;
    snprintf(ip, sizeof ip, "%s.info", path);
    if ((l = Lock((STRPTR)ip, ACCESS_READ)) != 0) { UnLock(l); nlog("Icon already there, left untouched."); return; }
    if (!IconBase) { nlog("Warning: icon.library not available, no icon created."); return; }
    if (!(d = GetDefDiskObject(WBPROJECT))) { nlog("Warning: no default project icon available."); return; }
    d->do_CurrentX = d->do_CurrentY = NO_ICON_POSITION;
    d->do_DefaultTool = (char *)"C:Mount";
    d->do_ToolTypes = (STRPTR *)tt;
    if (PutDiskObject((STRPTR)path, d)) nlog("Icon created.");
    else nlog("Warning: could not write the icon (error %ld).", (long)IoErr());
    d->do_DefaultTool = NULL;
    d->do_ToolTypes = NULL;
    FreeDiskObject(d);
}

/* DoSave to path; NULL = done */
static const char *save_to(const char *path)
{
    static char m[360];
    char st[512];
    u8 *b;
    u32 l;
    BPTR f;
    LONG w = -1;
    if (!(b = nfs_build(&cur, &l, st, sizeof st))) { snprintf(m, sizeof m, "%s", nfs_lastlog); return m; }
    if (!(f = Open((STRPTR)path, MODE_NEWFILE))) {
        free(b);
        snprintf(m, sizeof m, "Error: cannot write %s (error %ld).", path, (long)IoErr());
        nlog("%s", m);
        return m;
    }
    w = Write(f, b, (LONG)l);
    free(b);
    if (!Close(f) || w != (LONG)l) {                     /* bug 5 */
        snprintf(m, sizeof m, "Error: write failed on %s (error %ld).", path, (long)IoErr());
        nlog("%s", m);
        return m;
    }
    if (!SetProtection((STRPTR)path, 0)) nlog("Warning: could not set protection bits on %s.", path);
    if (atoi(cur.stack) < 65536) nlog("Warning: StackSize is below 65536 - nfs-handler on filesysbox needs 65536.");
    nlog("Saved %s", path);
    nlog("  Startup = \"%s\"", st);
    if (cur.icon) make_icon(path);
    return NULL;
}

/* Save (Save DOSDriver): <drawer>/<name>; the editor only saves (PB_SAVEONLY) */
static const char *write_nfs(Page *p, int archive)
{
    static char m[200];
    char path[300];
    const char *e;
    (void)archive;
    if (!built || (!p->shown && !pending(p))) return NULL;
    collect();
    if (!nfs_path(&cur, path, sizeof path)) { snprintf(m, sizeof m, "%s", nfs_lastlog); return m; }
    if ((e = save_to(path)) != NULL) return e;
    snap = cur;
    return NULL;
}

/* CheckReadable: Mount reads the DOSDriver and LoadSeg()s the handler; no R bit = DOS error 224 */
static int readable(const char *path, const char *what)
{
    struct FileInfoBlock *fib;
    BPTR l;
    int ok = 1;
    if (!(l = Lock((STRPTR)path, ACCESS_READ))) { nlog("Error: %s \"%s\" not found (error %ld).", what, path, (long)IoErr()); return 0; }
    if ((fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(l, fib) && (fib->fib_Protection & FIBF_READ)) {
            nlog("Error: %s \"%s\" is read protected.", what, path);
            nlog("  Fix it with:  Protect \"%s\" ADD R", path);
            ok = 0;
        }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(l);
    return ok;
}

/* RunDOSCommand: synchronous, its output through T:nfsgui.out into the log */
static void run(const char *cmd)
{
    BPTR out, in, back;
    char line[512];
    LONG rc;
    nlog("> %s", cmd);
    if (!(out = Open((STRPTR)"T:nfsgui.out", MODE_NEWFILE))) { nlog("Error: cannot create T:nfsgui.out (error %ld).", (long)IoErr()); return; }
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    rc = SystemTags((STRPTR)cmd, SYS_Input, in, SYS_Output, out, SYS_Asynch, FALSE, TAG_DONE);
    Close(out);
    if (in) Close(in);
    if (rc == -1) { nlog("Error: could not run the command (error %ld).", (long)IoErr()); return; }
    if ((back = Open((STRPTR)"T:nfsgui.out", MODE_OLDFILE)) != 0) {
        while (FGets(back, (STRPTR)line, sizeof line - 1)) {
            trim(line);
            if (*line) nlog("  %s", line);
        }
        Close(back);
    }
    DeleteFile((STRPTR)"T:nfsgui.out");
    nlog("< return code %ld", (long)rc);
}

HOOK(btn_func)
{
    char path[300], cmd[400];
    (void)h; (void)o;
    collect();
    switch ((int)args[0]) {
    case 0: load_target(&cur, 0); show(); break;                       /* Load */
    case 1: {                                                          /* Mount (DoMount): the file on disk */
        char hd[160];
        if (!nfs_path(&cur, path, sizeof path) || !readable(path, "DOSDriver")) break;
        sset(hd, sizeof hd, cur.handler);
        trim(hd);
        if (*hd && !readable(hd, "handler")) break;
        snprintf(cmd, sizeof cmd, "Mount \"%s\"", path);
        run(cmd);
        break;
    }
    case 2: {                                                          /* Dismount (DoDismount) */
        char n[64];
        sset(n, sizeof n, cur.name);
        trim(n);
        if (!*n) { nlog("Error: the DOSDriver name is empty."); break; }
        snprintf(cmd, sizeof cmd, "FbxDismount %s:", n);
        run(cmd);
        break;
    }
    case 3: DoMethod(lst, MUIM_List_Clear); break;                     /* Clear log */
    }
    return 0;
}
HOOKDEF(btn_hook, btn_func);

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    (void)p;
    collect();
    switch ((int)(LONG)h->h_Data) {
    case 0: {                                  /* Open...: that file; it becomes the target, as Load reads it */
        NfsCfg n;
        nfs_defaults(&n);
        n.icon = cur.icon;
        if (!load_file(&n, path)) return 1;
        sset(n.name, sizeof n.name, FilePart((STRPTR)path));
        {
            char d[200];
            sset(d, sizeof d, path);
            *PathPart((STRPTR)d) = 0;
            sset(n.drawer, sizeof n.drawer, d);
        }
        cur = n;
        show();
        return 0;
    }
    case 1: return save_to(path) ? 1 : 0;      /* Save As...: the same file elsewhere (its own icon) */
    case 2: nfs_defaults(&cur); show(); return 0;
    case 3: load_target(&cur, 0); show(); return 0;   /* Last Saved: Load */
    case 4: cur = start; show(); return 0;     /* Restore: as at start */
    }
    return 1;
}
static struct Hook fileop_hook[5];

static Object *num_string(int maxlen)
{
    return StringObject, StringFrame, MUIA_String_MaxLen, maxlen, MUIA_String_Accept, "-0123456789", MUIA_CycleChain, 1, End;
}

static Object *txt_string(int maxlen) { return StringObject, StringFrame, MUIA_String_MaxLen, maxlen, MUIA_CycleChain, 1, End; }

static Object *chk(Object **store)
{
    *store = MUI_MakeObject(MUIO_Checkmark, NULL);
    return HGroup, Child, *store, Child, HSpace(0), End;
}

static Object *btn(const char *t, int i)
{
    Object *o = SimpleButton(t);
    if (o) DoMethod(o, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&btn_hook, i);
    return o;
}

static Object *page(Page *p)
{
    static const char *tabs[] = { "Mount", "Advanced", NULL };
    Object *g;
    int i;
    p->wintitle = NFS_VER;
    p->buttons = PB_SAVEONLY;
    if (!IconBase) IconBase = OpenLibrary((STRPTR)"icon.library", 37);
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;

    g = VGroup,
        Child, RegisterGroup(tabs), MUIA_CycleChain, 1,
            Child, VGroup,
                Child, ColGroup(2), GroupFrameT("Handler"), MUIA_Background, MUII_GroupBack,
                    Child, Label2("Handler:"), Child, s_handler = txt_string(120),
                    Child, Label1("Activate at mount:"), Child, chk(&k_act),
                    End,
                Child, ColGroup(2), GroupFrameT("DOSDriver"), MUIA_Background, MUII_GroupBack,
                    Child, Label2("AmigaDOS device name:"), Child, s_name = txt_string(30),
                    Child, Label2("Destination drawer:"), Child, PopaslObject,
                        MUIA_Popstring_String, s_drawer = txt_string(200),
                        MUIA_Popstring_Button, PopButton(MUII_PopDrawer),
                        MUIA_Popasl_Type, ASL_FileRequest,
                        ASLFR_TitleText, "Select destination drawer",
                        ASLFR_DrawersOnly, TRUE,
                        End,
                    Child, Label1("Create icon:"), Child, chk(&k_icon),
                    End,
                Child, ColGroup(2), GroupFrameT("NFS export"), MUIA_Background, MUII_GroupBack,
                    Child, Label2("Server address:"), Child, s_host = txt_string(60),
                    Child, Label2("Export path:"), Child, s_exp = txt_string(200),
                    Child, Label2("AmigaDOS volume name:"), Child, s_vol = txt_string(30),
                    Child, Label2("User ID:"), Child, s_uid = num_string(10),
                    Child, Label2("Group ID:"), Child, s_gid = num_string(10),
                    Child, Label1("Read only:"), Child, chk(&k_ro),
                    End,
                End,
            Child, VGroup,
                Child, ColGroup(2), GroupFrameT("Handler process"), MUIA_Background, MUII_GroupBack,
                    Child, Label2("Stacksize:"), Child, s_stack = num_string(10),
                    Child, Label2("Priority:"), Child, s_prio = num_string(6),
                    Child, Label2("Time zone override (hours east of UTC):"), Child, s_tz = txt_string(8),
                    End,
                Child, ColGroup(2), GroupFrameT("Transfer tuning"), MUIA_Background, MUII_GroupBack,
                    Child, Label1("Read size (RSIZE):"), Child, c_rsize = CycleObject, MUIA_Cycle_Entries, nfs_sizes, MUIA_CycleChain, 1, End,
                    Child, Label1("Write size (WSIZE):"), Child, c_wsize = CycleObject, MUIA_Cycle_Entries, nfs_sizes, MUIA_CycleChain, 1, End,
                    Child, Label1("Write pipelining (DEPTH):"), Child, l_depth = SliderObject, MUIA_Numeric_Min, 1,
                        MUIA_Numeric_Max, 8, MUIA_Numeric_Value, 1, MUIA_CycleChain, 1, End,
                    End,
                Child, VSpace(0),
                End,
            End,
        Child, HGroup,
            Child, btn("Load", 0), Child, btn("Mount", 1), Child, btn("Dismount", 2), Child, btn("Clear log", 3),
            End,
        Child, ListviewObject, MUIA_Listview_Input, FALSE,
            MUIA_Listview_List, lst = ListObject, ReadListFrame, MUIA_Background, MUII_ReadListBack,
                MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                MUIA_List_DestructHook, MUIV_List_DestructHook_String,
                MUIA_FrameTitle, "Event logger",
                End,
            End,
        End;
    built = g != NULL;
    if (!built) return NULL;
    nfs_logfn = log_line;
    {   /* main(): the filesysbox check, then AutoLoad of <drawer>/<name> */
        struct Library *fbx = OpenLibrary((STRPTR)"filesysbox.library", 54);
        if (fbx) { nlog("filesysbox.library %ld.%ld found.", (long)fbx->lib_Version, (long)fbx->lib_Revision); CloseLibrary(fbx); }
        else nlog("Warning: filesysbox.library 54+ missing from LIBS: - nfs-handler will not start without it.");
    }
    nfs_defaults(&cur);
    load_target(&cur, 1);
    nlog("Fill in the fields, Save, then Mount.");
    start = snap = cur;
    show();
    return g;
}

static void ex(void)
{
    built = 0;
    lst = NULL;
    nfs_logfn = NULL;
    if (IconBase) { CloseLibrary(IconBase); IconBase = NULL; }
}
#endif

static const Module mod = {
    .name = "NFS", .title = "NFS shares", .version = "0.3", .kind = MK_ACTION, .editor = "SYS:Prefs/Network/NFS-GUI",
    .categories = AP_CATEGORY_NETWORK, .mflags = MF_NOICON,
    .page = PAGE(page), .wintitle = NFS_VER, .exit = EXIT(ex),
    .write = WRITE(write_nfs),
};

AP_INFO("Renaud Schweingruber",
        "NFS-GUI 1.2 (Renaud Schweingruber)",
        "An NFS share mounted with nfs-handler: writes its DOSDriver (SYS:Storage/DOSDrivers/NFS0), mounts and dismounts it.")
AP_MODULE(mod, NFS, "0.3 (25.11.2026)")

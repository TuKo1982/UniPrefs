/* Synergy - ENV:synergy.prefs / ENVARC:synergy.prefs (IFF FORM PREF); the page of asynergyc 1.4's preferences
 * program (Renaud Schweingruber), SYS:Prefs/Network/Synergy, its Settings group. Since 1.4 the client
 * (C:asynergyc) and its preferences are two programs, and the settings an IFF file instead of 1.3's text
 * synergy.conf, which 1.4 still reads while no synergy.prefs exists and never writes.
 * docs/synergy-spec-2026-11-29.md has the program's behaviour, from the 1.4 sources (asynergyc-1.4-src.zip,
 * tag v1.4); 1.4's Config.cpp compiled on the PC (tests/ref/synergy14) gives the same files as this reader and
 * writer.
 *
 * The readers and the writer below are asynergyc's own (Config.cpp: loadPrefs, applySynr, savePrefs, configLoad,
 * applyLine, loadFrom, configCheckPort, configOSFromIndex), reused by the author's leave, rewritten in C.
 *
 * After Save or Use, a running client is told to read the file again (prefs.cpp PrefsApp::store: the ARexx
 * command RELOAD to the port SYNERGY). The rest of the program's window - the client's state with
 * Connect/Disconnect and its event log - belongs to the running client and is not reproduced here.
 *
 * Original bugs: none left in 1.4's settings code (spec section 6): the chunk walk of the first 1.4 build added a
 * chunk size to the offset before comparing, so a size near 2 GB wrapped round and the reader left its buffer;
 * fixed in asynergyc 1.4 before its release, and compared without adding here. 1.3's bugs that this module used
 * to fix (priority not range-checked, short writes, a failed Save only logged) are fixed in 1.4 itself.
 */
#include "kit.h"

#define SYN_ENV     "ENV:synergy.prefs"
#define SYN_ARC     "ENVARC:synergy.prefs"
#define SYN_OLD_ENV "ENV:synergy.conf"      /* 1.3 and earlier: read only, while no synergy.prefs exists */
#define SYN_OLD_ARC "ENVARC:synergy.conf"
#define SYN_PORT    24800L                  /* compat.h SYNERGY_PORT */
#define SYN_MAX     4096                    /* Config.cpp CONFIG_MAX_SIZE: the client reads no more */
#define SYN_HOST    128                     /* Config.hpp CONFIG_HOST_LEN */
#define SYN_OS      16
#define SYN_SCREEN  64
#define SYN_SYNR    204                     /* Config.cpp CONFIG_SYNR_SIZE */
#define SYN_FILE    (12 + 14 + 8 + SYN_SYNR) /* FORM PREF + PRHD + SYNR: 238 bytes */

#define SYN_F_DEBUG       0x01
#define SYN_F_AUTOCONNECT 0x02
#define SYN_F_HIDEPOINTER 0x04
#define SYN_F_POINTERPOS  0x08

typedef struct {
    char host[SYN_HOST], os[SYN_OS], screen[SYN_SCREEN];
    long port, priority, keymap, maclayout;
    int debug, hide, autoc, ptrpos;
} SynCfg;

/* configDefaults */
void syn_defaults(SynCfg *c)
{
    memset(c, 0, sizeof *c);
    strcpy(c->os, "windows");
    c->port = SYN_PORT;
    c->priority = 20;
    c->hide = 1;
    c->keymap = 2;                      /* 0 raw keys, 1 accents only, 2 every character */
    c->maclayout = 1;                   /* 0 none, 1 Spanish - ISO */
    c->autoc = 1;
}

/* configCheckPort: out of range = the default, not refused (the client's own choice) */
long syn_check_port(long port) { return port < 1 || port > 65535 ? SYN_PORT : port; }

/* configSetOS: exactly "linux" or "mac", anything else windows */
static void syn_set_os(SynCfg *c, const char *os)
{
    strcpy(c->os, !strcmp(os, "linux") ? "linux" : !strcmp(os, "mac") ? "mac" : "windows");
}

/* configOSIndex / configOSFromIndex: 0 windows, 1 linux, 2 mac, any other index windows */
static int syn_os_index(const SynCfg *c) { return !strcmp(c->os, "linux") ? 1 : !strcmp(c->os, "mac") ? 2 : 0; }
static void syn_os_from(SynCfg *c, int i) { strcpy(c->os, i == 1 ? "linux" : i == 2 ? "mac" : "windows"); }


/* ---- synergy.prefs (Config.cpp loadPrefs, applySynr, savePrefs) ---- */

static u32 syn_be(const u8 *p, int n)
{
    u32 v = 0;
    while (n--) v = (v << 8) | *p++;
    return v;
}

static void syn_put(u8 *p, u32 v, int n)
{
    while (n--) { p[n] = (u8)(v & 0xFF); v >>= 8; }
}

/* applySynr: a SYNR chunk of 'size' bytes (at least 12); the strings only when the chunk holds them */
static void syn_synr(SynCfg *c, const u8 *d, u32 size)
{
    u32 f;
    c->port = syn_check_port((long)syn_be(d + 2, 2));
    c->priority = (long)(signed char)d[4];
    syn_os_from(c, d[5]);
    c->keymap = d[6] <= 2 ? d[6] : 2;
    c->maclayout = d[7] <= 1 ? d[7] : 1;
    f = syn_be(d + 8, 4);
    c->debug = (f & SYN_F_DEBUG) != 0;
    c->autoc = (f & SYN_F_AUTOCONNECT) != 0;
    c->hide = (f & SYN_F_HIDEPOINTER) != 0;
    c->ptrpos = (f & SYN_F_POINTERPOS) != 0;
    if (size >= 12 + SYN_HOST) { memcpy(c->host, d + 12, SYN_HOST); c->host[SYN_HOST - 1] = 0; }
    if (size >= 12 + SYN_HOST + SYN_SCREEN) {
        memcpy(c->screen, d + 12 + SYN_HOST, SYN_SCREEN);
        c->screen[SYN_SCREEN - 1] = 0;
    }
}

/* loadPrefs on bytes already read: the first 4096 only; a FORM PREF whose first SYNR chunk of at least 12 bytes
 * is applied (chunks walked within the FORM and the bytes read, odd sizes padded); 0 = not such a file */
int syn_parse_prefs(SynCfg *c, const u8 *b, u32 len)
{
    u32 end, off, form;
    if (len > SYN_MAX) len = SYN_MAX;
    if (len < 12 || syn_be(b, 4) != 0x464F524DUL || syn_be(b + 8, 4) != 0x50524546UL) return 0;   /* FORM, PREF */
    form = syn_be(b + 4, 4);
    end = form > len - 8 ? len : 8 + form;
    for (off = 12; off + 8 <= end; ) {
        u32 id = syn_be(b + off, 4);
        u32 size = syn_be(b + off + 4, 4);
        if (size > end - off - 8) break;        /* compared, not added: no wrap round */
        if (id == 0x53594E52UL && size >= 12) {   /* SYNR */
            syn_synr(c, b + off + 8, size);
            return 1;
        }
        off += 8 + size + (size & 1);
    }
    return 0;
}

/* savePrefs: the whole file, 238 bytes; the port through configCheckPort, the priority held to a BYTE, an
 * unknown keyboard level written as 2, a Mac layout other than 0 written as 1 */
u8 *syn_build(const SynCfg *c, u32 *len)
{
    u8 *b = malloc(SYN_FILE), *s;
    u32 f = 0;
    long pri = c->priority < -128 ? -128 : c->priority > 127 ? 127 : c->priority;
    if (!b) return NULL;
    memset(b, 0, SYN_FILE);
    syn_put(b, 0x464F524DUL, 4);                /* FORM */
    syn_put(b + 4, SYN_FILE - 8, 4);
    syn_put(b + 8, 0x50524546UL, 4);            /* PREF */
    syn_put(b + 12, 0x50524844UL, 4);           /* PRHD: struct PrefHeader, all zero */
    syn_put(b + 16, 6, 4);
    syn_put(b + 26, 0x53594E52UL, 4);           /* SYNR */
    syn_put(b + 30, SYN_SYNR, 4);
    s = b + 34;
    if (c->debug) f |= SYN_F_DEBUG;
    if (c->autoc) f |= SYN_F_AUTOCONNECT;
    if (c->hide) f |= SYN_F_HIDEPOINTER;
    if (c->ptrpos) f |= SYN_F_POINTERPOS;
    syn_put(s, 1, 2);                           /* SYNR version */
    syn_put(s + 2, (u32)syn_check_port(c->port), 2);
    s[4] = (u8)(signed char)pri;
    s[5] = (u8)syn_os_index(c);
    s[6] = (u8)(c->keymap >= 0 && c->keymap <= 2 ? c->keymap : 2);
    s[7] = (u8)(c->maclayout == 0 ? 0 : 1);
    syn_put(s + 8, f, 4);
    strncpy((char *)s + 12, c->host, SYN_HOST - 1);
    strncpy((char *)s + 12 + SYN_HOST, c->screen, SYN_SCREEN - 1);
    *len = SYN_FILE;
    return b;
}


/* ---- synergy.conf, 1.3 and earlier (Config.cpp applyLine, loadFrom): read only ---- */

/* configMacLayout: "es"/"ES" 1, "none"/"NONE" 0, anything else keeps the value */
static long syn_maclayout(const char *v, long fallback)
{
    if (!strcmp(v, "es") || !strcmp(v, "ES")) return 1;
    if (!strcmp(v, "none") || !strcmp(v, "NONE")) return 0;
    return fallback;
}

static void copy_field(char *d, long size, const char *s)
{
    long i = 0;
    while (s[i] && i < size - 1) { d[i] = s[i]; i++; }
    d[i] = 0;
}

/* parseNumber: blanks, '-', digits; the rest ignored, no range (32-bit wrap as on the 68k) */
static long parse_number(const char *t)
{
    unsigned int v = 0;                         /* 32 bits on the 68k and on the test host */
    int neg = 0;
    while (*t == ' ' || *t == '\t') t++;
    if (*t == '-') { neg = 1; t++; }
    while (*t >= '0' && *t <= '9') v = v * 10 + (unsigned int)(*t++ - '0');
    if (neg) v = 0u - v;
    return (long)(int)v;
}

/* parseBool: exactly "1", "yes", "true", "on" */
static int parse_bool(const char *t)
{
    return !strcmp(t, "1") || !strcmp(t, "yes") || !strcmp(t, "true") || !strcmp(t, "on");
}

/* applyLine */
static void syn_line(SynCfg *c, char *l)
{
    char *v;
    long e = (long)strlen(l);
    while (e > 0 && (l[e - 1] == ' ' || l[e - 1] == '\t' || l[e - 1] == '\r')) l[--e] = 0;
    while (*l == ' ' || *l == '\t') l++;
    if (!*l || *l == '#' || *l == ';' || !(v = strchr(l, '='))) return;
    *v++ = 0;
    while (*v == ' ' || *v == '\t') v++;
    e = (long)strlen(l);
    while (e > 0 && (l[e - 1] == ' ' || l[e - 1] == '\t')) l[--e] = 0;
    if (!strcmp(l, "host")) copy_field(c->host, SYN_HOST, v);
    else if (!strcmp(l, "os")) syn_set_os(c, v);
    else if (!strcmp(l, "screen")) copy_field(c->screen, SYN_SCREEN, v);
    else if (!strcmp(l, "port")) c->port = parse_number(v);
    else if (!strcmp(l, "priority")) c->priority = parse_number(v);
    else if (!strcmp(l, "debug")) c->debug = parse_bool(v);
    else if (!strcmp(l, "autoconnect")) c->autoc = parse_bool(v);
    else if (!strcmp(l, "hidepointer")) c->hide = parse_bool(v);
    else if (!strcmp(l, "usekeymap")) c->keymap = parse_number(v);
    else if (!strcmp(l, "pointerpos")) c->ptrpos = parse_bool(v);
    else if (!strcmp(l, "maclayout")) c->maclayout = syn_maclayout(v, c->maclayout);
}

/* loadFrom on bytes already read: the first 4096 only, lines end at '\n' or NUL; 0 = nothing read (an empty
 * file counts as missing, as Read() <= 0 there) */
int syn_parse(SynCfg *c, const u8 *b, u32 len)
{
    char *buf;
    u32 i, start = 0;
    if (!len) return 0;
    if (len > SYN_MAX) len = SYN_MAX;
    if (!(buf = malloc(len + 1))) return 0;
    memcpy(buf, b, len);
    buf[len] = 0;
    for (i = 0; i <= len; i++) {
        if (buf[i] != '\n' && buf[i] != 0) continue;
        buf[i] = 0;
        syn_line(c, buf + start);
        start = i + 1;
    }
    free(buf);
    return 1;
}

/* configLoad on the four files' bytes (NULL = missing): defaults, then ENV:synergy.prefs, else
 * ENVARC:synergy.prefs, else ENV:synergy.conf, else ENVARC:synergy.conf, each on top of the defaults */
void syn_load4(SynCfg *c, const u8 *const f[4], const u32 l[4])
{
    syn_defaults(c);
    if (f[0] && syn_parse_prefs(c, f[0], l[0])) return;
    if (f[1] && syn_parse_prefs(c, f[1], l[1])) return;
    if (f[2] && syn_parse(c, f[2], l[2])) return;
    if (f[3]) syn_parse(c, f[3], l[3]);
}

#ifdef AP_NO_GUI
/* host test: the four files read as the client and the preferences read them (NULL = missing), then written
 * as the preferences' Save writes them (Gui::readSettings puts the port through configCheckPort, then
 * configSave -> savePrefs) */
u8 *syn_rebuild(const u8 *const f[4], const u32 l[4], u32 *olen)
{
    static SynCfg c;
    syn_load4(&c, f, l);
    c.port = syn_check_port(c.port);
    return syn_build(&c, olen);
}
#endif

#ifndef AP_NO_GUI
#include <rexx/storage.h>
#include <proto/rexxsyslib.h>

struct RxsLib *RexxSysBase;

static SynCfg cur, snap, start;

static int built;
static Object *s_host, *c_os, *s_port, *s_screen, *s_pri, *c_key, *c_mac, *c_ptr, *k_debug, *k_auto, *k_hide;
/* Gui.cpp osEntries, keyEntries, macEntries, pointerEntries */
static const char *os_names[] = { "Windows", "Linux", "Mac", NULL };
static const char *key_names[] = { "Every character (keymap)", "Accented characters only", "By key position", NULL };
static const char *mac_names[] = { "Spanish - ISO", "None (by position)", NULL };
static const char *ptr_names[] = { "Moved (hover works)", "Warped (as up to 1.1)", NULL };

/* one file's bytes, NULL when it cannot be read */
static u8 *grab(const char *path, u32 *len)
{
    u8 *b = NULL;
    *len = 0;
    if (!io_load(path, &b, len)) { free(b); return NULL; }
    return b;
}

/* configLoad */
static void load_start(SynCfg *c)
{
    static const char *const path[4] = { SYN_ENV, SYN_ARC, SYN_OLD_ENV, SYN_OLD_ARC };
    u8 *f[4];
    u32 l[4];
    int i;
    for (i = 0; i < 4; i++) f[i] = grab(path[i], &l[i]);
    syn_load4(c, (const u8 *const *)f, l);
    for (i = 0; i < 4; i++) free(f[i]);
}

/* one file on top of the defaults, as configLoad takes it: a synergy.prefs, else the text of a synergy.conf;
 * 0 = neither */
static int load_one(SynCfg *c, const char *path)
{
    u32 len;
    u8 *b = grab(path, &len);
    int r = 0;
    syn_defaults(c);
    if (b) r = syn_parse_prefs(c, b, len) || syn_parse(c, b, len);
    free(b);
    return r;
}

/* Gui::writeSettings */
static void show(void)
{
    nnset(s_host, MUIA_String_Contents, (ULONG)cur.host);
    nnset(s_screen, MUIA_String_Contents, (ULONG)cur.screen);
    nnset(c_os, MUIA_Cycle_Active, syn_os_index(&cur));
    nnset(s_port, MUIA_String_Integer, cur.port);
    nnset(s_pri, MUIA_String_Integer, cur.priority);
    nnset(c_key, MUIA_Cycle_Active, cur.keymap >= 2 ? 0 : cur.keymap == 1 ? 1 : 2);
    nnset(c_mac, MUIA_Cycle_Active, cur.maclayout == 1 ? 0 : 1);
    nnset(c_ptr, MUIA_Cycle_Active, cur.ptrpos ? 1 : 0);
    nnset(k_debug, MUIA_Selected, cur.debug);
    nnset(k_auto, MUIA_Selected, cur.autoc);
    nnset(k_hide, MUIA_Selected, cur.hide);
}

/* Gui::readSettings (the port through configCheckPort there too) */
static void collect(void)
{
    LONG v = 0;
    if (!built) return;
    get(s_host, MUIA_String_Contents, &v); copy_field(cur.host, SYN_HOST, v ? (char *)v : "");
    get(s_screen, MUIA_String_Contents, &v); copy_field(cur.screen, SYN_SCREEN, v ? (char *)v : "");
    get(c_os, MUIA_Cycle_Active, &v); syn_os_from(&cur, (int)v);
    get(s_port, MUIA_String_Integer, &v); cur.port = syn_check_port(v);
    get(s_pri, MUIA_String_Integer, &v); cur.priority = v;
    get(c_key, MUIA_Cycle_Active, &v); cur.keymap = 2 - v;
    get(c_mac, MUIA_Cycle_Active, &v); cur.maclayout = v == 0 ? 1 : 0;
    get(c_ptr, MUIA_Cycle_Active, &v); cur.ptrpos = v == 1;
    get(k_debug, MUIA_Selected, &v); cur.debug = v != 0;
    get(k_auto, MUIA_Selected, &v); cur.autoc = v != 0;
    get(k_hide, MUIA_Selected, &v); cur.hide = v != 0;
}

static int same(const SynCfg *a, const SynCfg *b)
{
    return !strcmp(a->host, b->host) && !strcmp(a->os, b->os) && !strcmp(a->screen, b->screen) && a->port == b->port
        && a->priority == b->priority && a->debug == b->debug && a->autoc == b->autoc && a->hide == b->hide
        && a->keymap == b->keymap && a->ptrpos == b->ptrpos && a->maclayout == b->maclayout;
}

static int pending(Page *p) { (void)p; if (!built) return 0; collect(); return !same(&cur, &snap); }

static int put(const char *path, const u8 *b, u32 l)
{
    BPTR f = Open((STRPTR)path, MODE_NEWFILE);
    LONG w;
    if (!f) return 0;
    w = Write(f, (APTR)b, (LONG)l);
    return Close(f) && w == (LONG)l;
}

static void say(const char *t)
{
    MUI_Request(app, win, 0, (STRPTR)"Synergy Preferences", (STRPTR)"OK", (STRPTR)"%s", (ULONG)t);
}

/* RexxPort.cpp rexxSend without a result: 0 = no client running, else 1 with the return code in *rc */
static int syn_send(const char *command, LONG *rc)
{
    struct MsgPort *reply, *target;
    struct RexxMsg *msg;
    int sent = 0;
    *rc = 20;
    if (!RexxSysBase && !(RexxSysBase = (struct RxsLib *)OpenLibrary((STRPTR)"rexxsyslib.library", 36))) return 0;
    if (!(reply = CreateMsgPort())) return 0;
    if ((msg = CreateRexxMsg(reply, NULL, NULL)) != NULL) {
        if ((msg->rm_Args[0] = (STRPTR)CreateArgstring((STRPTR)command, (ULONG)strlen(command))) != NULL) {
            msg->rm_Action = RXCOMM;
            Forbid();                           /* the client may quit at any moment */
            if ((target = FindPort((STRPTR)"SYNERGY")) != NULL) { PutMsg(target, (struct Message *)msg); sent = 1; }
            Permit();
            if (sent) { WaitPort(reply); GetMsg(reply); *rc = msg->rm_Result1; }
            DeleteArgstring((UBYTE *)msg->rm_Args[0]);
        }
        DeleteRexxMsg(msg);
    }
    DeleteMsgPort(reply);
    return sent;
}

/* PrefsApp::store, after the file is written: RELOAD in a running client */
static void reload(void)
{
    char m[80];
    LONG rc;
    struct MsgPort *found;
    Forbid();
    found = FindPort((STRPTR)"SYNERGY");        /* rexxPortExists */
    Permit();
    if (!found || !syn_send("RELOAD", &rc) || rc == 0) return;
    snprintf(m, sizeof m, "The client refused RELOAD (return code %ld).", (long)rc);
    say(m);
}

/* Save: ENV: then ENVARC: (configSave); Use: ENV: only (configUse); then RELOAD */
static const char *write_syn(Page *p, int archive)
{
    static char m[120];
    u8 *b;
    u32 l;
    int i;
    if (!built || (!p->shown && !pending(p))) return NULL;
    collect();
    if (!(b = syn_build(&cur, &l))) return "Out of memory";
    for (i = 0; i < (archive ? 2 : 1); i++) {
        const char *path = i ? SYN_ARC : SYN_ENV;
        if (!put(path, b, l)) {
            free(b);
            snprintf(m, sizeof m, archive ? "Could not write ENV: and ENVARC:synergy.prefs."
                                          : "Could not write ENV:synergy.prefs.");
            return m;
        }
    }
    free(b);
    reload();
    /* what the file now holds (a priority outside -128..127 is held to a BYTE when written) */
    if (cur.priority < -128) cur.priority = -128;
    if (cur.priority > 127) cur.priority = 127;
    snap = cur;
    show();
    return NULL;
}

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    (void)p;
    switch ((int)(LONG)h->h_Data) {
    case 0:                                    /* Open...: that file on top of the defaults */
        if (!load_one(&cur, path)) say("The file could not be read.");
        show();
        return 0;
    case 1: {                                  /* Save As...: the file the program's Save writes */
        u8 *b;
        u32 l;
        int ok;
        collect();
        if (!(b = syn_build(&cur, &l))) return 1;
        ok = put(path, b, l);
        free(b);
        if (!ok) { say("The file could not be written."); return 1; }
        return 0;
    }
    case 2: syn_defaults(&cur); show(); return 0;
    case 3:                                    /* Last Saved: ENVARC:synergy.prefs, else ENVARC:synergy.conf */
        if (!load_one(&cur, SYN_ARC) && !load_one(&cur, SYN_OLD_ARC)) say("There are no saved settings.");
        show();
        return 0;
    case 4: cur = start; show(); return 0;     /* Restore: as at start (configLoad) */
    }
    return 1;
}
static struct Hook fileop_hook[5];

/* a label as Gui.cpp makeLabel: right-aligned, no colon */
static Object *lab(const char *t)
{
    return TextObject, MUIA_Text_Contents, (ULONG)t, MUIA_Text_PreParse, (ULONG)"\33r", MUIA_HorizWeight, 0, End;
}

static Object *stretch(Object *o) { return HGroup, Child, o, Child, HSpace(0), End; }

static Object *check_mark(void)
{
    Object *o = MUI_MakeObject(MUIO_Checkmark, NULL);
    if (o) set(o, MUIA_CycleChain, 1);
    return o;
}

static Object *syn_cycle(const char **names)
{
    return CycleObject, MUIA_Cycle_Entries, names, MUIA_CycleChain, 1, End;
}

static Object *page(Page *p)
{
    Object *g;
    int i;
    p->wintitle = "Synergy Preferences";
    load_start(&cur);
    start = snap = cur;
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;
    p->buttons = PB_NORMAL;     /* the program has Save, Use and Cancel */

    /* Gui::open: the gadgets and their limits */
    s_host = StringObject, StringFrame, MUIA_String_MaxLen, SYN_HOST, MUIA_CycleChain, 1, End;
    c_os = syn_cycle(os_names);
    s_port = StringObject, StringFrame, MUIA_String_Accept, "0123456789", MUIA_String_MaxLen, 6, MUIA_CycleChain, 1, End;
    s_screen = StringObject, StringFrame, MUIA_String_MaxLen, SYN_SCREEN, MUIA_CycleChain, 1, End;
    s_pri = StringObject, StringFrame, MUIA_String_Accept, "-0123456789", MUIA_String_MaxLen, 6, MUIA_CycleChain, 1, End;
    c_key = syn_cycle(key_names);
    c_mac = syn_cycle(mac_names);
    c_ptr = syn_cycle(ptr_names);
    k_debug = check_mark();
    k_auto = check_mark();
    k_hide = check_mark();
    g = VGroup,
        Child, ColGroup(2), GroupFrameT("Settings"),
            Child, lab("Server host"), Child, s_host,
            Child, lab("Server OS"), Child, stretch(c_os),
            Child, lab("Server port"), Child, stretch(s_port),
            Child, lab("Screen name"), Child, s_screen,
            Child, lab("Task priority"), Child, stretch(s_pri),
            Child, lab("Keyboard"), Child, stretch(c_key),
            Child, lab("Mac server layout"), Child, stretch(c_mac),
            Child, lab("Pointer"), Child, stretch(c_ptr),
            Child, lab("Trace packets"), Child, stretch(k_debug),
            Child, lab("Connect at startup"), Child, stretch(k_auto),
            Child, lab("Hide pointer when away"), Child, stretch(k_hide),
            End,
        Child, VSpace(0),
        End;
    built = g != NULL;
    if (built) show();
    return g;
}

static void ex(void)
{
    built = 0;
    if (RexxSysBase) { CloseLibrary((struct Library *)RexxSysBase); RexxSysBase = NULL; }
}
#endif

static const Module mod = {
    .name = "Synergy", .title = "Synergy", .version = "0.4", .kind = MK_ACTION,
    .categories = AP_CATEGORY_NETWORK, .mflags = MF_NOICON,
    .page = PAGE(page), .wintitle = "Synergy Preferences", .exit = EXIT(ex),
    .write = WRITE(write_syn),
};

AP_INFO("Renaud Schweingruber",
        "asynergyc 1.4 (Renaud Schweingruber)",
        "The Synergy client's settings (ENV:synergy.prefs): server address, screen name, keyboard and pointer options, to share a PC's mouse and keyboard.")
AP_MODULE(mod, Synergy, "0.4 (29.11.2026)")

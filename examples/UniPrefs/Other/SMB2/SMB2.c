/* SMB2 - the smb2-handler DOSDriver SYS:Storage/DOSDrivers/SMB2 and its Mount; page like SMB2-GUI 1.0
 * (09.04.2023, Yannick Buchy), installed as SYS:Prefs/Network/SMB2-GUI.
 * SMB2-GUI is a compiled Hollywood applet with a RapaGUI interface: there is no 68k code of its own. Its GUI is
 * the embedded GUI.xml, its logic Hollywood bytecode whose constants are readable; its behaviour was measured on
 * the V4 (24.11, dummy values). docs/smb2-spec-2026-11-24.md has the facts.
 *
 * Original bugs not copied (spec section 6): 1 toggling a checkbox rebuilds the Startup line without VOLUME=;
 * 2 editing the volume rebuilds it without NOPASSWORDREQ (the line depends on the gadget that fired last; here it
 * is built from all the gadgets every time); 3 a '"' in a field ends the quoted Startup line (refused here);
 * 4 Stacksize, Priority and Activate written unchecked (an empty value breaks the DOSDriver; refused here).
 * UniPrefs additions: Open.../Last Saved read an existing DOSDriver into the fields (SMB2-GUI never reads one),
 * Save As... writes elsewhere; the password is shown only in its field (the preview masks it).
 */
#include "kit.h"

#define SMB_PATH "SYS:Storage/DOSDrivers/SMB2"   /* the original writes sys:storage/dosdrivers/SMB2 */
#define SMB_MASK "********"                      /* the password in the preview */

typedef struct {
    char handler[256], stack[16], prio[16], globvec[16], activate[16];
    char comp[256], shared[256], vol[256], user[256], pass[256];
    int ro, nopass, ntml;
} SmbCfg;

static char smb_err[200];
#ifdef AP_NO_GUI
const char *smb_last_err(void) { return smb_err; }
#endif

static void sset(char *d, int size, const char *s)
{
    strncpy(d, s, (size_t)size);
    d[size - 1] = 0;
}

/* GUI.xml's initial values */
void smb_defaults(SmbCfg *c)
{
    memset(c, 0, sizeof *c);
    strcpy(c->handler, "L:smb2-handler");
    strcpy(c->stack, "65536");
    strcpy(c->prio, "5");
    strcpy(c->globvec, "-1");
    strcpy(c->activate, "1");
}

static int ieq(const char *a, const char *b, size_t n)   /* first n characters, ASCII case ignored */
{
    while (n--) {
        char x = *a++, y = *b++;
        if (x >= 'a' && x <= 'z') x = (char)(x - 32);
        if (y >= 'a' && y <= 'z') y = (char)(y - 32);
        if (x != y) return 0;
        if (!x) return 1;
    }
    return 1;
}

static void trim(char *s)
{
    char *p = s;
    int n;
    while (*p == ' ' || *p == '\t') p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
    n = (int)strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t' || s[n - 1] == '\r')) s[--n] = 0;
}

/* the Startup line from every gadget (bugs 1, 2): "smb://<comp>/<shared>"[ READONLY][ VOLUME=<vol>] then
 * " NOPASSWORDREQ" or " USER=<user> PASSWORD=[ntml:]<pass>"; mask: the password as SMB_MASK. 0 = refused */
static int smb_startup(const SmbCfg *c, char *out, int size, int mask)
{
    char t[1400];
    if (!*c->shared) { strcpy(smb_err, "The shared volume/drawer is empty: nothing written."); return 0; }
    if (strchr(c->comp, '"') || strchr(c->shared, '"') || strchr(c->vol, '"') || strchr(c->user, '"') ||
        strchr(c->pass, '"')) {                                                         /* bug 3 */
        strcpy(smb_err, "A field contains '\"', which would end the quoted Startup line.");
        return 0;
    }
    snprintf(t, sizeof t, "smb://%s/%s", c->comp, c->shared);
    if (c->ro) strcat(t, " READONLY");
    if (*c->vol) snprintf(t + strlen(t), sizeof t - strlen(t), " VOLUME=%s", c->vol);
    if (c->nopass) strcat(t, " NOPASSWORDREQ");
    else snprintf(t + strlen(t), sizeof t - strlen(t), " USER=%s PASSWORD=%s%s", c->user, c->ntml ? "ntml:" : "",
                  mask ? SMB_MASK : c->pass);
    if ((int)strlen(t) >= size) { strcpy(smb_err, "The Startup line is too long."); return 0; }
    strcpy(out, t);
    return 1;
}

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

/* the 6 lines of the DOSDriver (LF ends, GlobVec always -1: its field is ghosted); NULL = refused, smb_err */
u8 *smb_build(const SmbCfg *c, u32 *len, int mask)
{
    char st[1024], *b;
    if (!number(c->stack, 1, 2147483647L)) { strcpy(smb_err, "The stack size is not a number."); return NULL; }   /* bug 4 */
    if (!number(c->prio, -128, 127)) { strcpy(smb_err, "The priority must be a number from -128 to 127."); return NULL; }
    if (!*c->activate) { strcpy(smb_err, "Activate is empty."); return NULL; }
    if (!smb_startup(c, st, sizeof st, mask)) return NULL;
    if (!(b = malloc(1400))) return NULL;
    *len = (u32)snprintf(b, 1400, "Handler = %s\nStackSize = %s\nPriority = %s\nGlobVec = -1\nActivate = %s\n"
                         "Startup = \"%s\"\n", c->handler, c->stack, c->prio, c->activate, st);
    return (u8 *)b;
}

/* UniPrefs addition (SMB2-GUI never reads a file): a DOSDriver read into c, on top of the defaults. Keys are
 * case-insensitive; the Startup words it does not know are counted in *unknown (never shown: they may hold the
 * password). Returns 0 when the file has no smb:// Startup line */
int smb_parse(SmbCfg *c, const u8 *b, u32 len, int *unknown)
{
    u32 i = 0;
    int got = 0;
    smb_defaults(c);
    *unknown = 0;
    while (i < len) {
        u32 s = i, n;
        char *line, *eq, *k, *v, *q;
        while (i < len && b[i] != '\n') i++;
        n = i - s;
        if (i < len) i++;
        if (!(line = malloc(n + 1))) return 0;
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
        if (ieq(k, "Handler", 8)) sset(c->handler, sizeof c->handler, v);
        else if (ieq(k, "StackSize", 10)) sset(c->stack, sizeof c->stack, v);
        else if (ieq(k, "Priority", 9)) sset(c->prio, sizeof c->prio, v);
        else if (ieq(k, "Activate", 9)) sset(c->activate, sizeof c->activate, v);
        else if (ieq(k, "Startup", 8) && ieq(v, "smb://", 6)) {
            char *w = strtok(v + 6, " \t"), *sl;
            got = 1;
            if (w) {
                if ((sl = strchr(w, '/')) != NULL) { *sl = 0; sset(c->shared, sizeof c->shared, sl + 1); }
                sset(c->comp, sizeof c->comp, w);
            }
            while ((w = strtok(NULL, " \t")) != NULL) {
                if (ieq(w, "READONLY", 9)) c->ro = 1;
                else if (ieq(w, "NOPASSWORDREQ", 14)) c->nopass = 1;
                else if (ieq(w, "VOLUME=", 7)) sset(c->vol, sizeof c->vol, w + 7);
                else if (ieq(w, "USER=", 5)) sset(c->user, sizeof c->user, w + 5);
                else if (ieq(w, "PASSWORD=", 9)) {
                    w += 9;
                    if (ieq(w, "ntml:", 5)) { c->ntml = 1; w += 5; }
                    sset(c->pass, sizeof c->pass, w);
                } else (*unknown)++;
            }
        }
        free(line);
    }
    if (c->nopass) { c->user[0] = 0; c->pass[0] = 0; }
    return got;
}

#ifdef AP_NO_GUI
/* host tests: the file from the dummy fields; and a file read then written again */
u8 *smb_test_build(const char *comp, const char *shared, const char *vol, const char *user, const char *pass,
                   int ro, int nopass, int ntml, u32 *len, int mask)
{
    SmbCfg c;
    smb_defaults(&c);
    sset(c.comp, sizeof c.comp, comp); sset(c.shared, sizeof c.shared, shared); sset(c.vol, sizeof c.vol, vol);
    sset(c.user, sizeof c.user, user); sset(c.pass, sizeof c.pass, pass);
    c.ro = ro; c.nopass = nopass; c.ntml = ntml;
    return smb_build(&c, len, mask);
}

u8 *smb_test_rebuild(const u8 *b, u32 len, u32 *olen, int *unknown)
{
    SmbCfg c;
    if (!smb_parse(&c, b, len, unknown)) return NULL;
    return smb_build(&c, olen, 0);
}
#endif

#ifndef AP_NO_GUI
#include <dos/dostags.h>

static SmbCfg cur, snap, start;
static int built;
static Object *s_handler, *s_stack, *s_prio, *s_globvec, *s_act, *s_comp, *s_shared, *s_vol, *k_ro, *k_nopass,
              *k_ntml, *s_user, *s_pass, *s_pass2, *lst;

static void gs(Object *o, char *d, int size)
{
    LONG v = 0;
    get(o, MUIA_String_Contents, &v);
    sset(d, size, v ? (char *)v : "");
}

static int gv(Object *o)
{
    LONG v = 0;
    get(o, MUIA_Selected, &v);
    return v != 0;
}

static void collect(void)
{
    if (!built) return;
    gs(s_handler, cur.handler, sizeof cur.handler);
    gs(s_stack, cur.stack, sizeof cur.stack);
    gs(s_prio, cur.prio, sizeof cur.prio);
    gs(s_act, cur.activate, sizeof cur.activate);
    gs(s_comp, cur.comp, sizeof cur.comp);
    gs(s_shared, cur.shared, sizeof cur.shared);
    gs(s_vol, cur.vol, sizeof cur.vol);
    cur.ro = gv(k_ro);
    cur.nopass = gv(k_nopass);
    cur.ntml = gv(k_ntml);
    gs(s_user, cur.user, sizeof cur.user);
    gs(s_pass2, cur.pass, sizeof cur.pass);
}

/* the preview: the Event logger shows the file's 6 lines, the password masked */
static void preview(void)
{
    u8 *b;
    u32 l, i, s;
    if (!lst) return;
    DoMethod(lst, MUIM_List_Clear);
    if (!(b = smb_build(&cur, &l, 1))) { DoMethod(lst, MUIM_List_InsertSingle, (ULONG)smb_err, MUIV_List_Insert_Bottom); return; }
    for (i = s = 0; i < l; i++)
        if (b[i] == '\n') {
            b[i] = 0;
            DoMethod(lst, MUIM_List_InsertSingle, (ULONG)(b + s), MUIV_List_Insert_Bottom);
            s = i + 1;
        }
    free(b);
}

/* ghosting: GlobVec and the "ntml:" field always; Username and password with No password */
static void ghost(void)
{
    nnset(s_pass, MUIA_String_Contents, (ULONG)(cur.ntml ? "ntml:" : ""));
    set(s_user, MUIA_Disabled, cur.nopass);
    set(s_pass2, MUIA_Disabled, cur.nopass);
}

static void show(void)
{
    nnset(s_handler, MUIA_String_Contents, (ULONG)cur.handler);
    nnset(s_stack, MUIA_String_Contents, (ULONG)cur.stack);
    nnset(s_prio, MUIA_String_Contents, (ULONG)cur.prio);
    nnset(s_act, MUIA_String_Contents, (ULONG)cur.activate);
    nnset(s_comp, MUIA_String_Contents, (ULONG)cur.comp);
    nnset(s_shared, MUIA_String_Contents, (ULONG)cur.shared);
    nnset(s_vol, MUIA_String_Contents, (ULONG)cur.vol);
    nnset(k_ro, MUIA_Selected, cur.ro);
    nnset(k_nopass, MUIA_Selected, cur.nopass);
    nnset(k_ntml, MUIA_Selected, cur.ntml);
    nnset(s_user, MUIA_String_Contents, (ULONG)cur.user);
    nnset(s_pass2, MUIA_String_Contents, (ULONG)cur.pass);
    ghost();
    preview();
}

HOOK(gad_func)
{
    (void)h; (void)o; (void)args;
    collect();
    ghost();
    preview();
    return 0;
}
HOOKDEF(gad_hook, gad_func);

static int pending(Page *p) { (void)p; if (!built) return 0; collect(); return memcmp(&cur, &snap, sizeof cur) != 0; }

static const char *write_file(const char *path)
{
    static char m[300];
    u8 *b;
    u32 l;
    BPTR f;
    LONG w;
    if (!(b = smb_build(&cur, &l, 0))) { snprintf(m, sizeof m, "%s", smb_err); return m; }
    if (!(f = Open((STRPTR)path, MODE_NEWFILE))) {
        memset(b, 0, l);
        free(b);
        snprintf(m, sizeof m, "Cannot write %s (error %ld).", path, (long)IoErr());
        return m;
    }
    w = Write(f, b, (LONG)l);
    memset(b, 0, l);                                   /* the password does not stay in free memory */
    free(b);
    if (!Close(f) || w != (LONG)l) { snprintf(m, sizeof m, "Write failed on %s (error %ld).", path, (long)IoErr()); return m; }
    return NULL;
}

/* Save (Save Dosdriver): only a new SYS:Storage/DOSDrivers/SMB2, as the original; no icon (PB_SAVEONLY) */
static const char *write_smb(Page *p, int archive)
{
    const char *e;
    (void)archive;
    if (!pending(p)) return NULL;
    if (io_exists(SMB_PATH))
        return "A SMB2 dosdriver already exist in sys:storage/dosdrivers/\nPlease to rename it or delete it.";
    if ((e = write_file(SMB_PATH)) != NULL) return e;
    snap = cur;
    return NULL;
}

static int load_file(const char *path)
{
    u8 *b = NULL;
    u32 len = 0;
    int unk = 0, ok;
    SmbCfg n;
    if (!io_load(path, &b, &len)) return 0;
    ok = smb_parse(&n, b, len, &unk);
    memset(b, 0, len);
    free(b);
    if (!ok) return 0;
    cur = n;
    memset(&n, 0, sizeof n);
    show();
    if (unk) DoMethod(lst, MUIM_List_InsertSingle, (ULONG)"Note: unknown Startup words were dropped.", MUIV_List_Insert_Bottom);
    return 1;
}

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    (void)p;
    collect();
    switch ((int)(LONG)h->h_Data) {
    case 0: return load_file(path) ? 0 : 1;            /* Open... (UniPrefs addition) */
    case 1: return write_file(path) ? 1 : 0;           /* Save As... (UniPrefs addition) */
    case 2: smb_defaults(&cur); show(); return 0;      /* Reset To Defaults: GUI.xml's values */
    case 3: return load_file(SMB_PATH) ? 0 : 1;        /* Last Saved (UniPrefs addition) */
    case 4: cur = start; show(); return 0;             /* Restore: as at start */
    }
    return 1;
}
static struct Hook fileop_hook[5];

HOOK(mount_func)
{
    BPTR in, out;
    (void)h; (void)o; (void)args;
    if (!io_exists(SMB_PATH)) {
        MUI_Request(app, win, 0, (STRPTR)"SMB2-GUI", (STRPTR)"Ok", (STRPTR)"%s",
                    (ULONG)"SMB2 dosdriver not fount in sys:storage/dosdrivers/\nYou must save it before mount it.");
        return 0;
    }
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    out = Open((STRPTR)"NIL:", MODE_NEWFILE);
    if (SystemTags((STRPTR)"mount SMB2:", SYS_Input, in, SYS_Output, out, SYS_Asynch, TRUE, TAG_DONE) == -1) {
        if (in) Close(in);
        if (out) Close(out);
    }
    return 0;
}
HOOKDEF(mount_hook, mount_func);

static Object *str(const char *accept, Object **store)
{
    *store = StringObject, StringFrame, MUIA_String_MaxLen, 255, MUIA_CycleChain, 1,
        accept ? MUIA_String_Accept : TAG_IGNORE, (ULONG)accept, End;
    if (*store) DoMethod(*store, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&gad_hook);
    return *store;
}

static Object *chk(const char *label, Object **store)
{
    *store = MUI_MakeObject(MUIO_Checkmark, (ULONG)label);
    if (*store) DoMethod(*store, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&gad_hook);
    return HGroup, Child, *store, Child, LLabel1(label), End;
}

static Object *page(Page *p)
{
    Object *g, *b_mount;
    int i;
    p->wintitle = "SMB2-GUI 1.0";
    p->buttons = PB_SAVEONLY;
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;

    g = VGroup,
        Child, ColGroup(2),
            Child, LLabel2("Handler:"), Child, str(NULL, &s_handler),
            Child, LLabel2("Stacksize:"), Child, str("0123456789", &s_stack),
            Child, LLabel2("Priority:"), Child, str("-0123456789", &s_prio),
            Child, LLabel2("GlobVec:"), Child, str("-0123456789", &s_globvec),
            Child, LLabel2("Activate:"), Child, str("01", &s_act),
            End,
        Child, HGroup, Child, LLabel2("Computer name:"), Child, str(NULL, &s_comp), End,
        Child, HGroup, Child, LLabel2("Shared volume/drawer:"), Child, str(NULL, &s_shared), End,
        Child, HGroup, Child, LLabel2("AmigaDOS volume name:"), Child, str(NULL, &s_vol), End,
        Child, HGroup,
            Child, chk("Read only", &k_ro),
            Child, chk("No password", &k_nopass),
            Child, chk("Write the scripted password in NTML", &k_ntml),
            Child, HSpace(0),
            End,
        Child, ColGroup(2), Child, Label2("Username:"), Child, str(NULL, &s_user), End,
        Child, ColGroup(3), Child, Label2("Password:"), Child, str(NULL, &s_pass), Child, str(NULL, &s_pass2), End,
        Child, HGroup, Child, b_mount = SimpleButton("Mount"), Child, HSpace(0), End,
        Child, VGroup, GroupFrameT("Event logger"),
            Child, ListviewObject, MUIA_Listview_Input, FALSE,
                MUIA_Listview_List, lst = ListObject, ReadListFrame, MUIA_Background, MUII_ReadListBack,
                    MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                    MUIA_List_DestructHook, MUIV_List_DestructHook_String,
                    End,
                End,
            End,
        End;
    built = g != NULL;
    if (!built) return NULL;
    set(s_globvec, MUIA_Disabled, TRUE);
    set(s_pass, MUIA_Disabled, TRUE);
    nnset(s_globvec, MUIA_String_Contents, (ULONG)"-1");
    set(b_mount, MUIA_ShortHelp, (ULONG)"Mount SMB2 dosdriver from sys:storage/dosdrivers/");
    DoMethod(b_mount, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&mount_hook);
    smb_defaults(&cur);                         /* the original never reads the file: the XML defaults */
    start = snap = cur;
    show();
    return g;
}

static void ex(void)
{
    built = 0;
    lst = NULL;
    memset(&cur, 0, sizeof cur);                /* the password */
    memset(&snap, 0, sizeof snap);
    memset(&start, 0, sizeof start);
}
#endif

static const Module mod = {
    .name = "SMB2", .title = "SMB shares", .version = "0.3", .kind = MK_ACTION, .editor = "SYS:Prefs/Network/SMB2-GUI",
    .categories = AP_CATEGORY_NETWORK, .mflags = MF_NOICON,
    .page = PAGE(page), .wintitle = "SMB2-GUI 1.0", .exit = EXIT(ex),
    .write = WRITE(write_smb),
};

AP_INFO("Renaud Schweingruber",
        "SMB2-GUI 1.0 (Yannick Buchy)",
        "An SMB2 network share mounted with smb2-handler: writes its DOSDriver (SYS:Storage/DOSDrivers/SMB2) and mounts it.")
AP_MODULE(mod, SMB2, "0.3 (25.11.2026)")

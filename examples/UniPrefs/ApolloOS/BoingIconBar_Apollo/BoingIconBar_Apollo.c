/* BoingIconBar_Apollo - the docks of BoingIconBar (ENV:Iconbar.prefs, a text file), as the ApolloOS editor
 * SYS:Prefs/BoingIconBar "BIB 2.0 (14.05.2012)" edits them (AROS sources, git 6230dc2a,
 * workbench/prefs/boingiconbar; docs/boingiconbar-apollo-spec-2026-11-25.md).
 *
 * File: "BOING_PREFS\n", then per dock ";<name>\n" and one "<path>\n" per program (prefs.c:267-288).
 * At start ENV: is read, else ENVARC:, else the defaults (no dock) (prefseditor.c:71-80). Use writes ENV:,
 * Save ENV: then ENVARC: (prefseditor.c:411-442); Test writes ENV: and Revert (Reset) puts the start state back.
 * The CLI [FROM] USE|SAVE is the editor's own (prefs.c:292-347). BoingIconBar watches ENV:Iconbar.prefs and
 * reloads at once (workbench/tools/BoingIconBar/iconbar.c:249-263).
 * Not copied (bugs, see the spec): Import merging into the docks shown, a program line before any dock written
 * before the first dock, docks or programs past the arrays, names past their buffers.
 */
#include "kit.h"

#ifndef AP_NO_GUI
#include <workbench/workbench.h>
#define __NOLIBBASE__
#include <proto/icon.h>
#define CATALOG "System/Prefs/BoingIconBar.catalog"   /* locale.c:12, numbers from catalogs/boingiconbar.cd */
#define T(id, s) TR(id, s)
#define PW_CAT "System/Classes/Zune/PrefsWindow.catalog"   /* the Test button (prefswindow.c:87) */
#else
#define T(id, s) (s)
#endif

#define BIB_DOCKS  10        /* prefs.h:131-134 */
#define BIB_PROGS  20
#define BIB_PATH   300
#define BIB_NAME   50
#define BIB_ENV    "ENV:Iconbar.prefs"      /* prefs.c:180-181 */
#define BIB_ARC    "ENVARC:Iconbar.prefs"

typedef struct { char name[BIB_NAME]; char prog[BIB_PROGS][BIB_PATH]; } BibDock;
static BibDock bib[BIB_DOCKS];

static void cpy(char *d, const char *s, int n)   /* a bounded strcpy */
{
    int i;
    for (i = 0; i < n - 1 && s[i]; i++) d[i] = s[i];
    d[i] = 0;
}

static int bib_ndocks(void)
{
    int n = 0;
    while (n < BIB_DOCKS && bib[n].name[0]) n++;
    return n;
}
static int bib_nprogs(int d)
{
    int n = 0;
    while (n < BIB_PROGS && bib[d].prog[n][0]) n++;
    return n;
}

/* Prefs_ImportFH (prefs.c:205-263): lines as FGets gives them (499 bytes at most, '\n' removed); the first must
 * begin with BOING_PREFS (else the file is refused, nothing changes); ';' starts a dock, any other line is a
 * program of the last dock. The docks shown end at the first empty name, the programs at the first empty line. */
static int bib_parse(const u8 *b, u32 len, BibDock *out)
{
    u32 i = 0;
    int line = 0, dock = -1, prog = 0;
    char buf[500];
    memset(out, 0, sizeof(BibDock) * BIB_DOCKS);
    while (i < len) {
        int n = 0;
        while (i < len && n < (int)sizeof(buf) - 1) {
            buf[n++] = (char)b[i++];
            if (buf[n - 1] == '\n') break;
        }
        buf[n] = 0;
        if (n && buf[n - 1] == '\n') buf[--n] = 0;
        if (line == 0) {
            if (strncmp(buf, "BOING_PREFS", 11)) return 0;
        } else if (buf[0] == ';') {
            if (dock + 1 < BIB_DOCKS) {          /* bug 2: no 11th dock */
                dock++;
                cpy(out[dock].name, buf + 1, BIB_NAME);
                prog = 0;
            } else dock = BIB_DOCKS;             /* the programs of a dropped dock are dropped too */
        } else if (dock >= 0 && dock < BIB_DOCKS && prog < BIB_PROGS) {   /* bug 1, bug 2 */
            cpy(out[dock].prog[prog], buf, BIB_PATH);
            prog++;
        }
        line++;
    }
    return 1;
}

/* Prefs_ExportFH (prefs.c:267-288) */
static u8 *bib_build(u32 *len)
{
    int d, k, nd = bib_ndocks();
    u32 n = 12, o;
    u8 *b;
    for (d = 0; d < nd; d++) {
        n += strlen(bib[d].name) + 2;
        for (k = 0; k < bib_nprogs(d); k++) n += strlen(bib[d].prog[k]) + 1;
    }
    if (!(b = malloc(n + 1))) return NULL;
    memcpy(b, "BOING_PREFS\n", 12);
    o = 12;
    for (d = 0; d < nd; d++) {
        o += snprintf((char *)b + o, n + 1 - o, ";%s\n", bib[d].name);
        for (k = 0; k < bib_nprogs(d); k++) o += snprintf((char *)b + o, n + 1 - o, "%s\n", bib[d].prog[k]);
    }
    *len = o;
    return b;
}

/* host tests */
int apbib_load(const u8 *b, u32 len)          /* a refused file changes nothing */
{
    BibDock *t = malloc(sizeof(bib));
    int ok = t && bib_parse(b, len, t);
    if (ok) memcpy(bib, t, sizeof(bib));
    free(t);
    return ok;
}
u8 *apbib_save(u32 *len) { return bib_build(len); }
void apbib_defaults(void) { memset(bib, 0, sizeof(bib)); }            /* Prefs_Default, prefs.c:351-358 */
int apbib_docks(void) { return bib_ndocks(); }
int apbib_progs(int d) { return d >= 0 && d < bib_ndocks() ? bib_nprogs(d) : -1; }
const char *apbib_name(int d, int p) { return p < 0 ? bib[d].name : bib[d].prog[p]; }

static int bib_read_file(const char *path)
{
    u8 *b = NULL;
    u32 l = 0;
    int ok;
    if (!io_load(path, &b, &l)) return 0;
    ok = apbib_load(b, l);
    free(b);
    return ok;
}

/* a whole file as Open(MODE_NEWFILE) + FPuts write it (prefs.c:322-344; prefseditor.c:337-367 also makes the
 * missing drawers) */
static int bib_write_file(const char *path)
{
    u32 l = 0;
    u8 *b = bib_build(&l);
    int ok = 0;
    if (!b) return 0;
#ifdef AP_NO_GUI
    ok = io_save(path, b, l);
#else
    {
        BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
        if (fh) {
            ok = Write(fh, b, l) == (LONG)l;
            if (!Close(fh)) ok = 0;
        }
    }
#endif
    free(b);
    return ok;
}

/* BoingIconBar [FROM] USE|SAVE (args.c:374, main.c:60-63, Prefs_HandleArgs prefs.c:292-347): FROM, else ENV:, else
 * ENVARC:, else the defaults with a message; USE and SAVE write ENV:, SAVE then ENVARC:. The return code is always
 * 0 (main.c:103). FROM alone: the window opens and FROM is not read (main.c:64-96). */
static int bib_cli(const char *from, int save, char *msg, int msglen)
{
    if (save == 2) return -1;
    msg[0] = 0;
    apbib_defaults();
    if (from) {
        if (!bib_read_file(from)) { snprintf(msg, msglen, "Can't read from input file"); return 0; }
    } else if (!bib_read_file(BIB_ENV) && !bib_read_file(BIB_ARC)) {
        snprintf(msg, msglen, "Can't read from file " BIB_ARC ".\nUsing default values.");
        apbib_defaults();
    }
    if (!bib_write_file(BIB_ENV)) snprintf(msg + strlen(msg), msglen - strlen(msg), "%sCant' open " BIB_ENV " for writing.",
                                           msg[0] ? "\n" : "");
    if (save == 1 && !bib_write_file(BIB_ARC))
        snprintf(msg + strlen(msg), msglen - strlen(msg), "%sCant' open " BIB_ARC " for writing.", msg[0] ? "\n" : "");
    return 0;
}

#ifndef AP_NO_GUI

static Object *lv_dock, *l_dock, *l_prog, *s_name, *b_adddock, *b_deldock, *b_addprog, *b_delprog, *b_test;
static BibDock start[BIB_DOCKS];      /* at start-up or as last written: Revert, pending */
static int tested, env_had;
static u8 *env_old;
static u32 env_oldlen;

static void show_progs(void)
{
    LONG d = MUIV_List_Active_Off;
    int k;
    get(l_dock, MUIA_List_Active, &d);
    set(l_prog, MUIA_List_Quiet, TRUE);
    DoMethod(l_prog, MUIM_List_Clear);
    if (d >= 0 && d < bib_ndocks())
        for (k = 0; k < bib_nprogs(d); k++)
            DoMethod(l_prog, MUIM_List_InsertSingle, (ULONG)bib[d].prog[k], MUIV_List_Insert_Bottom);
    set(l_prog, MUIA_List_Quiet, FALSE);
    set(b_deldock, MUIA_Disabled, d < 0);       /* change_dock_func, bibeditor.c:139-162 */
    set(b_addprog, MUIA_Disabled, d < 0);
    set(b_delprog, MUIA_Disabled, TRUE);
}

/* BibPrefs2Gadgets (bibeditor.c:437-453): the docks, the first one chosen */
static void show_all(void)
{
    int d;
    DoMethod(l_dock, MUIM_List_Clear);
    DoMethod(l_prog, MUIM_List_Clear);
    for (d = 0; d < bib_ndocks(); d++)
        DoMethod(l_dock, MUIM_List_InsertSingle, (ULONG)bib[d].name, MUIV_List_Insert_Bottom);
    set(l_dock, MUIA_List_Active, 0);
    show_progs();
}

HOOK(dock_func) { (void)h; (void)o; (void)args; show_progs(); return 0; }
HOOKDEF(dock_hook, dock_func);

HOOK(prog_func)                       /* change_program_func, bibeditor.c:267-290 */
{
    LONG a = MUIV_List_Active_Off;
    (void)h; (void)o; (void)args;
    get(l_prog, MUIA_List_Active, &a);
    set(b_delprog, MUIA_Disabled, a < 0);
    return 0;
}
HOOKDEF(prog_hook, prog_func);

/* add_dock_func (bibeditor.c:44-76): a name given, fewer than 9 docks: added at the bottom and chosen */
HOOK(adddock_func)
{
    char *s = NULL;
    int n = bib_ndocks();
    (void)h; (void)o; (void)args;
    get(s_name, MUIA_String_Contents, &s);
    if (!s || !*s || n >= BIB_DOCKS - 1) return 0;
    memset(&bib[n], 0, sizeof(bib[n]));
    cpy(bib[n].name, s, BIB_NAME);
    DoMethod(l_dock, MUIM_List_InsertSingle, (ULONG)bib[n].name, MUIV_List_Insert_Bottom);
    set(l_dock, MUIA_List_Active, MUIV_List_Active_Bottom);
    return 0;
}
HOOKDEF(adddock_hook, adddock_func);

/* del_dock_func (bibeditor.c:78-120): the chosen dock removed */
HOOK(deldock_func)
{
    LONG d = MUIV_List_Active_Off;
    int n = bib_ndocks();
    (void)h; (void)o; (void)args;
    get(l_dock, MUIA_List_Active, &d);
    if (d < 0 || d >= n) return 0;
    memmove(&bib[d], &bib[d + 1], (BIB_DOCKS - d - 1) * sizeof(BibDock));
    memset(&bib[BIB_DOCKS - 1], 0, sizeof(BibDock));
    DoMethod(l_dock, MUIM_List_Remove, d);
    show_all();
    if (d < bib_ndocks()) set(l_dock, MUIA_List_Active, d);
    return 0;
}
HOOKDEF(deldock_hook, deldock_func);

/* add_program_func (bibeditor.c:168-224, AllocExpandPath 458-480): ASL from SYS:, drawer + file, a relative
 * path made absolute; fewer than 20 programs */
HOOK(addprog_func)
{
    LONG d = MUIV_List_Active_Off;
    struct FileRequester *fr;
    int n;
    (void)h; (void)o; (void)args;
    get(l_dock, MUIA_List_Active, &d);
    if (d < 0 || d >= bib_ndocks() || (n = bib_nprogs(d)) >= BIB_PROGS) return 0;
    if (!(fr = MUI_AllocAslRequestTags(ASL_FileRequest, TAG_DONE))) return 0;
    if (MUI_AslRequestTags(fr, ASLFR_Window, (ULONG)_window(win), ASLFR_TitleText, (ULONG)T(8, "Add program"),
                           ASLFR_DoPatterns, TRUE, ASLFR_RejectIcons, TRUE, ASLFR_InitialDrawer, (ULONG)"SYS:",
                           TAG_DONE)) {
        char p[BIB_PATH];
        cpy(p, (char *)fr->fr_Drawer, sizeof(p));
        if (fr->fr_File && fr->fr_File[0]) AddPart((STRPTR)p, fr->fr_File, sizeof(p));
        if (!strchr(p, ':')) {
            BPTR l = Lock((STRPTR)p, ACCESS_READ);
            if (l) { NameFromLock(l, (STRPTR)p, sizeof(p)); UnLock(l); }
        }
        cpy(bib[d].prog[n], p, BIB_PATH);
        DoMethod(l_prog, MUIM_List_InsertSingle, (ULONG)bib[d].prog[n], MUIV_List_Insert_Bottom);
    }
    MUI_FreeAslRequest(fr);
    return 0;
}
HOOKDEF(addprog_hook, addprog_func);

/* del_program_func (bibeditor.c:226-265) */
HOOK(delprog_func)
{
    LONG d = MUIV_List_Active_Off, a = MUIV_List_Active_Off;
    int n;
    (void)h; (void)o; (void)args;
    get(l_dock, MUIA_List_Active, &d);
    get(l_prog, MUIA_List_Active, &a);
    if (d < 0 || d >= bib_ndocks() || a < 0 || a >= (n = bib_nprogs(d))) return 0;
    memmove(bib[d].prog[a], bib[d].prog[a + 1], (BIB_PROGS - a - 1) * BIB_PATH);
    bib[d].prog[BIB_PROGS - 1][0] = 0;
    show_progs();
    return 0;
}
HOOKDEF(delprog_hook, delprog_func);

/* Test (prefseditor.c:369-383): ENV: now; Revert (Reset) puts the start state back in ENV: */
HOOK(test_func)
{
    (void)h; (void)o; (void)args;
    if (!tested) { env_had = io_load(BIB_ENV, &env_old, &env_oldlen); tested = 1; }
    bib_write_file(BIB_ENV);
    return 0;
}
HOOKDEF(test_hook, test_func);

static int pending(Page *p) { (void)p; return tested || memcmp(bib, start, sizeof(bib)) != 0; }

static void icon_for(const char *path)    /* Export with Icon (systemprefswindow.c:498-513) */
{
    struct Library *IconBase = OpenLibrary((STRPTR)"icon.library", 36);
    struct DiskObject *dob;
    if (!IconBase) return;
    if ((dob = GetDiskObject((STRPTR)"ENVARC:sys/def_Pref")) != NULL) {
        STRPTR otool = dob->do_DefaultTool, *otypes = dob->do_ToolTypes;
        static STRPTR types[] = { (STRPTR)"ACTION=USE", NULL };
        dob->do_DefaultTool = (STRPTR)"SYS:Prefs/BoingIconBar";   /* MUIA_PrefsEditor_IconTool, bibeditor.c:305 */
        dob->do_ToolTypes = types;
        PutDiskObject((STRPTR)path, dob);
        dob->do_DefaultTool = otool;
        dob->do_ToolTypes = otypes;
        FreeDiskObject(dob);
    }
    CloseLibrary(IconBase);
}

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    switch ((int)(LONG)h->h_Data) {
    case 0:                                        /* Import...: the docks replaced (bug 3) */
        if (!bib_read_file(path)) return 1;
        break;
    case 1:                                        /* Export... */
        if (!bib_write_file(path)) return 1;
        if (p->icons) { icon_for(path); return 2; }
        return 0;
    case 2:                                        /* Reset to Defaults */
        apbib_defaults();
        break;
    case 4:                                        /* Revert (and Cancel): the start state, ENV: as it was */
        memcpy(bib, start, sizeof(bib));
        if (tested) {
            bib_write_file(BIB_ENV);
            tested = 0;
            free(env_old);
            env_old = NULL;
        }
        break;
    default:
        return 1;
    }
    show_all();
    return 0;
}
static struct Hook fileop_hook[5];

static Object *page(Page *p)
{
    Object *g;
    int i;
    p->wintitle = T(2, "BoingIconBar Preferences");
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        if (i != 3) p->fileop[i] = &fileop_hook[i];      /* no Last Saved in the AROS editors */
    }
    p->pending = pending;
    /* bibeditor.c:300-350: two columns: Dock list | Programs list; name + Add/Delete | Add/Del program */
    g = VGroup,
        Child, ColGroup(2),
            Child, VGroup,
                Child, TextObject, MUIA_Text_Contents, (ULONG)T(3, "\33cDock"), End,
                Child, lv_dock = ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, l_dock = ListObject,
                    InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                    MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                End,
            Child, VGroup,
                Child, TextObject, MUIA_Text_Contents, (ULONG)T(7, "\33cPrograms"), End,
                Child, ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, l_prog = ListObject,
                    InputListFrame, MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                    MUIA_List_DestructHook, MUIV_List_DestructHook_String, End, End,
                End,
            Child, VGroup,
                Child, s_name = StringObject, StringFrame, MUIA_String_AdvanceOnCR, TRUE, MUIA_String_MaxLen, BIB_NAME,
                    MUIA_CycleChain, 1, End,
                Child, HGroup,
                    Child, b_adddock = SimpleButton(T(4, "Add")),
                    Child, b_deldock = SimpleButton(T(5, "Delete")),
                    End,
                End,
            Child, VGroup,
                Child, HVSpace,
                Child, HGroup,
                    Child, b_addprog = SimpleButton(T(8, "Add program")),
                    Child, b_delprog = SimpleButton(T(9, "Del program")),
                    End,
                End,
            End,
        Child, HGroup, Child, b_test = SimpleButton(cat_str(PW_CAT, 0, "_Test")), Child, HVSpace, End,
        End;
    if (!g) return NULL;
    DoMethod(l_dock, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&dock_hook);
    DoMethod(l_prog, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&prog_hook);
    DoMethod(b_adddock, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&adddock_hook);
    DoMethod(b_deldock, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&deldock_hook);
    DoMethod(b_addprog, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&addprog_hook);
    DoMethod(b_delprog, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&delprog_hook);
    DoMethod(b_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    return g;
}

/* the start: ENV:, else ENVARC:, else the defaults (prefseditor.c:71-80) */
static void after(Page *p)
{
    (void)p;
    if (!l_dock) return;
    apbib_defaults();
    if (!bib_read_file(BIB_ENV) && !bib_read_file(BIB_ARC)) apbib_defaults();
    memcpy(start, bib, sizeof(bib));
    show_all();
}

/* Use: ENV:; Save: ENV: then ENVARC:, a failure stops (prefseditor.c:411-442) */
static const char *write_bib(Page *p, int archive)
{
    static char err[120];
    if (!l_dock || (!p->shown && !pending(p))) return NULL;
    if (!bib_write_file(BIB_ENV) || (archive && !bib_write_file(BIB_ARC))) {
        snprintf(err, sizeof(err), "Cannot write %s", archive ? BIB_ARC : BIB_ENV);
        return err;
    }
    memcpy(start, bib, sizeof(bib));
    tested = 0;
    free(env_old);
    env_old = NULL;
    (void)env_had;
    return NULL;
}

static void ex(void)
{
    lv_dock = l_dock = l_prog = s_name = b_adddock = b_deldock = b_addprog = b_delprog = b_test = NULL;
    free(env_old);
    env_old = NULL;
    tested = 0;
}

#endif

static const Module mod = {
    .name = "BoingIconBar_Apollo", .title = "BoingIconBar", .version = "0.1", .kind = MK_ACTION,
    .editor = "SYS:Prefs/BoingIconBar", .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "BoingIconBar Preferences", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_bib),
    .mflags = MF_EXT, .cli = bib_cli,
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS BoingIconBar 2.0",
           "The docks of BoingIconBar and the programs in each (ENV:Iconbar.prefs), as the ApolloOS editor edits them.",
           "ApolloOS")
AP_MODULE(mod, BoingIconBar_Apollo, "0.1 (25.11.2026)")

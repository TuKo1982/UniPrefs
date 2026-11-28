/* Appearance_Apollo - the theme and the compositor, as the ApolloOS editor SYS:Prefs/Appearance
 * "Appearance 1.1 (12.6.2017)" sets them (AROS sources, git 6230dc2a, workbench/prefs/appearance;
 * docs/appearance-apollo-spec-2026-11-25.md).
 *
 * Files (three variables, no IFF):
 *   SYS/theme.var         "THEMES:<theme>" without a newline; absent = theming off (appearanceeditor.c:521-585)
 *   Zune/usethemeprefs    "True" when "Override Zune configuration" is on, else deleted
 *   SYS/compositor.prefs  "ABOVE[ BELOW][ LEFT][ RIGHT][ ALPHA]" when composition is on, else deleted
 * The themes are the drawers of THEMES: (ExAll order, appearanceeditor.c:177-230). Only Save exists (Use and Test
 * are ghosted, appearanceeditor.c:238-239): ENV: and ENVARC:. Nothing is applied at once: the Startup-Sequence
 * reads them at the next boot (workbench/s/Startup-Sequence:58-62, 94-102).
 * Not copied (bugs, see the spec): the compositor variables deleted each time the editor opens, Reset to Defaults
 * never choosing the default theme, the compositor settings lost when theming is off, Import of an unreadable
 * file switching theming off, Export deleting variables, a theme chosen by the first name that is a prefix.
 */
#include "kit.h"

#ifndef AP_NO_GUI
#include <workbench/workbench.h>
#define __NOLIBBASE__
#include <proto/icon.h>
#define CATALOG "System/Prefs/Appearance.catalog"   /* locale.c:12, numbers from catalogs/appearance.cd */
#define T(id, s) TR(id, s)
#else
#define T(id, s) (s)
#endif

/* compositor flags, the ReadArgs template order (appearanceeditor.c:60-70) */
#define AC_ABOVE 1
#define AC_BELOW 2
#define AC_LEFT  4
#define AC_RIGHT 8
#define AC_ALPHA 16
static const char *const ac_kw[5] = { "ABOVE", "BELOW", "LEFT", "RIGHT", "ALPHA" };

static int ci_ncmp(const char *a, const char *b, int n)
{
    for (; n > 0; n--, a++, b++) {
        int x = (*a >= 'a' && *a <= 'z') ? *a - 32 : *a, y = (*b >= 'a' && *b <= 'z') ? *b - 32 : *b;
        if (x != y) return 1;
    }
    return 0;
}

/* the variable as ReadArgs("ABOVE/S,BELOW/S,LEFT/S,RIGHT/S,ALPHA/S") takes it (appearanceeditor.c:491-517): words
 * separated by blanks, each one of the keywords (any case), ';' ends the line; anything else refuses the whole line
 * (the settings stay); 1 = read */
int apap_comp_parse(const char *s, int *flags)
{
    int f = 0;
    while (*s && *s != '\n' && *s != ';') {
        const char *w;
        int n, k;
        if (*s == ' ' || *s == '\t') { s++; continue; }
        for (w = s, n = 0; s[n] && s[n] != ' ' && s[n] != '\t' && s[n] != '\n' && s[n] != ';'; n++) ;
        for (k = 0; k < 5; k++)
            if ((int)strlen(ac_kw[k]) == n && !ci_ncmp(w, ac_kw[k], n)) break;
        if (k == 5) return 0;
        f |= 1 << k;
        s += n;
    }
    *flags = f;
    return 1;
}

/* the variable as ExportFH writes it (appearanceeditor.c:589-617): ABOVE first, always */
void apap_comp_text(int flags, char *buf, int len)
{
    int k, o = snprintf(buf, len, "ABOVE");
    for (k = 1; k < 5 && o < len; k++)
        if (flags & (1 << k)) o += snprintf(buf + o, len - o, " %s", ac_kw[k]);
}

/* the theme a theme.var line names: its FilePart (appearanceeditor.c:469-471), up to the end of the line */
void apap_theme_name(const char *line, char *out, int len)
{
    const char *p = line, *q;
    int n;
    for (q = line; *q && *q != '\n'; q++) if (*q == ':' || *q == '/') p = q + 1;
    n = (int)(q - p);
    if (n > len - 1) n = len - 1;
    memcpy(out, p, n);
    out[n] = 0;
}

/* the index of name in names (exact, bug 6), or -1 */
int apap_theme_find(const char *const *names, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) if (!strcmp(names[i], name)) return i;
    return -1;
}

/* Appearance USE|SAVE: nothing is done (main.c:40-43, Prefs_HandleArgs commented out), RC 0; FROM alone: the
 * window opens, FROM unused */
static int ap_cli(const char *from, int save, char *msg, int msglen)
{
    (void)from; (void)msglen;
    msg[0] = 0;
    return save == 2 ? -1 : 0;
}

#ifndef AP_NO_GUI

#define AP_MAXTH 64
#define V_THEME  "SYS/theme.var"            /* appearanceeditor.c:55-58 */
#define V_COMP   "SYS/compositor.prefs"
#define V_ZUNE   "Zune/usethemeprefs"
#define F_DEF    "SYS:Prefs/Presets/theme.default"

static char th_name[AP_MAXTH][108];
static const char *th_list[AP_MAXTH + 2];
static int th_n;
static char th_def[108];
typedef struct { int enable, theme, zune, comp; } ApState;
static ApState cur, start;
static Object *c_enable, *cy_theme, *c_zune, *c_comp[5];

/* the first line of a file, 0 = no file */
static int line_of(const char *path, char *buf, int len)
{
    BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
    if (!fh) return 0;
    buf[0] = 0;
    FGets(fh, (STRPTR)buf, len);
    Close(fh);
    return 1;
}

/* a global variable as AROS GetVar reads it: ENV:, else ENVARC: (rom/dos/getvar.c:185-196), first line */
static int getvar_aros(const char *name, char *buf, int len)
{
    char p[160];
    char *n;
    snprintf(p, sizeof(p), "ENV:%s", name);
    if (!line_of(p, buf, len)) {
        snprintf(p, sizeof(p), "ENVARC:%s", name);
        if (!line_of(p, buf, len)) return 0;
    }
    if ((n = strchr(buf, '\n')) != NULL) *n = 0;
    return 1;
}

/* Open MODE_NEWFILE, the drawers made when missing (prefseditor.c:337-367, rom/dos/setvar.c:203-262) */
static int put_file(const char *path, const char *text, LONG len)
{
    BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
    int ok;
    if (!fh && IoErr() == ERROR_OBJECT_NOT_FOUND) {
        char d[200], *s;
        snprintf(d, sizeof(d), "%s", path);
        for (s = d; *s; s++)
            if (*s == '/') {
                BPTR l;
                *s = 0;
                if ((l = Lock((STRPTR)d, SHARED_LOCK)) != 0) UnLock(l);
                else if ((l = CreateDir((STRPTR)d)) != 0) UnLock(l);
                *s = '/';
            }
        fh = Open((STRPTR)path, MODE_NEWFILE);
    }
    if (!fh) return 0;
    ok = Write(fh, (APTR)text, len) == len;
    if (!Close(fh)) ok = 0;
    return ok;
}

/* SetVar / DeleteVar with GVF_GLOBAL_ONLY | GVF_SAVE_VAR: ENV: and ENVARC: (setvar.c:203-262, deletevar.c:89-121) */
static int var_both(const char *name, const char *text)
{
    static const char *const vol[2] = { "ENV:", "ENVARC:" };
    char p[160];
    int i, ok = 1;
    for (i = 0; i < 2; i++) {
        snprintf(p, sizeof(p), "%s%s", vol[i], name);
        if (text) ok &= put_file(p, text, strlen(text));
        else DeleteFile((STRPTR)p);
    }
    return ok;
}

/* THEMES: and its drawers, in directory order; theme.default's theme (bug 2: its FilePart) */
static void list_themes(void)
{
    BPTR l;
    char buf[1024];
    th_n = 0;
    th_def[0] = 0;
    if (line_of(F_DEF, buf, sizeof(buf))) apap_theme_name(buf, th_def, sizeof(th_def));
    else snprintf(th_def, sizeof(th_def), "AmigaOS3.x");          /* THEMES_AMIGAOS, appearanceeditor.c:180-181 */
    if ((l = Lock((STRPTR)"THEMES:", SHARED_LOCK)) != 0) {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        if (fib && Examine(l, fib))
            while (th_n < AP_MAXTH && ExNext(l, fib))
                if (fib->fib_DirEntryType > 0 && fib->fib_DirEntryType != ST_SOFTLINK)
                    snprintf(th_name[th_n++], sizeof(th_name[0]), "%s", (char *)fib->fib_FileName);
        if (fib) FreeDosObject(DOS_FIB, fib);
        UnLock(l);
    }
}

/* a theme not in THEMES: (or no THEMES:) is listed too, so that Save keeps it */
static int theme_index(const char *name)
{
    int i = apap_theme_find((const char *const *)th_list, th_n, name);
    if (i < 0 && name[0] && th_n < AP_MAXTH) {
        snprintf(th_name[th_n], sizeof(th_name[0]), "%s", name);
        th_list[th_n] = th_name[th_n];
        i = th_n++;
        th_list[th_n] = NULL;
        if (cy_theme) set(cy_theme, MUIA_Cycle_Entries, (ULONG)th_list);
    }
    return i;
}

/* Import(path) (appearanceeditor.c:418-519): the file's theme, theming on; the Zune and compositor variables */
static int import(const char *path, ApState *s)
{
    char buf[1024];
    int f;
    if (path) {
        if (!line_of(path, buf, sizeof(buf))) return 0;
        s->enable = 1;
        {
            char n[108];
            int i;
            apap_theme_name(buf, n, sizeof(n));
            if ((i = theme_index(n)) >= 0) s->theme = i;
        }
        s->zune = getvar_aros(V_ZUNE, buf, sizeof(buf));
    }
    if (getvar_aros(V_COMP, buf, sizeof(buf)) && apap_comp_parse(buf, &f)) s->comp = f;
    return 1;
}

static void show(void)
{
    int k;
    nnset(c_enable, MUIA_Selected, cur.enable);
    nnset(cy_theme, MUIA_Cycle_Active, cur.theme);
    nnset(c_zune, MUIA_Selected, cur.zune);
    for (k = 0; k < 5; k++) nnset(c_comp[k], MUIA_Selected, (cur.comp >> k) & 1);
    set(cy_theme, MUIA_Disabled, !cur.enable || !th_n);           /* PreviewHookFunc, appearanceeditor.c:104-130 */
    set(c_zune, MUIA_Disabled, !cur.enable);
    for (k = 1; k < 5; k++) set(c_comp[k], MUIA_Disabled, !(cur.comp & AC_ABOVE));
}

static void collect(void)
{
    LONG v = 0;
    int k;
    get(c_enable, MUIA_Selected, &v); cur.enable = v != 0;
    get(cy_theme, MUIA_Cycle_Active, &v); cur.theme = v;
    get(c_zune, MUIA_Selected, &v); cur.zune = v != 0;
    cur.comp = 0;
    for (k = 0; k < 5; k++) { v = 0; get(c_comp[k], MUIA_Selected, &v); if (v) cur.comp |= 1 << k; }
}

HOOK(change_func) { (void)h; (void)o; (void)args; collect(); show(); return 0; }
HOOKDEF(change_hook, change_func);

static int pending(Page *p) { (void)p; if (!c_enable) return 0; collect(); return memcmp(&cur, &start, sizeof(cur)) != 0; }

static void defaults(void)                  /* SetDefaults (appearanceeditor.c:627-660); theming on/off unchanged */
{
    int i = apap_theme_find((const char *const *)th_list, th_n, th_def);
    if (i >= 0) cur.theme = i;
    cur.zune = 1;
    cur.comp = AC_ABOVE | AC_ALPHA;
}

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    collect();
    switch ((int)(LONG)h->h_Data) {
    case 0:                                    /* Import...: an unreadable file changes nothing (bug 4) */
        if (!import(path, &cur)) return 1;
        break;
    case 1: {                                  /* Export...: the theme line alone (bug 5) */
        char t[128];
        if (!cur.enable || !th_n) return 1;
        snprintf(t, sizeof(t), "THEMES:%s", th_list[cur.theme]);
        if (!put_file(path, t, strlen(t))) return 1;
        if (p->icons) {                        /* Export with Icon (systemprefswindow.c:498-513) */
            struct Library *IconBase = OpenLibrary((STRPTR)"icon.library", 36);
            struct DiskObject *dob;
            if (IconBase && (dob = GetDiskObject((STRPTR)"ENVARC:sys/def_Pref")) != NULL) {
                STRPTR ot = dob->do_DefaultTool, *otypes = dob->do_ToolTypes;
                static STRPTR types[] = { (STRPTR)"ACTION=USE", NULL };
                dob->do_DefaultTool = (STRPTR)"SYS:Prefs/Theme";    /* its IconTool, appearanceeditor.c:237 */
                dob->do_ToolTypes = types;
                PutDiskObject((STRPTR)path, dob);
                dob->do_DefaultTool = ot;
                dob->do_ToolTypes = otypes;
                FreeDiskObject(dob);
            }
            if (IconBase) CloseLibrary(IconBase);
            return 2;
        }
        return 0;
    }
    case 2: defaults(); break;                 /* Reset to Defaults */
    case 4: cur = start; break;                /* Cancel: the state of start-up (no Test, nothing to undo) */
    default: return 1;
    }
    show();
    return 0;
}
static struct Hook fileop_hook[5];

static Object *crow(Object **c, const char *label)
{
    return HGroup, Child, *c = MUI_MakeObject(MUIO_Checkmark, NULL), Child, Label1(label), Child, HVSpace, End;
}

static Object *page(Page *p)
{
    Object *g, *r[5];
    static const LONG cid[5] = { 10, 11, 12, 13, 14 };
    static const char *const cdef[5] = { "Enable screen composition", "Composite below", "Composite left",
                                         "Composite right", "Enable compositing with alpha" };
    int i;
    p->wintitle = T(0, "Appearance Preferences");
    p->buttons = PB_SAVEONLY;                  /* MUIA_PrefsEditor_CanUse FALSE */
    p->pending = pending;
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        if (i != 3) p->fileop[i] = &fileop_hook[i];
    }
    list_themes();
    for (i = 0; i < th_n; i++) th_list[i] = th_name[i];
    th_list[th_n] = NULL;
    if (!th_n) { th_list[0] = "-"; th_list[1] = NULL; }   /* MUI wants one entry */
    for (i = 0; i < 5; i++) r[i] = crow(&c_comp[i], T(cid[i], cdef[i]));
    g = HGroup,
        Child, VGroup, GroupFrameT(T(8, "Theming")),
            Child, crow(&c_enable, T(2, "Enable theming")),
            Child, HGroup, Child, Label1(T(5, "Theme:")),
                Child, cy_theme = CycleObject, MUIA_CycleChain, 1, MUIA_Cycle_Entries, (ULONG)th_list, End, End,
            Child, crow(&c_zune, T(6, "Override Zune configuration")),
            Child, HVSpace,
            End,
        Child, VGroup, GroupFrameT(T(9, "Compositing")), MUIA_Group_SameWidth, FALSE,
            Child, r[0], Child, r[1], Child, r[2], Child, r[3], Child, r[4],
            End,
        End;
    if (!g) return NULL;
    DoMethod(c_enable, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&change_hook);
    DoMethod(c_zune, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&change_hook);
    DoMethod(cy_theme, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&change_hook);
    for (i = 0; i < 5; i++)
        DoMethod(c_comp[i], MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
                 (ULONG)&change_hook);
    return g;
}

/* the start (prefseditor.c:71-80 with Import overridden): ENV:SYS/theme.var decides whether theming is on (its
 * Import succeeds even without the file, so ENVARC: is never read, appearanceeditor.c:430-452); the gadgets' first
 * values otherwise: theming on, Zune override on, composition on, the rest off (appearanceeditor.c:251-302) */
static void after(Page *p)
{
    (void)p;
    if (!c_enable) return;
    cur.enable = 1; cur.theme = 0; cur.zune = 1; cur.comp = AC_ABOVE;
    if (!import("ENV:" V_THEME, &cur)) { cur.enable = 0; import(NULL, &cur); }
    start = cur;
    show();
}

/* Save (prefseditor.c:411-426, appearanceeditor.c:521-625): theme.var in ENV: and ENVARC: (or deleted from both when
 * theming is off), Zune/usethemeprefs and SYS/compositor.prefs set or deleted in both (bug 3: also with theming off) */
static const char *write_ap(Page *p, int archive)
{
    static char err[120];
    char t[128];
    (void)archive;
    if (!c_enable) return NULL;
    collect();
    if (!p->shown && !pending(p)) return NULL;
    if (cur.enable && th_n) {
        snprintf(t, sizeof(t), "THEMES:%s", th_list[cur.theme]);
        if (!put_file("ENV:" V_THEME, t, strlen(t)) || !put_file("ENVARC:" V_THEME, t, strlen(t))) {
            snprintf(err, sizeof(err), "Cannot write %s", V_THEME);
            return err;
        }
        var_both(V_ZUNE, cur.zune ? "True" : NULL);
    } else if (!cur.enable)
        var_both(V_THEME, NULL);
    if (cur.comp & AC_ABOVE) {
        apap_comp_text(cur.comp, t, sizeof(t));
        var_both(V_COMP, t);
    } else
        var_both(V_COMP, NULL);
    start = cur;
    return NULL;
}

static void ex(void)
{
    c_enable = cy_theme = c_zune = NULL;
    memset(c_comp, 0, sizeof(c_comp));
}

#endif

static const Module mod = {
    .name = "Appearance_Apollo", .title = "Appearance", .version = "0.1", .kind = MK_ACTION,
    .editor = "SYS:Prefs/Appearance", .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Appearance Preferences", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_ap),
    .mflags = MF_EXT, .cli = ap_cli,
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS Appearance 1.1",
           "The theme (THEMES:), the Zune override and the compositor options, as the ApolloOS Appearance editor saves them.",
           "ApolloOS")
AP_MODULE(mod, Appearance_Apollo, "0.1 (25.11.2026)")

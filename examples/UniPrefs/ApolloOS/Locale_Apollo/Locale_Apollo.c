/* Locale_Apollo - locale.prefs as ApolloOS Prefs/Locale 2.4 (11.2.2014) edits it: region, preferred languages, time
 * zone, "hardware clock stores UTC", and the CHARSET variable. Spec: docs/locale-apollo-spec-2026-11-25.md;
 * "file:line" are the ApolloOS sources (workbench/prefs/locale, git 6230dc2a). Our own code: no AROS source is
 * copied. */
#include "kit.h"
#include "lca.h"

/* FORM PREF, PRHD 6 (zeros), LCLE 860 (prefs.c:468-559) */
static const PChunkSel ch[] = { { PF_ID('L','C','L','E'), LCA_SIZE, 0, 0, 0 } };
static const Key keys[] = {
    { .name = "Country", .label = "Region", .type = KT_STR, .off = LCA_NAME, .size = 32, .min = NOR,
      .help = "A file of LOCALE:Countries, without .country" },
    { .name = "Languages", .label = "Preferred languages", .type = KT_STRLIST, .off = LCA_LANGS, .size = 30,
      .count = 10, .min = NOR, .help = "Files of LOCALE:Languages without .language, in order" },
    { .name = "GMTOffset", .label = "Time zone (minutes west of UTC)", .type = KT_INT, .off = LCA_GMT, .size = 4,
      .flags = KF_SIGNED, .min = NOR, .help = "-60 = one hour east of UTC" },
    { .name = "GMTClock", .label = "Hardware clock stores UTC", .type = KT_BOOL, .off = LCA_FLAGS, .size = 4,
      .mask = LCA_GMTCLOCK, .min = NOR },
};

/* the region data of LOCALE:Countries/<name>.country, when it has a CTRY of 504 bytes (prefs.c:314-388) */
static void load_region(u8 *d)
{
    char path[80];
    u8 *buf;
    u32 len;
    const u8 *c;
    snprintf(path, sizeof(path), "LOCALE:Countries/%.31s.country", (const char *)d + LCA_NAME);
    if (!io_load(path, &buf, &len)) return;
    if ((c = lca_region(buf, len)) != NULL) memcpy(d + LCA_CTRY, c, LCA_CTRYSIZE);
    free(buf);
}

static void init(PFile *pf)
{
    u8 *d = pf_need(pf, &ch[0], NULL);
    if (!d) return;
    lca_default(d);
    load_region(d);
}

/* the reader (prefs.c:392-463): only the first LCLE is looked at (StopChunk + one ParseIFF) and must be 860 bytes */
static int first_seen;
static int check_chunk(u32 id, const u8 *data, u32 size)
{
    (void)data;
    if (!id) { first_seen = 0; return 0; }
    if (first_seen) return 1;
    first_seen = 1;
    return size == LCA_SIZE ? 0 : -1;
}

/* every write (CLI USE/SAVE: prefs.c:628; the window: registertab.c:225) reloads the region data first */
static int before_file(ModState *st, int arc)
{
    u8 *d = pf_need(&st->pf, &ch[0], NULL);
    (void)arc;
    if (d) load_region(d);
    return 1;
}

#ifndef AP_NO_GUI
#include <devices/timer.h>
#define __NOLIBBASE__
#include <proto/battclock.h>
#undef __NOLIBBASE__
#define CATALOG "System/Prefs/Locale.catalog"          /* locale.c:12, numbers = locale.cd order */
#define PW_CAT "System/Classes/Zune/PrefsWindow.catalog"   /* the buttons (prefswindow.c:61) */
#define MAXL 64

typedef struct { char real[32], disp[64]; } Ent;
static Ent *langs, *regions;
static int nlangs, nregions;
static Page *lp;
static Bind *b_ctry, *b_langs, *b_gmt, *b_clock;
static Object *o_availv, *o_prefv;
static Object *o_region, *o_avail, *o_pref, *o_clear, *o_charset, *o_zone, *o_zonecyc, *o_city, *o_clock;
static char zone_txt[96], charset_start[256], zl[36][12];
static const char *zlp[37];
static const char *citynames[LCA_NCITIES + 1];
static int quiet, testing;
static long start_gmt, start_flags;
static APTR BattClockBase;

static int ent_cmp(const Ent *a, const Ent *b) { return Stricmp((STRPTR)a->disp, (STRPTR)b->disp); }

static void ent_sort(Ent *e, int n)
{
    int i, j;
    for (i = 1; i < n; i++)
        for (j = i; j > 0 && ent_cmp(&e[j - 1], &e[j]) > 0; j--) {
            Ent t = e[j]; e[j] = e[j - 1]; e[j - 1] = t;
        }
}

/* LOCALE:Countries/~(#?.info) and LOCALE:Languages/#?.language (prefs.c:216-283, 676-688) */
static int scan(const char *dir, Ent *e, int max, int lang)
{
    BPTR lock = Lock((STRPTR)dir, ACCESS_READ);
    struct FileInfoBlock *fib;
    int n = 0;
    if (lock && (fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(lock, fib))
            while (n < max && ExNext(lock, fib)) {
                const char *f = (const char *)fib->fib_FileName;
                size_t l = strlen(f);
                char path[160];
                u8 *buf;
                u32 len;
                if (fib->fib_DirEntryType >= 0) continue;
                if (lang ? (l < 9 || Stricmp((STRPTR)f + l - 9, (STRPTR)".language"))
                         : (l >= 5 && !Stricmp((STRPTR)f + l - 5, (STRPTR)".info"))) continue;
                lca_real(e[n].real, sizeof(e[n].real), f);
                snprintf(e[n].disp, sizeof(e[n].disp), "%s", e[n].real);
                snprintf(path, sizeof(path), "%s/%s", dir, f);
                if (io_load(path, &buf, &len)) {
                    if (lang) lca_native(buf, len, e[n].disp, sizeof(e[n].disp));
                    else {                       /* a NNAM chunk names the region (GetAROSRegionAttribs, 84-137) */
                        u32 pos, cn;
                        for (pos = 12; len >= 12 && pos + 8 <= len; pos += 8 + cn + (cn & 1)) {
                            cn = lca_be32(buf + pos + 4);
                            if (cn > len - pos - 8) break;
                            if (lca_be32(buf + pos) == 0x4E4E414DUL && cn)
                                snprintf(e[n].disp, sizeof(e[n].disp), "%.*s", (int)cn, (char *)buf + pos + 8);
                        }
                    }
                    free(buf);
                }
                lca_display(e[n].disp);
                n++;
            }
        FreeDosObject(DOS_FIB, fib);
    }
    if (lock) UnLock(lock);
    return n;
}

static int lang_by_real(const char *r)
{
    int i;
    for (i = 0; i < nlangs; i++) if (!Stricmp((STRPTR)langs[i].real, (STRPTR)r)) return i;
    return -1;
}

static int lang_by_disp(const char *d)
{
    int i;
    for (i = 0; i < nlangs; i++) if (!Stricmp((STRPTR)langs[i].disp, (STRPTR)d)) return i;
    return -1;
}

/* the preferred list as the key's text: the first ten entries' file names (page_language.c:600-620) */
static void take_langs(void)
{
    char t[400], *s;
    LONG n = 0, i;
    t[0] = 0;
    get(o_pref, MUIA_List_Entries, &n);
    for (i = 0; i < n && i < 10; i++) {
        int k;
        s = NULL;
        DoMethod(o_pref, MUIM_List_GetEntry, i, (ULONG)&s);
        if (!s || (k = lang_by_disp(s)) < 0) continue;
        snprintf(t + strlen(t), sizeof(t) - strlen(t), "%s%s", t[0] ? "," : "", langs[k].real);
    }
    value_set(b_langs, t);
}

/* the lists from the key: every installed language not preferred is available (page_language.c:652-665) */
static void show_langs(void)
{
    char v[400], *s, *e;
    char used[MAXL];
    int i;
    memset(used, 0, sizeof(used));
    snprintf(v, sizeof(v), "%s", value_get(b_langs));
    set(o_pref, MUIA_List_Quiet, TRUE);
    set(o_avail, MUIA_List_Quiet, TRUE);
    DoMethod(o_pref, MUIM_List_Clear);
    DoMethod(o_avail, MUIM_List_Clear);
    for (s = v; *s; s = e + 1) {
        int k;
        e = strchr(s, ',');
        if (e) *e = 0;
        if ((k = lang_by_real(s)) >= 0 && !used[k]) {     /* a language not installed is dropped (func_move_to_selected) */
            used[k] = 1;
            DoMethod(o_pref, MUIM_List_InsertSingle, (ULONG)langs[k].disp, MUIV_List_Insert_Bottom);
        }
        if (!e) break;
    }
    for (i = 0; i < nlangs; i++)
        if (!used[i]) DoMethod(o_avail, MUIM_List_InsertSingle, (ULONG)langs[i].disp, MUIV_List_Insert_Bottom);
    set(o_pref, MUIA_List_Quiet, FALSE);
    set(o_avail, MUIA_List_Quiet, FALSE);
}

/* double-click: available -> bottom of preferred (hook_func_available), preferred -> available (hook_func_preferred);
 * Clear Languages: all available (func_clear) */
HOOK(lang_func)
{
    int which = (int)args[0];
    char *s = NULL;
    (void)h; (void)o;
    if (which == 2) {
        value_set(b_langs, "");
        show_langs();
        return 0;
    }
    DoMethod(which ? o_pref : o_avail, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&s);
    if (!s) return 0;
    if (which) {
        DoMethod(o_avail, MUIM_List_InsertSingle, (ULONG)s, MUIV_List_Insert_Sorted);
        DoMethod(o_pref, MUIM_List_Remove, MUIV_List_Remove_Active);
    } else {
        DoMethod(o_pref, MUIM_List_InsertSingle, (ULONG)s, MUIV_List_Insert_Bottom);
        DoMethod(o_avail, MUIM_List_Remove, MUIV_List_Remove_Active);
    }
    take_langs();
    return 0;
}
HOOKDEF(lang_hook, lang_func);

/* the region list: a click names the region (Gadgets2LocalePrefs, registertab.c:222-226) */
HOOK(region_func)
{
    LONG a = MUIV_List_Active_Off;
    (void)h; (void)o; (void)args;
    if (quiet) return 0;
    get(o_region, MUIA_List_Active, &a);
    if (a >= 0 && a < nregions) value_set(b_ctry, regions[a].real);
    return 0;
}
HOOKDEF(region_hook, region_func);

static void show_zone(void)
{
    long gmt = strtol(value_get(b_gmt), NULL, 10);
    int z = lca_zone_of(-gmt);
    lca_zone_text(zone_txt, sizeof(zone_txt), gmt, TR(30, "Time Zone: 1 Hour from UTC"),
                  TR(31, "Time Zone: %ld Hours from UTC"), TR(32, "Time Zone: %ld Hours, %ld Minutes from UTC"));
    set(o_zone, MUIA_Text_Contents, (ULONG)zone_txt);
    quiet = 1;
    if (z >= 0) nnset(o_zonecyc, MUIA_Cycle_Active, z);
    quiet = 0;
}

/* a zone chosen (in place of the map, page_timezone.c:803-850) or a city (576-584): lp_GMTOffset = minutes west */
HOOK(zone_func)
{
    int which = (int)args[0];
    LONG a = -1;
    char t[16];
    (void)h; (void)o;
    if (quiet) return 0;
    get(which ? o_city : o_zonecyc, which ? MUIA_List_Active : MUIA_Cycle_Active, &a);
    if (a < 0) return 0;
    if (which) {
        if (a >= LCA_NCITIES) return 0;
        snprintf(t, sizeof(t), "%ld", lca_city_gmt(a));
    } else {
        if (a >= 36) return 0;
        snprintf(t, sizeof(t), "%ld", -(long)lca_zones[a]);
        quiet = 1;
        nnset(o_city, MUIA_List_Active, MUIV_List_Active_Off);
        quiet = 0;
    }
    value_set(b_gmt, t);
    show_zone();
    return 0;
}
HOOKDEF(zone_hook, zone_func);

HOOK(test_func)                              /* Test: ENV: written now (no CHARSET), Cancel puts the old file back */
{
    (void)h; (void)o; (void)args;
    testing = 1;
    if (lp) page_test(lp);
    testing = 0;
    return 0;
}
HOOKDEF(test_hook, test_func);

static void after(Page *p)
{
    const char *c = value_get(b_ctry);
    int i;
    lp = p;
    quiet = 1;
    for (i = 0; i < nregions && Stricmp((STRPTR)regions[i].real, (STRPTR)c); i++) ;
    nnset(o_region, MUIA_List_Active, i < nregions ? i : MUIV_List_Active_Off);
    quiet = 0;
    show_langs();
    show_zone();
    if (!p->tested && !p->st.changed) {
        start_gmt = strtol(value_get(b_gmt), NULL, 10);
        start_flags = !strcmp(value_get(b_clock), "Yes");
    }
}

/* Save and Use (registertab.c:212-311, 391-415): the system clock follows the battery clock when "hardware clock
 * stores UTC" or the zone changed with it set (bug 1 not copied: UTC minus the new zone, as the flag says), then
 * CHARSET: Save ENV: and ENVARC:, Use ENV: only, deleted when empty (prefs.c:563-578); Test writes no CHARSET */
static int before(Page *p)
{
    long gmt;
    int clock;
    char *cs = NULL;
    take_langs();
    if (page_collect(p)) return 0;
    gmt = strtol(value_get(b_gmt), NULL, 10);
    {
        char v[8];
        key_get(&p->st, key_find(p->m, "GMTClock"), v, sizeof(v));
        clock = !strcmp(v, "Yes");
    }
    if (clock != start_flags || (clock && gmt != start_gmt)) {
        if ((BattClockBase = OpenResource((STRPTR)"battclock.resource")) != NULL) {
            struct MsgPort *mp = CreateMsgPort();
            struct timerequest *tr = mp ? (struct timerequest *)CreateIORequest(mp, sizeof(*tr)) : NULL;
            if (tr && !OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)tr, 0)) {
                ULONG t = ReadBattClock();
                if (clock) t -= gmt * 60;
                tr->tr_node.io_Command = TR_SETSYSTIME;
                tr->tr_time.tv_secs = t;
                tr->tr_time.tv_micro = 0;
                tr->tr_node.io_Flags = IOF_QUICK;
                DoIO((struct IORequest *)tr);
                CloseDevice((struct IORequest *)tr);
            }
            if (tr) DeleteIORequest((struct IORequest *)tr);
            if (mp) DeleteMsgPort(mp);
        }
    }
    start_gmt = gmt;                         /* the values of this write: the next one compares with them */
    start_flags = clock;
    if (!testing) {
        get(o_charset, MUIA_String_Contents, &cs);
        if (cs && *cs) SetVar((STRPTR)"CHARSET", (STRPTR)cs, -1, GVF_GLOBAL_ONLY | (p->saving ? GVF_SAVE_VAR : 0));
        else DeleteVar((STRPTR)"CHARSET", GVF_GLOBAL_ONLY | (p->saving ? GVF_SAVE_VAR : 0));
    }
    return 1;
}

static Object *page(Page *p)
{
    static char tab0[64];
    static const char *tabs[3];
    Object *g, *test;
    int i;
    lp = p;
    p->wintitle = TR(7, "Locale Preferences");
    if (!langs && !(langs = malloc(MAXL * sizeof(Ent)))) return NULL;
    if (!regions && !(regions = malloc(256 * sizeof(Ent)))) return NULL;
    nlangs = scan("LOCALE:Languages", langs, MAXL - 1, 1);
    strcpy(langs[nlangs].real, "english");               /* English is always there (prefs.c:679-688) */
    strcpy(langs[nlangs].disp, "English");
    nlangs++;
    ent_sort(langs, nlangs);
    nregions = scan("LOCALE:Countries", regions, 256, 0);
    ent_sort(regions, nregions);
    snprintf(tab0, sizeof(tab0), "%s / %s", TR(28, "Region"), TR(27, "Language"));   /* registertab.c:160 */
    tabs[0] = tab0; tabs[1] = TR(29, "Time Zone"); tabs[2] = NULL;
    for (i = 0; i < 36; i++) {
        int m = lca_zones[i] < 0 ? -lca_zones[i] : lca_zones[i];
        snprintf(zl[i], sizeof(zl[i]), "UTC%c%d:%02d", lca_zones[i] < 0 ? '-' : '+', m / 60, m % 60);
        zlp[i] = zl[i];
    }
    zlp[36] = NULL;
    for (i = 0; i < LCA_NCITIES; i++) citynames[i] = lca_cities[i].name;
    citynames[LCA_NCITIES] = NULL;
    b_ctry = bind(p, "Country", NULL, AD_VALUE, NULL);
    b_langs = bind(p, "Languages", NULL, AD_VALUE, NULL);
    b_gmt = bind(p, "GMTOffset", NULL, AD_VALUE, NULL);
    o_clock = MUI_MakeObject(MUIO_Checkmark, NULL);
    b_clock = bind(p, "GMTClock", o_clock, AD_CHECK, NULL);
    charset_start[0] = 0;
    GetVar((STRPTR)"CHARSET", (STRPTR)charset_start, sizeof(charset_start), 0);   /* prefs.c:690-691 */
    g = VGroup,
        Child, RegisterGroup(tabs), MUIA_Register_Frame, TRUE,
            Child, HGroup, MUIA_Group_SameSize, TRUE,
                Child, HGroup, GroupFrameT(TR(28, "Region")),
                    Child, ListviewObject, MUIA_Listview_List, o_region = ListObject, InputListFrame,
                        MUIA_List_MinLineHeight, 20, End, End,
                    End,
                Child, VGroup, GroupFrameT(TR(27, "Language")),
                    Child, HGroup,
                        Child, VGroup, Child, CLabel1(TR(21, "Available Languages")),
                            Child, o_availv = ListviewObject, MUIA_Listview_List, o_avail = ListObject, InputListFrame, End, End,
                            End,
                        Child, VGroup, Child, CLabel1(TR(22, "Preferred Languages")),
                            Child, o_prefv = ListviewObject, MUIA_Listview_List, o_pref = ListObject, InputListFrame, End, End,
                            End,
                        End,
                    Child, o_clear = SimpleButton(TR(23, "Clear Languages")),
                    Child, HGroup, Child, CLabel1(TR(33, "Default character set")),
                        Child, o_charset = StringObject, StringFrame, MUIA_String_MaxLen, 255,
                            MUIA_String_Contents, (ULONG)charset_start, End,
                        End,
                    End,
                End,
            Child, VGroup,
                Child, o_zone = TextObject, TextFrame, MUIA_Text_PreParse, "\33c", MUIA_Text_Contents, "-", End,
                Child, HGroup,
                    Child, o_zonecyc = CycleObject, MUIA_Cycle_Entries, (ULONG)zlp, End,
                    Child, ListviewObject, MUIA_Listview_List, o_city = ListObject, InputListFrame,
                        MUIA_List_AdjustWidth, TRUE, MUIA_List_SourceArray, (ULONG)citynames, End, End,
                    End,
                Child, HGroup, Child, o_clock, Child, Label1(TR(35, "Hardware clock stores UTC")), Child, HSpace(0),
                    End,
                End,
            End,
        Child, HGroup, Child, test = SimpleButton(cat_str(PW_CAT, 0, "_Test")), Child, HSpace(0), End,
        End;
    if (!g) return NULL;
    for (i = 0; i < nregions; i++)
        DoMethod(o_region, MUIM_List_InsertSingle, (ULONG)regions[i].disp, MUIV_List_Insert_Bottom);
    DoMethod(o_region, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&region_hook);
    DoMethod(o_availv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&lang_hook, 0);
    DoMethod(o_prefv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&lang_hook, 1);
    DoMethod(o_clear, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&lang_hook, 2);
    DoMethod(o_zonecyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&zone_hook, 0);
    DoMethod(o_city, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&zone_hook, 1);
    DoMethod(test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    return g;
}

static void lc_exit(void)
{
    o_availv = o_prefv = NULL;
    o_region = o_avail = o_pref = o_clear = o_charset = o_zone = o_zonecyc = o_city = o_clock = NULL;
    b_ctry = b_langs = b_gmt = b_clock = NULL;
    lp = NULL;
}
#endif /* AP_NO_GUI */

static const Module mod = {
    .name = "Locale_Apollo", .title = "Locale", .version = "0.1", .kind = MK_IFF, .file = "locale.prefs",
    .editor = "SYS:Prefs/Locale",
    /* prefseditor class: Use = ENV, Save = Use then ENVARC, plain Open(MODE_NEWFILE), no protection bits
     * (prefseditor.c:337-367, 411-442); the reader never looks at PRHD (prefs.c:412-416) */
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_NEED_CHUNK,
    .before_file = before_file, .check_chunk = check_chunk,
    .catalog = "System/Classes/Zune/SystemPrefsWindow.catalog", .cat_load = 11, .cat_save = 10,
    .txt_load = "Import", .txt_save = "Export", .icon_tool = "SYS:Prefs/Locale",
    .chunks = ch, .nchunks = SIZEOF(ch), .keys = keys, .nkeys = SIZEOF(keys), .init = init,
    .categories = AP_CATEGORY_APOLLOOS,  /* an editor of ApolloOS itself: that category only */
    .page = PAGE(page), .wintitle = "Locale Preferences", .after = AFTER(after), .before_write = BEFORE(before),
    .exit = EXIT(lc_exit),
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS Locale 2.4",
           "Region, preferred languages, time zone and hardware clock of ApolloOS (locale.prefs), and the CHARSET variable.",
           "ApolloOS")
AP_MODULE(mod, Locale_Apollo, "0.1 (25.11.2026)")

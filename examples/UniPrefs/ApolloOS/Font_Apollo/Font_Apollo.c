/* Font_Apollo - font.prefs as the ApolloOS Font editor (SYS:Prefs/Font, "Fonts 1.1", AROS workbench/prefs/font,
 * git 6230dc2a) edits it: the icon, screen and system fonts, each a name and a size.
 * Spec with every source line: docs/font-apollo-spec-2026-11-25.md. Original bugs not copied (spec numbers):
 *  1 the reader takes the FONT chunks by their place, not by fp_Type (prefs.c:190-210): here by fp_Type, as IPrefs
 *    reads them (c/iprefs/fontprefs.c:82-92);
 *  2 a FONT chunk shorter than 156 bytes is taken with stack bytes after its end (prefs.c:196-210): ignored here;
 *  3 the default ta_Flags is FPB_DISKFONT, a bit number (1 = FPF_ROMFONT), as a flag value (prefs.c:160): written
 *    as FPF_DISKFONT (2) here;
 *  4 a size that is not a number leaves the size uninitialised (fpeditor.c:72-73): such a text is not taken;
 *  5 the shown name loses its last five characters even when it does not end in ".font" (fpeditor.c:46-47): only a
 *    ".font" ending is cut here.
 * Bytes 19-23 of each FONT (pad and the ta_Name pointer) are stack garbage in the original's file (prefs.c:270-279, 62-64):
 * here they keep the bytes of the file read (0 in a new file). */
#include "kit.h"
#include "apollo_spw.h"

/* the three FONT chunks, fp_Type at byte 14 (prefs.h:16, prefs/font.h:41-43); 156 bytes (prefs.h:11-25,
 * FONTNAMESIZE 128, prefs/font.h:26) */
static const PChunkSel fa_ch[] = {
    { PF_ID('F','O','N','T'), 156, 14, 2, 0 },    /* FP_WBFONT: Icons */
    { PF_ID('F','O','N','T'), 156, 14, 2, 1 },    /* FP_SYSFONT: System */
    { PF_ID('F','O','N','T'), 156, 14, 2, 2 },    /* FP_SCREENFONT: Screen */
};
#define FA_KEYS(pfx, lab, c) \
    { .name = pfx "Font", .label = lab " font", .type = KT_STR, .chunk = c, .off = 28, .size = 128, .min = NOR, \
      .help = "File name, e.g. topaz.font" }, \
    { .name = pfx "FontSize", .label = lab " font size", .type = KT_INT, .chunk = c, .off = 24, .size = 2, \
      .min = 0, .max = 65535 }
static const Key fa_keys[] = {
    FA_KEYS("Icon", "Icons", 0),
    FA_KEYS("Screen", "Screen", 2),
    FA_KEYS("System", "System", 1),
};

/* Prefs_Default (prefs.c:147-167): topaz.font 8, pens 0, JAM1, FS_NORMAL; reserved bytes 0 (the editor's instance
 * data comes from a MEMF_CLEAR pool, rom/intuition/makeclass.c:155-158); ta_Flags FPF_DISKFONT (bug 3) */
static void fa_init(PFile *pf)
{
    int i;
    for (i = 0; i < 3; i++) {
        u8 *d = pf_need(pf, &fa_ch[i], NULL);
        if (!d) continue;
        d[25] = 8;
        d[27] = 2;
        memcpy(d + 28, "topaz.font", 11);
    }
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Font.catalog"      /* locale.c:12; numbers: catalogs/font.cd in order from 0 */

static Object *fa_str[3];                        /* Icons, Screen, System as the page shows them (fpeditor.c:134-166) */
static Bind *fa_nb[3], *fa_sb[3];
static const char *const fa_kn[3] = { "IconFont", "ScreenFont", "SystemFont" };
static const char *const fa_ks[3] = { "IconFontSize", "ScreenFontSize", "SystemFontSize" };

/* "name/size", the name without ".font" (FontPrefs2FontString, fpeditor.c:39-50; bug 5) */
static void fa_show(int i)
{
    char t[180];
    const char *n = fa_nb[i] ? value_get(fa_nb[i]) : "";
    int l = (int)strlen(n);
    if (l >= 5 && !strcmp(n + l - 5, ".font")) l -= 5;
    snprintf(t, sizeof(t), "%.*s/%s", l, n, fa_sb[i] ? value_get(fa_sb[i]) : "0");
    if (fa_str[i]) SetAttrs(fa_str[i], MUIA_NoNotify, TRUE, MUIA_String_Contents, (ULONG)t, TAG_DONE);
}

/* FontString2FontPrefs (fpeditor.c:52-76): the name is what comes before PathPart(), ".font" added; a name of 123
 * characters or more is not taken; the size is StrToLong() of FilePart() (bug 4: a non-number is not taken) */
static void fa_take(int i)
{
    char *s = NULL, name[140], num[16];
    const char *sep, *fp, *q;
    long v = 0;
    int neg = 0, nd = 0;
    if (!fa_str[i] || !fa_nb[i] || !fa_sb[i]) return;
    get(fa_str[i], MUIA_String_Contents, &s);
    if (!s) return;
    sep = strrchr(s, '/');
    if (!sep) { sep = strrchr(s, ':'); sep = sep ? sep + 1 : s; }   /* PathPart() */
    fp = strrchr(s, '/');
    if (!fp) fp = strrchr(s, ':');
    fp = fp ? fp + 1 : s;                                            /* FilePart() */
    if ((sep - s) + 5 >= 128) return;
    q = fp;
    while (*q == ' ' || *q == '\t') q++;
    if (*q == '-') neg = 1, q++;
    else if (*q == '+') q++;
    while (*q >= '0' && *q <= '9') { v = v * 10 + (*q++ - '0'); nd++; }
    if (!nd) return;
    snprintf(name, sizeof(name), "%.*s.font", (int)(sep - s), s);
    snprintf(num, sizeof(num), "%ld", (long)((neg ? -v : v) & 0xFFFF));   /* ta_YSize is a UWORD */
    value_set(fa_nb[i], name);
    value_set(fa_sb[i], num);
}

HOOK(fa_ack_func) { (void)h; (void)o; fa_take((int)args[0]); return 0; }
HOOKDEF(fa_ack_hook, fa_ack_func);

static Object *fa_pop(int i)
{
    /* PopaslObject, font requester at most 100 high, the System one fixed-width only (fpeditor.c:136-165) */
    fa_str[i] = StringObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_CycleChain, 1, End;
    if (fa_str[i])
        DoMethod(fa_str[i], MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
                 (ULONG)&fa_ack_hook, i);
    return PopaslObject,
        MUIA_Popasl_Type, ASL_FontRequest,
        i == 2 ? ASLFO_FixedWidthOnly : TAG_IGNORE, TRUE,
        ASLFO_MaxHeight, 100,
        MUIA_Popstring_String, fa_str[i],
        MUIA_Popstring_Button, PopButton(MUII_PopUp),
        End;
}

static Object *fa_page(Page *p)
{
    Object *f[3], *row;
    int i;
    p->wintitle = TR(2, "Font Preferences");          /* MSG_NAME, the window's title (systemprefswindow.c:124) */
    for (i = 0; i < 3; i++) {
        f[i] = fa_pop(i);
        fa_nb[i] = bind(p, fa_kn[i], NULL, AD_VALUE, NULL);
        fa_sb[i] = bind(p, fa_ks[i], NULL, AD_VALUE, NULL);
    }
    row = apw_buttons(p);
    return VGroup,
        Child, ColGroup(2),
            Child, Label2(TR(4, "Icons:")), Child, f[0],
            Child, Label2(TR(6, "Screen:")), Child, f[1],
            Child, Label2(TR(5, "System:")), Child, f[2],
            End,
        Child, VSpace(0),
        Child, row,
        End;
}

static void fa_after(Page *p) { int i; (void)p; for (i = 0; i < 3; i++) fa_show(i); }

/* Gadgets2FontPrefs at every export (fpeditor.c:223): the three strings as they are (Save and Use read the page
 * before before_write: read again) */
static int fa_before(Page *p) { int i; for (i = 0; i < 3; i++) fa_take(i); return page_collect(p) == 0; }

static void fa_exit(void)
{
    int i;
    for (i = 0; i < 3; i++) fa_str[i] = NULL, fa_nb[i] = fa_sb[i] = NULL;
    apw_pg = NULL;
    apw_revert = NULL;
}
#endif

static const Module mod = {
    .name = "Font_Apollo", .title = "Font", .version = "0.1", .kind = MK_IFF, .file = "font.prefs",
    .editor = "SYS:Prefs/Font",
    /* Save = Use (ENV:) then ENVARC:, stops when Use fails (prefseditor.c:411-426); no protection bits; the PRHD is
     * not read at all (prefs.c:170-236); Import/Export requesters titled by SystemPrefsWindow.catalog */
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_CHUNK_FIRST | XF_NEED_CHUNK,
    .catalog = APW_SPW_CATALOG_NAME, .cat_load = 11, .cat_save = 10, .txt_load = "Import", .txt_save = "Export",
    .chunks = fa_ch, .nchunks = SIZEOF(fa_ch), .keys = fa_keys, .nkeys = SIZEOF(fa_keys), .init = fa_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(fa_page), .wintitle = "Font Preferences", .after = AFTER(fa_after), .before_write = BEFORE(fa_before),
    .exit = EXIT(fa_exit),
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS Font 1.1",
           "The icon, screen and system fonts (font.prefs), as the ApolloOS Font editor sets them.",
           "ApolloOS")
AP_MODULE(mod, Font_Apollo, "0.1 (25.11.2026)")

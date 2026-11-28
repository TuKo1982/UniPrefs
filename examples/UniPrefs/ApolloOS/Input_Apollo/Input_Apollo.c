/* Input_Apollo - ApolloOS Prefs/Input 1.2 (AROS, workbench/prefs/input, git 6230dc2a): input.prefs, a 116-byte INPT
 * chunk (the AmigaOS 3.x 44 bytes plus ClassicKeyboard, KeymapName, SwitchMouseButtons: input/prefs.h:49-63) and a
 * 70-byte KMSW chunk (keymap switcher, input/prefs.h:65-72). A Zune PrefsEditor with two register pages, Keyboard and
 * Mouse, Test/Revert/Save/Use/Cancel. Spec: docs/input-apollo-spec-2026-11-25.md.
 *
 * Original bugs not copied (spec section 8): 2 a short KMSW chunk is completed from uninitialised stack bytes (here:
 * zeros); 3 the CLI without a window writes zeros for every field the file lacks (here: the defaults); 4 a default
 * keymap not in DEVS:Keymaps is written as "usa" (here: kept); 6 the hotkey text is parsed again on every write (here:
 * only when edited).
 */
#include "kit.h"
#include "apollo_b.h"
#include "apollo_prefswin.h"

static const PChunkSel inp_ch[] = {
    { PF_ID('I','N','P','T'), APB_INPT, 0, 0, 0 },
    { PF_ID('K','M','S','W'), APB_KMSW, 0, 0, 0 },
};

static const char *const speed_names[] = { "Slow", "Normal", "Fast", NULL };
static const s32 speed_vals[] = { 4, 2, 1 };     /* 1 << (2 - active) (ipeditor.c:440) */

static const Key inp_keys[] = {
    { .name = "Keymap", .label = "Keymap (16 characters)", .type = KT_STR, .off = 0, .size = 16, .min = NOR,
      .help = "The AmigaOS 3.x field; the window writes KeymapName only" },
    { .name = "MouseSpeed", .label = "Mouse Speed", .type = KT_ENUM, .off = 16, .size = 2, .names = speed_names, .values = speed_vals, .min = NOR },
    { .name = "DoubleClick", .label = "Double-Click Delay", .type = KT_MS, .off = 18, .min = 20, .max = 4000 },
    { .name = "RepeatDelay", .label = "Key Repeat Delay", .type = KT_MS, .off = 26, .min = 20, .max = 1500 },
    { .name = "RepeatRate", .label = "Key Repeat Rate", .type = KT_MS, .off = 34, .min = 0, .max = 240 },
    { .name = "MouseAccel", .label = "Accelerated", .type = KT_BOOL, .off = 42, .size = 2, .mask = 0xFFFF, .min = NOR },
    { .name = "ClassicKeyboard", .label = "Classic keyboard (reserved)", .type = KT_INT, .off = 44, .size = 4, .min = NOR },
    { .name = "KeymapName", .label = "Default", .type = KT_STR, .off = 48, .size = 64, .min = NOR },
    { .name = "LeftHanded", .label = "Left-handed mouse", .type = KT_BOOL, .off = 115, .size = 1, .min = NOR },
    { .name = "SwitchEnabled", .label = "Enabled", .type = KT_BOOL, .chunk = 1, .off = 0, .size = 1, .min = NOR },
    { .name = "SwitchQual", .label = "Hotkey qualifiers", .type = KT_HEX, .chunk = 1, .off = 2, .size = 2, .min = 0, .max = 0xFFFF,
      .help = "0xFFFF = switcher off" },
    { .name = "SwitchCode", .label = "Hotkey code", .type = KT_HEX, .chunk = 1, .off = 4, .size = 2, .min = 0, .max = 0xFFFF,
      .help = "0xFFFF = qualifiers only" },
    { .name = "AltKeymap", .label = "Alternate", .type = KT_STR, .chunk = 1, .off = 6, .size = 64, .min = NOR },
};

/* Prefs_Default (prefs.c:562-583): "usa", ticks 1, double-click 0.5 s, delay 0.5 s, rate 0.04 s, MouseAccel 1, keymap
 * name "usa", buttons not swapped; KMS off, KMS_QUAL_DISABLE, KMS_CODE_NOKEY (libraries/kms.h:22-23), no alternate */
static void inp_init(PFile *pf)
{
    u8 *d = pf_need(pf, &inp_ch[0], NULL), *k = pf_need(pf, &inp_ch[1], NULL);
    if (!d || !k) return;
    memcpy(d, "usa", 3);
    d[17] = 1;
    apb_put(d + 22, 4, 500000);
    apb_put(d + 30, 4, 500000);
    apb_put(d + 38, 4, 40000);
    d[43] = 1;
    memcpy(d + 48, "usa", 3);
    k[2] = k[3] = k[4] = k[5] = 0xFF;
}

/* the reader (prefs.c:269-366): every INPT and KMSW in file order, a chunk's bytes (at most 116 / 70) over ONE buffer
 * cleared once (277; the KMSW buffer never: bug 2, zeros here), all fields then copied: a short chunk keeps the bytes
 * of the chunk before or zeros; of SwitchMouseButtons only its 4th byte (329). PRHD never read; an empty FORM PREF, a
 * file without chunk and (here not) a file that is no IFF are read without error (295). */
static u8 inpt_img[APB_INPT], kmsw_img[APB_KMSW];
static int inpt_seen, kmsw_seen;
static int inp_check(u32 id, const u8 *d, u32 n)
{
    if (!id) {
        memset(inpt_img, 0, sizeof(inpt_img));
        memset(kmsw_img, 0, sizeof(kmsw_img));
        inpt_seen = kmsw_seen = 0;
    } else if (id == PF_ID('I','N','P','T')) {
        memcpy(inpt_img, d, n < APB_INPT ? n : APB_INPT);
        inpt_seen = 1;
    } else {
        memcpy(kmsw_img, d, n < APB_KMSW ? n : APB_KMSW);
        kmsw_seen = 1;
    }
    return 0;
}

static void inp_after_load(PFile *pf)
{
    u8 *d;
    if (inpt_seen && (d = pf_resize(pf, &inp_ch[0], APB_INPT)) != NULL) {
        memcpy(d, inpt_img, APB_INPT);
        d[112] = d[113] = d[114] = 0;                 /* written 0, 0, 0, byte (prefs.c:393-396) */
    }
    if (kmsw_seen && (d = pf_resize(pf, &inp_ch[1], APB_KMSW)) != NULL) memcpy(d, kmsw_img, APB_KMSW);
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Input.catalog"    /* locale.c:12, numbers = input.cd order */
#include <libraries/commodities.h>
#define __NOLIBBASE__
#include <proto/commodities.h>
static struct Library *CxBase;

/* the keymaps (Prefs_ScanDirectory prefs.c:194-259): "American (Default)" = usa, then every file of DEVS:Keymaps but
 * #?.info and #?.dbg (main.c:27, 59), named by ExpandName (119-176), sorted by that name (181-192, 252-258) */
static const char *const exp_tab[][2] = {
    { "usa", "American" }, { "usa0", "American" }, { "us", "American" }, { "usx", "American" },
    { "col", "Colemak (US)" }, { "d", "Deutsch" }, { "b", "Belge" }, { "by", "Belarussian" }, { "br", "Brasileiro" },
    { "gb", "British" }, { "gbx", "British Extended" }, { "bg", "Bulgarian" }, { "cdn", "Canadien Fran\xe7" "ais" },
    { "cz", "Czech" }, { "dk", "Dansk" }, { "nl", "Dutch" }, { "dvx", "Dvorak" }, { "usa2", "Dvorak" },
    { "dvl", "Dvorak Left-handed" }, { "dvr", "Dvorak Right-handed" }, { "irl", "English Ireland" },
    { "e", "Espa\xf1ol" }, { "sp", "Espa\xf1ol no deadkeys" }, { "est", "Eesti" }, { "fin", "Finnish" },
    { "f", "Fran\xe7" "ais" }, { "il", "Hebrew" }, { "gr", "Hellenic" }, { "hr", "Hrvatski" }, { "is", "\xcdslenska" },
    { "i", "Italiana" }, { "la", "Latin American" }, { "lv", "Latvijas" }, { "lt", "Lietuvos" }, { "h", "Magyar" },
    { "n", "Norsk" }, { "pl", "Polski" }, { "p", "Portugu\xeas" }, { "ro", "Rom\xe2nesc" }, { "rus", "Russian" },
    { "ch1", "Schweizer" }, { "al", "Shqip" }, { "sk", "Slovak" }, { "ch2", "Suisse" }, { "s", "Svenskt" },
    { "tr", "T\xfcrk\xe7" "e" }, { "ua", "Ukranian" },
};
static const char *const type_tab[][2] = { { "amiga", "Amiga" }, { "pc104", "PC 104" }, { "pc105", "PC 105" }, { "sun", "Sun" } };

#define MAXMAPS 160
static char map_real[MAXMAPS][30], map_name[MAXMAPS][40];
static int nmaps;

static void expand(const char *real, char *out, int len)
{
    char pre[30];
    const char *sp = strchr(real, '_'), *type = NULL;
    unsigned i;
    snprintf(out, len, "%s", real);
    if (sp) {
        if (sp[1] == 'u' && sp[2] == 's') {
            snprintf(pre, sizeof(pre), "%.*s", (int)(sp - real), real);
            for (i = 0; i < SIZEOF(type_tab); i++) if (!strcmp(pre, type_tab[i][0])) { type = type_tab[i][1]; break; }
        }
        sp++;
    } else
        sp = real;
    for (i = 0; i < SIZEOF(exp_tab); i++)
        if (!Stricmp((STRPTR)exp_tab[i][0], (STRPTR)sp)) {
            if (type) snprintf(out, len, "%s (%s)", exp_tab[i][1], type);
            else snprintf(out, len, "%s", exp_tab[i][1]);
            break;
        }
}

static void scan_maps(void)
{
    BPTR lock;
    struct FileInfoBlock *fib;
    nmaps = 0;
    snprintf(map_real[0], 30, "usa");
    snprintf(map_name[0], 40, "American (Default)");
    nmaps = 1;
    if (!(lock = Lock((STRPTR)"DEVS:Keymaps", ACCESS_READ))) return;
    if ((fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(lock, fib))
            while (nmaps < MAXMAPS && ExNext(lock, fib)) {
                const char *f = (const char *)fib->fib_FileName;
                size_t n = strlen(f);
                if (fib->fib_DirEntryType >= 0) continue;
                if ((n > 5 && !Stricmp((STRPTR)(f + n - 5), (STRPTR)".info")) || (n > 4 && !Stricmp((STRPTR)(f + n - 4), (STRPTR)".dbg")))
                    continue;
                snprintf(map_real[nmaps], 30, "%s", f);
                expand(map_real[nmaps], map_name[nmaps], 40);
                nmaps++;
            }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(lock);
}

static const char *long_name(const char *real)
{
    int i;
    for (i = 0; i < nmaps; i++) if (!Stricmp((STRPTR)map_real[i], (STRPTR)real)) return map_name[i];
    return "";
}

static Object *maps_l, *def_t, *alt_t, *alt_set, *def_set, *sw_c, *hot_s, *rate_s, *delay_s, *dclick_s;
static Object *rate_t, *delay_t, *dclick_t;
static Bind *def_b, *alt_b, *rate_b, *delay_b, *dclick_b, *qual_b, *code_b;
static int hot_edited;
static char rate_txt[16], delay_txt[16], dclick_txt[16];

/* the slider texts (Stringify stringify.c:45-56): "%3.2fs", "%ldms", "%3.2fs" */
static void slider_texts(void)
{
    LONG v = 0;
    get(rate_s, MUIA_Numeric_Value, &v);
    snprintf(rate_txt, sizeof(rate_txt), "%ld.%02lds", (long)(12 - v) * 2 / 100, (long)((12 - v) * 2) % 100);
    set(rate_t, MUIA_Text_Contents, (ULONG)rate_txt);
    get(delay_s, MUIA_Numeric_Value, &v);
    snprintf(delay_txt, sizeof(delay_txt), "%ldms", 20 + 20 * (long)v);
    set(delay_t, MUIA_Text_Contents, (ULONG)delay_txt);
    get(dclick_s, MUIA_Numeric_Value, &v);
    snprintf(dclick_txt, sizeof(dclick_txt), "%ld.%02lds", (long)(2 + 2 * v) / 100, (long)(2 + 2 * v) % 100);
    set(dclick_t, MUIA_Text_Contents, (ULONG)dclick_txt);
}

HOOK(slider_func)
{
    LONG v = 0;
    char t[16];
    (void)h; (void)o; (void)args;
    get(rate_s, MUIA_Numeric_Value, &v);
    snprintf(t, sizeof(t), "%ld", (long)(12 - v) * 20);
    value_set(rate_b, t);
    get(delay_s, MUIA_Numeric_Value, &v);
    snprintf(t, sizeof(t), "%ld", 20 + (long)v * 20);
    value_set(delay_b, t);
    get(dclick_s, MUIA_Numeric_Value, &v);
    snprintf(t, sizeof(t), "%ld", 20 + (long)v * 20);
    value_set(dclick_b, t);
    slider_texts();
    return 0;
}
HOOKDEF(slider_hook, slider_func);

/* Set (and a double-click for Default): the list's active keymap (setFunction ipeditor.c:74-90, 364-375) */
HOOK(set_func)
{
    LONG a = -1;
    (void)h; (void)o;
    get(maps_l, MUIA_List_Active, &a);
    if (a < 0 || a >= nmaps) return 0;
    value_set(args[0] ? alt_b : def_b, map_real[a]);
    set(args[0] ? alt_t : def_t, MUIA_Text_Contents, (ULONG)map_name[a]);
    return 0;
}
HOOKDEF(set_hook, set_func);

/* the Set buttons ghosted until a keymap is chosen, the alternate one while switching is off (92-130) */
static void ghost(void)
{
    LONG a = -1, on = 0;
    get(maps_l, MUIA_List_Active, &a);
    get(sw_c, MUIA_Selected, &on);
    set(def_set, MUIA_Disabled, a < 0);
    set(alt_set, MUIA_Disabled, !on || a < 0);
    set(alt_t, MUIA_Disabled, !on);
    set(hot_s, MUIA_Disabled, !on);
}
HOOK(ghost_func) { (void)h; (void)o; (void)args; ghost(); return 0; }
HOOKDEF(ghost_hook, ghost_func);
HOOK(hot_func) { (void)h; (void)o; (void)args; hot_edited = 1; return 0; }
HOOKDEF(hot_hook, hot_func);

static const char *tabs[3], *speed_lab[4];

static Object *slider_row(Object **s, Object **t, LONG max)
{
    *s = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, max, MUIA_Slider_Quiet, TRUE, MUIA_CycleChain, 1, End;
    *t = TextObject, MUIA_Text_Contents, "", MUIA_FixWidthTxt, "0000ms", End;
    DoMethod(*s, MUIM_Notify, MUIA_Numeric_Value, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&slider_hook);
    return HGroup, Child, *s, Child, *t, End;
}

static Object *page(Page *p)
{
    static const LONG speed_id[] = { 13, 14, 15, 0 };
    Object *rate_g, *delay_g, *dclick_g, *accel, *left;
    int i;
    p->wintitle = TR(0, "Input Preferences");
    if (!CxBase) CxBase = OpenLibrary((STRPTR)"commodities.library", 37);
    tabs[0] = TR(3, "Keyboard"); tabs[1] = TR(2, "Mouse"); tabs[2] = NULL;
    speed_lab[0] = "Slow"; speed_lab[1] = "Normal"; speed_lab[2] = "Fast"; speed_lab[3] = NULL;
    TRL(speed_lab, speed_id);
    scan_maps();
    maps_l = ListObject, InputListFrame, MUIA_List_AutoVisible, TRUE, End;
    for (i = 0; i < nmaps; i++) DoMethod(maps_l, MUIM_List_InsertSingle, (ULONG)map_name[i], MUIV_List_Insert_Sorted);
    {   /* the list is sorted by the long name: the real names follow it */
        static char rr[MAXMAPS][30], nn[MAXMAPS][40];
        int j, k;
        for (j = 0; j < nmaps; j++) {
            char *e = NULL;
            DoMethod(maps_l, MUIM_List_GetEntry, j, (ULONG)&e);
            for (k = 0; k < nmaps; k++)
                if (e && !strcmp(map_name[k], e) && map_real[k][0]) break;
            snprintf(nn[j], 40, "%s", e ? e : "");
            snprintf(rr[j], 30, "%s", k < nmaps ? map_real[k] : "");
            if (k < nmaps) map_real[k][0] = 0;
        }
        memcpy(map_real, rr, sizeof(rr));
        memcpy(map_name, nn, sizeof(nn));
    }
    def_b = bind(p, "KeymapName", NULL, AD_VALUE, NULL);
    alt_b = bind(p, "AltKeymap", NULL, AD_VALUE, NULL);
    rate_b = bind(p, "RepeatRate", NULL, AD_VALUE, NULL);
    delay_b = bind(p, "RepeatDelay", NULL, AD_VALUE, NULL);
    dclick_b = bind(p, "DoubleClick", NULL, AD_VALUE, NULL);
    qual_b = bind(p, "SwitchQual", NULL, AD_VALUE, NULL);
    code_b = bind(p, "SwitchCode", NULL, AD_VALUE, NULL);
    def_t = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Weight, 255, End;
    alt_t = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Weight, 255, MUIA_Disabled, TRUE, End;
    def_set = SimpleButton((STRPTR)TR(18, "Set"));
    alt_set = SimpleButton((STRPTR)TR(18, "Set"));
    set(def_set, MUIA_Disabled, TRUE);
    set(alt_set, MUIA_Disabled, TRUE);
    DoMethod(def_set, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&set_hook, 0);
    DoMethod(alt_set, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&set_hook, 1);
    sw_c = MUI_MakeObject(MUIO_Checkmark, NULL);
    bind(p, "SwitchEnabled", sw_c, AD_CHECK, NULL);
    hot_s = StringObject, StringFrame, MUIA_Disabled, TRUE, MUIA_CycleChain, 1, End;
    DoMethod(hot_s, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&hot_hook);
    DoMethod(maps_l, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&ghost_hook);
    DoMethod(sw_c, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&ghost_hook);
    rate_g = slider_row(&rate_s, &rate_t, 12);
    delay_g = slider_row(&delay_s, &delay_t, 74);
    dclick_g = slider_row(&dclick_s, &dclick_t, 199);
    accel = MUI_MakeObject(MUIO_Checkmark, NULL);
    bind(p, "MouseAccel", accel, AD_CHECK, NULL);
    left = MUI_MakeObject(MUIO_Checkmark, NULL);
    bind(p, "LeftHanded", left, AD_CHECK, NULL);
    {
        Object *lv = ListviewObject, MUIA_Listview_List, maps_l, End;
        DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
                 (ULONG)&set_hook, 0);
        return VGroup,
            Child, RegisterGroup(tabs),
                /* Keyboard (ipeditor.c:173-263) */
                Child, HGroup,
                    Child, VGroup, GroupFrameT(TR(10, "Type")), MUIA_Weight, 50,
                        Child, lv,
                        Child, ColGroup(3),
                            Child, Label1(TR(16, "Default")), Child, def_t, Child, def_set,
                            Child, Label1(TR(17, "Alternate")), Child, alt_t, Child, alt_set,
                            End,
                        End,
                    Child, VGroup, MUIA_Weight, 55,
                        Child, HGroup, GroupFrameT(TR(8, "Key Repeat Rate")), Child, rate_g, End,
                        Child, HGroup, GroupFrameT(TR(7, "Key Repeat Delay")), Child, delay_g, End,
                        Child, ColGroup(2), GroupFrameT(TR(19, "Layout switching")),
                            Child, Label1(TR(20, "Enabled")), Child, HGroup, Child, sw_c, Child, HSpace(0), End,
                            Child, Label1(TR(21, "Hotkey")), Child, hot_s,
                            End,
                        Child, VGroup, GroupFrameT(TR(9, "Test")), Child, StringObject, StringFrame, End, End,
                        Child, HVSpace,
                        End,
                    End,
                /* Mouse (264-291) */
                Child, VGroup,
                    Child, VGroup, GroupFrameT(TR(4, "Mouse Speed")),
                        Child, cycle(p, "MouseSpeed", speed_lab),
                        Child, HGroup, Child, HSpace(0), Child, Label1(TR(5, "Accelerated")), Child, accel, End,
                        End,
                    Child, VGroup, GroupFrameT(TR(11, "Mouse buttons")),
                        Child, ColGroup(2),
                            Child, Label1(TR(6, "Double-Click Delay")), Child, dclick_g,
                            Child, Label1(TR(12, "Left-handed mouse")), Child, HGroup, Child, left, Child, HSpace(0), End,
                            End,
                        End,
                    End,
                End,
            Child, apw_buttons(p),
            End;
    }
}

/* the gadgets from the values (InputPrefs2Gadgets ipeditor.c:492-564) */
static void after(Page *p)
{
    char t[160];
    unsigned q = (unsigned)strtoul(value_get(qual_b), NULL, 0), c = (unsigned)strtoul(value_get(code_b), NULL, 0);
    u8 *d = pf_find(&p->st.pf, &inp_ch[0], NULL);
    const char *km = value_get(def_b);
    if (d) {
        nnset(rate_s, MUIA_Numeric_Value, apb_rate_slider(d + 34));
        nnset(delay_s, MUIA_Numeric_Value, apb_delay_slider(d + 26, 74));
        nnset(dclick_s, MUIA_Numeric_Value, apb_delay_slider(d + 18, 199));
        if (!*km) km = (const char *)d;        /* ip_Keymap when ip_KeymapName is empty (519-520) */
    }
    slider_texts();
    set(def_t, MUIA_Text_Contents, (ULONG)long_name(km));
    set(alt_t, MUIA_Text_Contents, (ULONG)long_name(value_get(alt_b)));
    t[0] = 0;
    if (q != 0xFFFF) apw_qual_text(q, t, sizeof(t));
    if (c != 0xFFFF && q != 0xFFFF) snprintf(t + strlen(t), sizeof(t) - strlen(t), "%s0x%02X", t[0] ? " " : "", c);
    nnset(hot_s, MUIA_String_Contents, (ULONG)t);
    hot_edited = 0;
    ghost();
}

/* Save, Use, Test: what Gadgets2InputPrefs writes (399-490) */
static int before(Page *p)
{
    u8 *d = pf_find(&p->st.pf, &inp_ch[0], NULL), *k = pf_find(&p->st.pf, &inp_ch[1], NULL);
    if (d) apb_input_gui_write(d, k);
    if (k && hot_edited) {
        char *t = NULL;
        IX ix;
        memset(&ix, 0, sizeof(ix));
        ix.ix_Version = IX_VERSION;
        get(hot_s, MUIA_String_Contents, &t);
        if (!CxBase || !t || ParseIX((STRPTR)t, &ix)) {
            apb_put(k + 2, 2, 0xFFFF);           /* KMS_QUAL_DISABLE, KMS_CODE_NOKEY (470-475) */
            apb_put(k + 4, 2, 0xFFFF);
        } else {
            apb_put(k + 2, 2, ix.ix_Qualifier);
            apb_put(k + 4, 2, ix.ix_Code ? ix.ix_Code : 0xFFFF);   /* 479-486 */
        }
    }
    return 1;
}

static void ex(void)
{
    if (CxBase) CloseLibrary(CxBase);
    CxBase = NULL;
}
#endif

static const Module mod = {
    .name = "Input_Apollo", .title = "Input", .version = "0.1", .kind = MK_IFF, .file = "input.prefs",
    .editor = "SYS:Prefs/Input", .icon_tool = "SYS:Prefs/Input",
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_VARCHUNKS | MF_AFTERLOAD | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT, .check_chunk = inp_check, .after_load = inp_after_load,
    .chunks = inp_ch, .nchunks = SIZEOF(inp_ch), .keys = inp_keys, .nkeys = SIZEOF(inp_keys), .init = inp_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Input Preferences", .after = AFTER(after), .before_write = BEFORE(before),
    .exit = EXIT(ex),
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Input 1.2",
        "Keyboard and mouse settings of ApolloOS (input.prefs): keymap and layout switching, key repeat, mouse speed, double-click, left-handed mouse.",
           "ApolloOS")
AP_MODULE(mod, Input_Apollo, "0.1 (25.11.2026)")

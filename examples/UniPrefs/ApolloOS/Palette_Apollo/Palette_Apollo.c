/* Palette_Apollo - palette.prefs as the ApolloOS Palette editor (SYS:Prefs/Palette, "Palette 1.6 (07.01.2020)",
 * AROS workbench/prefs/palette, git 6230dc2a) edits it: 8 colours and the 12 pens the system draws with, one set
 * for 4-colour screens and one for more colours. Page laid out like the editor: the pen list, the 4/multicolour
 * cycle, the colour fields and the colour adjuster. Spec with every source line:
 * docs/palette-apollo-spec-2026-11-25.md. Original bugs not copied (spec numbers):
 *  1 a multicolour pen of 8 or more read from a file is written as value + 0xFEF8 (prefs.c:227-231): kept as read;
 *  2 its ILBM CMAP reader is never reached (prefs.c:108-163, an else after a StopChunk that succeeds): not offered;
 *  3 the 4/multicolour cycle does not move the frame and the adjuster to the new set's colour (palette.c:150-177):
 *    they follow here;
 *  4 a new palette sets the adjuster to rgb[row] instead of rgb[0..2] (palette.c:420-422): the pen's colour here.
 */
#include "kit.h"
#include "apollo_spw.h"

/* big-endian words (pf_get/pf_put are not in the module API) */
static unsigned pa_w(const u8 *p) { return (unsigned)p[0] << 8 | p[1]; }
static void pa_pw(u8 *p, unsigned v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }

static const PChunkSel pa_ch[] = { { PF_ID('P','A','L','T'), 400, 0, 0, 0 } };   /* prefs/palette.h:71-77 */

#define PA_NPENS 12                    /* NUMDRIPENS (intuition/screens.h:323) = MAXPENS (prefs.h:18) */
#define PA_COLORS 144                  /* pap_Colors: ColorSpec { index, r, g, b } */

/* the multicolour pens: 4..7 are written as 4 + PEN_C3 - 4 (0xFEFC..0xFEFF) and read back (prefs.c:145-155,
 * 227-231; PEN_C3 = 0xFEFC, intuition/screens.h:328) */
static const char *const pa_p8n[] = { "0", "1", "2", "3", "4", "5", "6", "7", NULL };
static const s32 pa_p8v[] = { 0, 1, 2, 3, 0xFEFC, 0xFEFD, 0xFEFE, 0xFEFF };

#define PA_COLOR(i) { .name = "Color" #i, .label = "Color " #i, .type = KT_RGB, .off = PA_COLORS + 8 * (i) + 2, \
                      .size = 6, .min = NOR }
#define PA_PEN4(i, n, l) { .name = "Pen4." n, .label = l, .type = KT_INT, .off = 16 + 2 * (i), .size = 2, .min = 0, .max = 3 }
#define PA_PEN8(i, n, l) { .name = "Pen8." n, .label = l, .type = KT_ENUM, .off = 80 + 2 * (i), .size = 2, \
                           .names = pa_p8n, .values = pa_p8v, .min = NOR }
/* the DrawInfo pens in their order, as the editor's list shows them (paleditor.c:46-63, catalogs/palette.cd) */
#define PA_PENS(set) \
    PA_PEN##set(0, "Detail", "Detail Pen"), PA_PEN##set(1, "Block", "Block Pen"), PA_PEN##set(2, "Text", "Text Pen"), \
    PA_PEN##set(3, "Shine", "Shine Pen"), PA_PEN##set(4, "Shadow", "Shadow Pen"), PA_PEN##set(5, "Fill", "Fill Pen"), \
    PA_PEN##set(6, "FillText", "Fill Text Pen"), PA_PEN##set(7, "Background", "Background Pen"), \
    PA_PEN##set(8, "HighlightText", "Highlight Text Pen"), PA_PEN##set(9, "BarDetail", "Bar Detail Pen"), \
    PA_PEN##set(10, "BarBlock", "Bar Block Pen"), PA_PEN##set(11, "BarTrim", "Bar Trim Pen")

static const Key pa_keys[] = {
    PA_COLOR(0), PA_COLOR(1), PA_COLOR(2), PA_COLOR(3), PA_COLOR(4), PA_COLOR(5), PA_COLOR(6), PA_COLOR(7),
    PA_PENS(4), PA_PENS(8),
};
#define PA_K_PEN4 8
#define PA_K_PEN8 (8 + PA_NPENS)

/* Prefs_Default (prefs.c:371-393): pap_Reserved 0; both pen sets defaultpen8 (prefs.c:40) then ~0 from pen 12 on;
 * the colours of defaultcolor (prefs.c:43-54): 8 entries, index 65535 after them, the rest 0 */
static void pa_init(PFile *pf)
{
    static const u8 pens[PA_NPENS] = { 1, 0, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 };
    static const u16 rgb[8][3] = {
        { 0xAAAA, 0xAAAA, 0xAAAA }, { 0x0000, 0x0000, 0x0000 }, { 0xFFFF, 0xFFFF, 0xFFFF }, { 0x6666, 0x8888, 0xBBBB },
        { 0xEEEE, 0x4444, 0x4444 }, { 0x5555, 0xDDDD, 0x5555 }, { 0x0000, 0x4444, 0xDDDD }, { 0xEEEE, 0x9999, 0x0000 },
    };
    int i, j;
    u8 *d = pf_need(pf, &pa_ch[0], NULL);
    if (!d) return;
    for (i = 0; i < 32; i++) {
        pa_pw(d + 16 + 2 * i, i < PA_NPENS ? pens[i] : 0xFFFF);
        pa_pw(d + 80 + 2 * i, i < PA_NPENS ? pens[i] : 0xFFFF);
    }
    for (i = 0; i < 8; i++) {
        pa_pw(d + PA_COLORS + 8 * i, i);
        for (j = 0; j < 3; j++) pa_pw(d + PA_COLORS + 8 * i + 2 + 2 * j, rgb[i][j]);
    }
    pa_pw(d + PA_COLORS + 64, 0xFFFF);
}

/* the reader (prefs.c:104-161): the first PALT is the only one looked at; another size than 400 is an error */
static int pa_seen;
static int pa_check(u32 id, const u8 *d, u32 n)
{
    (void)d;
    if (!id) { pa_seen = 0; return 0; }
    if (pa_seen++) return 1;
    return n == 400 ? 0 : -1;
}

/* after every read: a multicolour pen 4..7 is held as 0xFEFC..0xFEFF, as the editor writes it (prefs.c:227-231) */
static void pa_after_load(PFile *pf)
{
    u32 n;
    int i;
    u8 *d = pf_find(pf, &pa_ch[0], &n);
    if (!d || n < 400) return;
    for (i = 0; i < PA_NPENS; i++) {
        unsigned v = pa_w(d + 80 + 2 * i);
        if (v >= 4 && v <= 7) pa_pw(d + 80 + 2 * i, v + 0xFEF8);
    }
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Palette.catalog"   /* locale.c:12; numbers: catalogs/palette.cd in order from 0 */

static Bind *pa_cb[8], *pa_pb[2][PA_NPENS];
static Object *pa_list, *pa_cyc, *pa_adj, *pa_field[8];
static int pa_set = 1, pa_row, pa_frame = -1, pa_quiet;
static const char *pa_names[PA_NPENS + 1];
static const char *pa_modes[3];

static ULONG pa_hex2(const char *s)
{
    int v = 0, i;
    for (i = 0; i < 2; i++) {
        int c = s[i];
        v = v * 16 + (c >= 'a' ? c - 'a' + 10 : c >= 'A' ? c - 'A' + 10 : c - '0');
    }
    return (ULONG)v;
}

static void pa_rgb(int c, ULONG *rgb)
{
    const char *t = (c >= 0 && c < 8 && pa_cb[c]) ? value_get(pa_cb[c]) : "#000000";
    int j;
    if (*t == '#') t++;
    for (j = 0; j < 3; j++) rgb[j] = pa_hex2(t + 2 * j) * 0x01010101UL;
}

/* the colour a pen of the shown set uses: 0..7 */
static int pa_pen(int set, int pen)
{
    const char *t = pa_pb[set][pen] ? value_get(pa_pb[set][pen]) : "0";
    int v = atoi(t);
    return v < 0 ? 0 : v > 7 ? 7 : v;
}

/* the selected pen's colour framed, the adjuster on it (setcolor_func mode 3, palette.c:208-252) */
static void pa_select(void)
{
    int c = pa_pen(pa_set, pa_row), i;
    ULONG rgb[3];
    for (i = 0; i < 8; i++)
        if (pa_field[i]) set(pa_field[i], MUIA_Frame, i == c ? MUIV_Frame_ReadList : MUIV_Frame_None);
    pa_frame = c;
    pa_rgb(c, rgb);
    pa_quiet = 1;
    if (pa_adj) set(pa_adj, MUIA_Coloradjust_RGB, (ULONG)rgb);
    pa_quiet = 0;
}

static void pa_fields(void)
{
    int i;
    for (i = 0; i < 8; i++) {
        ULONG rgb[3];
        pa_rgb(i, rgb);
        if (pa_field[i]) set(pa_field[i], MUIA_Colorfield_RGB, (ULONG)rgb);
    }
}

/* the list (mode 1), a colour field (mode 3), the adjuster (mode 2), the cycle (mode 4) */
HOOK(pa_row_func)
{
    LONG r = 0;
    (void)h; (void)o; (void)args;
    get(pa_list, MUIA_List_Active, &r);
    if (r < 0 || r >= PA_NPENS) return 0;
    pa_row = (int)r;
    pa_select();
    return 0;
}
HOOKDEF(pa_row_hook, pa_row_func);

HOOK(pa_field_func)
{
    char t[4];
    (void)h; (void)o;
    snprintf(t, sizeof(t), "%d", (int)args[0]);
    if (pa_pb[pa_set][pa_row]) value_set(pa_pb[pa_set][pa_row], t);
    pa_select();
    return 0;
}
HOOKDEF(pa_field_hook, pa_field_func);

HOOK(pa_adj_func)
{
    ULONG *rgb = NULL;
    char t[10];
    int c = pa_pen(pa_set, pa_row);
    (void)h; (void)o; (void)args;
    if (pa_quiet || !pa_adj) return 0;
    get(pa_adj, MUIA_Coloradjust_RGB, &rgb);
    if (!rgb || !pa_cb[c]) return 0;
    snprintf(t, sizeof(t), "#%02lX%02lX%02lX", (unsigned long)(rgb[0] >> 24), (unsigned long)(rgb[1] >> 24),
             (unsigned long)(rgb[2] >> 24));
    value_set(pa_cb[c], t);
    if (pa_field[c]) set(pa_field[c], MUIA_Colorfield_RGB, (ULONG)rgb);   /* the live colour (SetRGB32, palette.c:195) */
    return 0;
}
HOOKDEF(pa_adj_hook, pa_adj_func);

HOOK(pa_cyc_func)
{
    LONG a = 1;
    int i;
    (void)h; (void)o; (void)args;
    get(pa_cyc, MUIA_Cycle_Active, &a);
    pa_set = a ? 1 : 0;
    for (i = 4; i < 8; i++) if (pa_field[i]) set(pa_field[i], MUIA_ShowMe, pa_set ? TRUE : FALSE);
    pa_select();                        /* bug 3 */
    return 0;
}
HOOKDEF(pa_cyc_hook, pa_cyc_func);

static Object *pa_page(Page *p)
{
    static const LONG ids[PA_NPENS] = { 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
    static const char *const def[PA_NPENS] = { "Detail Pen", "Block Pen", "Text Pen", "Shine Pen", "Shadow Pen",
        "Fill Pen", "Fill Text Pen", "Background Pen", "Highlight Text Pen", "Bar Detail Pen", "Bar Block Pen",
        "Bar Trim Pen" };
    struct Screen *scr = NULL;
    Object *grid, *row, *right;
    int i, deep = 1;
    p->wintitle = TR(0, "Palette Preferences");
    for (i = 0; i < PA_NPENS; i++) pa_names[i] = TR(ids[i], def[i]);
    pa_names[PA_NPENS] = NULL;
    pa_modes[0] = TR(14, "4 Color Settings");
    pa_modes[1] = TR(15, "Multicolor Settings");
    pa_modes[2] = NULL;
    for (i = 0; i < 8; i++) pa_cb[i] = bind(p, pa_keys[i].name, NULL, AD_VALUE, NULL);
    for (i = 0; i < PA_NPENS; i++) {
        pa_pb[0][i] = bind(p, pa_keys[PA_K_PEN4 + i].name, NULL, AD_VALUE, NULL);
        pa_pb[1][i] = bind(p, pa_keys[PA_K_PEN8 + i].name, NULL, AD_VALUE, NULL);
    }
    /* a screen of more than 2 planes: the cycle, at Multicolor, and 8 fields; else 4 (palette.c:497-513) */
    if (win) get(win, MUIA_Window_Screen, &scr);
    if (scr && scr->RastPort.BitMap && scr->RastPort.BitMap->Depth <= 2) deep = 0;
    pa_set = deep;
    pa_row = 0;
    pa_list = ListObject, InputListFrame, MUIA_List_SourceArray, (ULONG)pa_names, MUIA_List_Active, 0, End;
    grid = ColGroup(4), TextFrame, MUIA_Group_Spacing, 1, MUIA_Weight, 20, End;   /* COLUMNCOUNT 4 (palette.c:38) */
    for (i = 0; i < 8; i++) {
        ULONG rgb[3] = { 0, 0, 0 };
        pa_field[i] = (i < 4 || deep) ? ColorfieldObject, MUIA_Frame, MUIV_Frame_None, MUIA_Colorfield_RGB, (ULONG)rgb,
            MUIA_InputMode, MUIV_InputMode_RelVerify, End : NULL;
        if (pa_field[i] && grid) {
            DoMethod(grid, OM_ADDMEMBER, (ULONG)pa_field[i]);
            DoMethod(pa_field[i], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook,
                     (ULONG)&pa_field_hook, i);
        }
    }
    pa_cyc = deep ? CycleObject, MUIA_Cycle_Entries, (ULONG)pa_modes, MUIA_Cycle_Active, 1, End : NULL;
    pa_adj = ColoradjustObject, End;
    if (!pa_list || !grid || !pa_adj) return NULL;
    right = VGroup, End;
    if (right) {
        if (pa_cyc) DoMethod(right, OM_ADDMEMBER, (ULONG)pa_cyc);
        DoMethod(right, OM_ADDMEMBER, (ULONG)grid);
        DoMethod(right, OM_ADDMEMBER, (ULONG)pa_adj);
    }
    DoMethod(pa_list, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&pa_row_hook);
    DoMethod(pa_adj, MUIM_Notify, MUIA_Coloradjust_RGB, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&pa_adj_hook);
    if (pa_cyc)
        DoMethod(pa_cyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
                 (ULONG)&pa_cyc_hook);
    row = apw_buttons(p);
    return VGroup,
        Child, HGroup, GroupFrame, MUIA_Background, MUII_ButtonBack,          /* palette.c:307-318 */
            Child, ListviewObject, MUIA_Listview_List, pa_list, End,
            Child, BalanceObject, End,
            Child, right,
            End,
        Child, row,
        End;
}

static void pa_after(Page *p)
{
    (void)p;
    pa_fields();
    pa_select();
}

/* Gadgets2PalPrefs at every export (paleditor.c:265-282): entry 8 of the page's palette is its end marker
 * (paleditor.c:303), written as colour index 0xFFFF */
static int pa_before(Page *p)
{
    u8 *d = pf_need(&p->st.pf, &pa_ch[0], NULL);
    if (d) pa_pw(d + PA_COLORS + 64, 0xFFFF);
    return 1;
}

static void pa_exit(void)
{
    int i;
    pa_list = pa_cyc = pa_adj = NULL;
    for (i = 0; i < 8; i++) pa_field[i] = NULL, pa_cb[i] = NULL;
    memset(pa_pb, 0, sizeof(pa_pb));
    apw_pg = NULL;
    apw_revert = NULL;
}
#endif

static const Module mod = {
    .name = "Palette_Apollo", .title = "Palette", .version = "0.1", .kind = MK_IFF, .file = "palette.prefs",
    .editor = "SYS:Prefs/Palette",
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_VARCHUNKS | MF_AFTERLOAD | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_NEED_CHUNK, .check_chunk = pa_check, .after_load = pa_after_load,
    .catalog = APW_SPW_CATALOG_NAME, .cat_load = 11, .cat_save = 10, .txt_load = "Import", .txt_save = "Export",
    .chunks = pa_ch, .nchunks = SIZEOF(pa_ch), .keys = pa_keys, .nkeys = SIZEOF(pa_keys), .init = pa_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(pa_page), .wintitle = "Palette Preferences", .after = AFTER(pa_after),
    .before_write = BEFORE(pa_before), .exit = EXIT(pa_exit),
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS Palette 1.6",
           "The 8 screen colours and the 12 pens the system draws with, for 4-colour screens and for more colours (palette.prefs).",
           "ApolloOS")
AP_MODULE(mod, Palette_Apollo, "0.1 (25.11.2026)")

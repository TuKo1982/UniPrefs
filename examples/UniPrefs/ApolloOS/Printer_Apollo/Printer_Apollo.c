/* Printer_Apollo - printer.prefs (units 1-9: printer1-9.prefs) as ApolloOS Prefs/Printer 0.1 (31.1.2011) edits
 * it: driver, port, paper, text and graphics settings in one file of four chunks. Spec:
 * docs/printer-apollo-spec-2026-11-25.md; "file:line" are the ApolloOS sources (workbench/prefs/printer, git
 * 6230dc2a). Our own code: no AROS source is copied. */
#include "kit.h"
#include "pra.h"

enum { CH_TXT, CH_UNT, CH_DEV, CH_GFX };
/* FORM PREF, PRHD 6 (zeros), PTXT 64, PUNT 56, PDEV 52, PGFX 38 in this order (prefs.c:219-316) */
static const PChunkSel ch[] = {
    [CH_TXT] = { PF_ID('P','T','X','T'), PRA_TXT, 0, 0, 0 },
    [CH_UNT] = { PF_ID('P','U','N','T'), PRA_UNT, 0, 0, 0 },
    [CH_DEV] = { PF_ID('P','D','E','V'), PRA_DEV, 0, 0, 0 },
    [CH_GFX] = { PF_ID('P','G','F','X'), PRA_GFX, 0, 0, 0 },
};

static const char *const n_port[] = { "Parallel", "Serial", NULL };
static const char *const n_ptype[] = { "Fanfold", "Single", NULL };
/* the Paper Size cycle (editor.c:44-60), stored as its position << 4 (editor.c:645) */
static const char *const n_psize[] = { "USLetter", "USLegal", "80Column", "132Column", "Custom", "A0", "A1", "A2",
                                       "A3", "A4", "A5", "A6", "A7", "A8", NULL };
static const char *const n_pitch[] = { "Pica", "Elite", "Fine", NULL };
static const char *const n_spacing[] = { "SixLPI", "EightLPI", NULL };
static const char *const n_quality[] = { "Draft", "Letter", NULL };
static const char *const n_aspect[] = { "Portrait", "Landscape", NULL };
static const char *const n_shade[] = { "BlackWhite", "Greyscale", "Color", "Greyscale2", NULL };
static const char *const n_image[] = { "Positive", "Negative", NULL };
static const char *const n_dim[] = { "Ignore", "Bounded", "Absolute", "Pixel", "Multiply", NULL };
static const char *const n_dither[] = { "Ordered", "Halftone", "FloydSteinberg", NULL };

static const Key keys[] = {
    { .name = "Driver", .label = "Driver", .type = KT_STR, .chunk = CH_TXT, .off = 16, .size = 30, .min = NOR,
      .help = "A file of DEVS:Printers" },
    { .name = "Port", .label = "Port", .type = KT_ENUM, .chunk = CH_TXT, .off = 46, .size = 1, .names = n_port,
      .min = NOR },
    { .name = "PaperType", .label = "Paper type", .type = KT_ENUM, .chunk = CH_TXT, .off = 48, .size = 2,
      .names = n_ptype, .min = NOR },
    { .name = "PaperSize", .label = "Paper size", .type = KT_ENUM, .chunk = CH_TXT, .off = 50, .size = 2, .mask = 0xF0,
      .names = n_psize, .min = NOR, .help = "Stored as its position x 16 (US_LETTER 0x00 .. EURO_A8 0xD0)" },
    { .name = "PaperLength", .label = "Lines per page", .type = KT_INT, .chunk = CH_TXT, .off = 52, .size = 2,
      .min = NOR },
    { .name = "Pitch", .label = "Pitch", .type = KT_ENUM, .chunk = CH_TXT, .off = 54, .size = 2, .names = n_pitch,
      .min = NOR },
    { .name = "Spacing", .label = "Spacing", .type = KT_ENUM, .chunk = CH_TXT, .off = 56, .size = 2,
      .names = n_spacing, .min = NOR },
    { .name = "LeftMargin", .label = "Left margin", .type = KT_INT, .chunk = CH_TXT, .off = 58, .size = 2,
      .min = NOR },
    { .name = "RightMargin", .label = "Right margin", .type = KT_INT, .chunk = CH_TXT, .off = 60, .size = 2,
      .min = NOR },
    { .name = "Quality", .label = "Quality", .type = KT_ENUM, .chunk = CH_TXT, .off = 62, .size = 2,
      .names = n_quality, .min = NOR },
    { .name = "DeviceUnit", .label = "Device unit", .type = KT_INT, .chunk = CH_UNT, .off = 16, .size = 4,
      .flags = KF_SIGNED, .min = NOR, .help = "The unit of the port device" },
    { .name = "OpenDeviceFlags", .label = "OpenDevice flags", .type = KT_HEX, .chunk = CH_UNT, .off = 20, .size = 4,
      .min = NOR },
    { .name = "DeviceName", .label = "Device", .type = KT_STR, .chunk = CH_UNT, .off = 24, .size = 32, .min = NOR,
      .help = "parallel, serial, printtofile, usbparallel or a custom device" },
    { .name = "UnitNum", .label = "Printer unit", .type = KT_INT, .chunk = CH_DEV, .off = 16, .size = 4,
      .flags = KF_SIGNED, .min = NOR },
    { .name = "UnitName", .label = "Name", .type = KT_STR, .chunk = CH_DEV, .off = 20, .size = 32, .min = NOR },
    { .name = "Aspect", .label = "Aspect", .type = KT_ENUM, .chunk = CH_GFX, .off = 16, .size = 2,
      .names = n_aspect, .min = NOR },
    { .name = "Shade", .label = "Shade", .type = KT_ENUM, .chunk = CH_GFX, .off = 18, .size = 2, .names = n_shade,
      .min = NOR },
    { .name = "Image", .label = "Image", .type = KT_ENUM, .chunk = CH_GFX, .off = 20, .size = 2, .names = n_image,
      .min = NOR },
    { .name = "Threshold", .label = "Threshold", .type = KT_INT, .chunk = CH_GFX, .off = 22, .size = 2,
      .flags = KF_SIGNED, .min = NOR, .help = "The window shows 1-15" },
    { .name = "ColorCorrect", .label = "Colour correction", .type = KT_INT, .chunk = CH_GFX, .off = 24, .size = 1,
      .min = NOR, .help = "Not in the window, which writes 0" },
    { .name = "Dimensions", .label = "Dimensions", .type = KT_ENUM, .chunk = CH_GFX, .off = 25, .size = 1,
      .names = n_dim, .min = NOR },
    { .name = "Dithering", .label = "Dithering", .type = KT_ENUM, .chunk = CH_GFX, .off = 26, .size = 1,
      .names = n_dither, .min = NOR },
    { .name = "CenterImage", .label = "Center image", .type = KT_BOOL, .chunk = CH_GFX, .off = 28, .size = 2,
      .mask = 1, .min = NOR },
    { .name = "IntegerScaling", .label = "Integer scaling", .type = KT_BOOL, .chunk = CH_GFX, .off = 28, .size = 2,
      .mask = 2, .min = NOR },
    { .name = "AntiAlias", .label = "Anti-alias", .type = KT_BOOL, .chunk = CH_GFX, .off = 28, .size = 2, .mask = 4,
      .min = NOR },
    { .name = "Density", .label = "Density", .type = KT_INT, .chunk = CH_GFX, .off = 30, .size = 1, .min = NOR,
      .help = "The window shows 1-7" },
    { .name = "PrintMaxWidth", .label = "Maximum width (1/10 in)", .type = KT_INT, .chunk = CH_GFX, .off = 32,
      .size = 2, .min = NOR },
    { .name = "PrintMaxHeight", .label = "Maximum height (1/10 in)", .type = KT_INT, .chunk = CH_GFX, .off = 34,
      .size = 2, .min = NOR },
    { .name = "PrintXOffset", .label = "X offset (1/10 in)", .type = KT_INT, .chunk = CH_GFX, .off = 36, .size = 1,
      .min = NOR },
    { .name = "PrintYOffset", .label = "Y offset (1/10 in)", .type = KT_INT, .chunk = CH_GFX, .off = 37, .size = 1,
      .min = NOR },
};

#if !defined(AP_PLUGIN)
const char *start_arg(const char *name);     /* the host's (src/state.c) */
#endif

/* the unit UniPrefs was started for (UNIT=n): Prefs_Default(unit) of that unit's file (editor.c:850) */
static int start_unit(void)
{
    const char *u = start_arg("UNIT");
    long n = u ? strtol(u, NULL, 10) : 0;
    return n > 0 && n < PRA_UNITS ? (int)n : 0;
}

static void pr_defaults(PFile *pf, int unit)
{
    u8 *t = pf_need(pf, &ch[CH_TXT], NULL), *u = pf_need(pf, &ch[CH_UNT], NULL);
    u8 *d = pf_need(pf, &ch[CH_DEV], NULL), *g = pf_need(pf, &ch[CH_GFX], NULL);
    if (t && u && d && g) pra_default(t, u, d, g, unit);
}

static void init(PFile *pf)
{
    pr_defaults(pf, start_unit());
}

/* a chunk of another size than its structure's is passed over (prefs.c:120-159) */
static int check_chunk(u32 id, const u8 *data, u32 size)
{
    (void)data;
    return id && (int)size != pra_size_of(id);
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Printer.catalog"         /* locale.c:12, numbers = printer.cd order */
#define PW_CAT "System/Classes/Zune/PrefsWindow.catalog"   /* the buttons (prefswindow.c:61) */

static Page *pp;
static Bind *b_driver, *b_port, *b_dev, *b_unit, *b_maxw, *b_maxh, *b_xo, *b_yo;
static Object *o_unitcyc, *o_drvlist, *o_drvtext, *o_portcyc, *o_custom, *o_devstr, *o_units, *o_maxw, *o_maxh;
static Object *o_xo, *o_yo, *o_offunits, *o_psize, *o_test;
static char unitlab[PRA_UNITS][32];
static const char *unitlabp[PRA_UNITS + 1];
static char drvname[64], shown[4][16];
static int cur_unit, quiet;
static const char *ulabels[] = { "in", "mm", "pt", NULL };     /* editor.c:66-71 */

static long keyval(const char *key)
{
    char v[40];
    if (key_get(&pp->st, key_find(pp->m, key), v, sizeof(v))) return 0;
    return strtol(v, NULL, 0);
}

static int units_now(void)
{
    LONG u = 0;
    get(o_units, MUIA_Cycle_Active, &u);
    return (int)u;
}

/* the size and offset strings in the units cycle's unit (editor.c:549-592, 757-769); a size of a listed paper is
 * shown, ghosted, instead of the stored one */
static void show_sizes(void)
{
    long w, h, ps = keyval("PaperSize") << 4;
    LONG act = 0;
    int u = units_now(), i;
    Bind *bs[4] = { b_maxw, b_maxh, b_xo, b_yo };
    Object *os[4] = { o_maxw, o_maxh, o_xo, o_yo };
    get(o_psize, MUIA_Cycle_Active, &act);
    ps = act << 4;
    for (i = 0; i < 4; i++) {
        long v = strtol(value_get(bs[i]), NULL, 10);
        if (i < 2 && act != 4) {
            pra_paper((unsigned)ps, &w, &h);
            v = i ? h : w;
        }
        pra_to_text(u, v, shown[i], sizeof(shown[i]));
        nnset(os[i], MUIA_String_Contents, (ULONG)shown[i]);
    }
    nnset(o_maxw, MUIA_Disabled, act != 4);
    nnset(o_maxh, MUIA_Disabled, act != 4);
    nnset(o_offunits, MUIA_Text_Contents, (ULONG)ulabels[u]);
}

/* a size or offset typed: taken in the cycle's unit; one not edited keeps its value (bug 3 not copied) */
static void take_sizes(void)
{
    Bind *bs[4] = { b_maxw, b_maxh, b_xo, b_yo };
    Object *os[4] = { o_maxw, o_maxh, o_xo, o_yo };
    int i;
    for (i = 0; i < 4; i++) {
        char *s = NULL, t[16];
        long v;
        get(os[i], MUIA_String_Contents, &s);
        if (!s || !strcmp(s, shown[i])) continue;
        v = pra_from_text(units_now(), s);
        snprintf(t, sizeof(t), "%ld", i < 2 ? (long)(v & 0xFFFF) : (long)(v & 0xFF));
        value_set(bs[i], t);
        snprintf(shown[i], sizeof(shown[i]), "%s", s);
    }
}

/* the Port cycle, the custom box and the device string from the device name (editor.c:712, 724-743) */
static void show_port(void)
{
    const char *dev = value_get(b_dev);
    int port = pra_port_of(dev);
    quiet = 1;
    if (port >= 0) {
        nnset(o_portcyc, MUIA_Cycle_Active, port);
        set(o_custom, MUIA_Selected, FALSE);
        nnset(o_devstr, MUIA_String_Contents, (ULONG)"");
    } else {
        nnset(o_portcyc, MUIA_Cycle_Active, strcmp(value_get(b_port), "Serial") ? 0 : 1);
        set(o_custom, MUIA_Selected, TRUE);
        nnset(o_devstr, MUIA_String_Contents, (ULONG)dev);
    }
    quiet = 0;
}

/* the device name and pt_Port from the Port cycle and the custom string (editor.c:616-640) */
static void take_port(void)
{
    LONG port = 0;
    ULONG custom = 0;
    char *s = NULL;
    get(o_portcyc, MUIA_Cycle_Active, &port);
    get(o_custom, MUIA_Selected, &custom);
    value_set(b_port, pra_pt_port(port) ? "Serial" : "Parallel");
    if (custom) {
        get(o_devstr, MUIA_String_Contents, &s);
        value_set(b_dev, s ? s : "");
    } else
        value_set(b_dev, pra_device_of(port));
}

/* DEVS:Printers, files only, no icons, no #?.dbg (editor.c:240-279) */
static void fill_drivers(void)
{
    BPTR lock = Lock((STRPTR)"DEVS:Printers", ACCESS_READ);
    struct FileInfoBlock *fib;
    if (!lock) return;
    if ((fib = AllocDosObject(DOS_FIB, NULL)) != NULL) {
        if (Examine(lock, fib))
            while (ExNext(lock, fib)) {
                const char *n = (const char *)fib->fib_FileName;
                size_t l = strlen(n);
                if (fib->fib_DirEntryType >= 0) continue;
                if (l > 5 && !Stricmp((STRPTR)n + l - 5, (STRPTR)".info")) continue;
                if (l > 4 && !Stricmp((STRPTR)n + l - 4, (STRPTR)".dbg")) continue;
                DoMethod(o_drvlist, MUIM_List_InsertSingle, (ULONG)n, MUIV_List_Insert_Sorted);
            }
        FreeDosObject(DOS_FIB, fib);
    }
    UnLock(lock);
}

HOOK(drv_func)                               /* a driver clicked: its file name (Refresh, editor.c:879-882) */
{
    char *s = NULL;
    (void)h; (void)o; (void)args;
    DoMethod(o_drvlist, MUIM_List_GetEntry, MUIV_List_GetEntry_Active, (ULONG)&s);
    if (!s) return 0;
    snprintf(drvname, sizeof(drvname), "%.29s", s);   /* bug 2 not copied: at most the 29 characters pt_Driver holds */
    set(o_drvtext, MUIA_Text_Contents, (ULONG)drvname);
    value_set(b_driver, drvname);
    return 0;
}
HOOKDEF(drv_hook, drv_func);

HOOK(port_func)
{
    (void)h; (void)o; (void)args;
    if (!quiet) take_port();
    return 0;
}
HOOKDEF(port_hook, port_func);

HOOK(size_func)                              /* units or paper size changed (Refresh), a size typed */
{
    (void)h; (void)o;
    if (quiet) return 0;
    take_sizes();
    if (args[0]) show_sizes();
    return 0;
}
HOOKDEF(size_hook, size_func);

/* a unit's file as the editor reads it on a unit change (Sync, editor.c:824-864): ENV:, then ENVARC:, each read on
 * top of the values shown (prefs.c:81-84) and needing a PTXT (211); none: Prefs_Default(unit), changed */
static u32 be32(const u8 *d) { return ((u32)d[0] << 24) | ((u32)d[1] << 16) | ((u32)d[2] << 8) | d[3]; }

static int unit_merge(PFile *pf, const char *path)
{
    u8 *buf, *d;
    u32 len, n, pos, id;
    int c, txt = 0;
    if (!io_load(path, &buf, &len)) return 0;
    if (len < 12 || be32(buf) != PF_ID('F','O','R','M') || be32(buf + 8) != PF_ID('P','R','E','F')) {
        free(buf);
        return 0;
    }
    if (be32(buf + 4) + 8 < len) len = be32(buf + 4) + 8;
    for (pos = 12; pos + 8 <= len; pos += 8 + n + (n & 1)) {   /* each chunk in file order: the last one wins */
        id = be32(buf + pos);
        n = be32(buf + pos + 4);
        if (n > len - pos - 8) break;
        for (c = 0; c < 4; c++)
            if (id == ch[c].id && n == ch[c].size && (d = pf_need(pf, &ch[c], NULL)) != NULL) {
                memcpy(d, buf + pos + 8, n);
                if (c == CH_TXT) txt = 1;
            }
    }
    free(buf);
    return txt;
}

HOOK(unit_func)
{
    LONG u = 0;
    ModState n;
    char path[64], file[24];
    u8 *b;
    int ok, changed = 0;
    (void)h; (void)o; (void)args;
    if (quiet || !pp) return 0;
    get(o_unitcyc, MUIA_Cycle_Active, &u);
    if (u == cur_unit) return 0;
    if (page_collect(pp)) return 0;
    take_port();
    take_sizes();
    page_collect(pp);
    memset(&n, 0, sizeof(n));
    n.m = pp->m;
    pf_init(&n.pf);
    if (!(b = malloc(pp->st.pf.len))) return 0;
    memcpy(b, pp->st.pf.data, pp->st.pf.len);
    if (!pf_take(&n.pf, b, pp->st.pf.len)) return 0;
    if (u) snprintf(file, sizeof(file), "printer%ld.prefs", (long)u);
    else snprintf(file, sizeof(file), "printer.prefs");
    n.file = u ? strdup(file) : NULL;
    snprintf(path, sizeof(path), "ENV:Sys/%s", file);
    ok = unit_merge(&n.pf, path);
    if (!ok) {
        snprintf(path, sizeof(path), "ENVARC:Sys/%s", file);
        ok = unit_merge(&n.pf, path);
    }
    if (!ok) {
        pr_defaults(&n.pf, (int)u);
        changed = 1;
    } else {
        u8 *d = pf_need(&n.pf, &ch[CH_DEV], NULL);
        if (d) pra_w32(d + 16, (unsigned long)u);      /* devunit->pd_UnitNum = unit (858) */
    }
    cur_unit = (int)u;
    page_reload(pp, &n, changed);
    return 0;
}
HOOKDEF(unit_hook, unit_func);

HOOK(test_func)                              /* Test: written to ENV: now, Cancel puts the old file back */
{
    (void)h; (void)o; (void)args;
    if (pp) page_test(pp);
    return 0;
}
HOOKDEF(test_hook, test_func);

static Object *num_str(void)
{
    return StringObject, StringFrame, MUIA_String_Format, MUIV_String_Format_Right, MUIA_String_Accept, "0123456789",
        MUIA_CycleChain, 1, End;
}

static Object *dec_str(void)
{
    return StringObject, StringFrame, MUIA_String_Format, MUIV_String_Format_Right, MUIA_String_Accept, ".0123456789",
        MUIA_CycleChain, 1, End;
}

static Object *bstr(Page *p, const char *key, Object *o)
{
    bind(p, key, o, AD_STRING, NULL);
    return o;
}

static Object *bslider(Page *p, const char *key, LONG lo, LONG hi)
{
    Object *s = SliderObject, SliderFrame, MUIA_Slider_Horiz, TRUE, MUIA_Numeric_Min, lo, MUIA_Numeric_Max, hi,
        MUIA_CycleChain, 1, End;
    bind(p, key, s, AD_SLIDER, NULL);
    return s;
}

static Object *bcheck(Page *p, const char *key)
{
    Object *c = MUI_MakeObject(MUIO_Checkmark, NULL);
    bind(p, key, c, AD_CHECK, NULL);
    return c;
}

static const char *L(LONG id, const char *def) { return TR(id, def); }

static Object *page(Page *p)
{
    static const char *pages[3], *ports[5], *ptypes[3], *quals[3], *aspects[3], *shades[5], *images[3], *dims[6],
        *dithers[4];
    static const char *psizes[] = { "US Letter", "US Legal", "80 Column", "132 Column", "Custom", "A0", "A1", "A2",
                                    "A3", "A4", "A5", "A6", "A7", "A8", NULL };
    static const char *pitches[] = { "10 cpi (Pica)", "12 cpi (Elite)", "17.1 cpi (Fine)", NULL };
    static const char *spacings[] = { "6 lpi", "8 lpi", NULL };
    Object *g, *punit;
    int i;
    pp = p;
    cur_unit = start_unit();
    p->wintitle = L(0, "Printer Preferences");
    pages[0] = L(2, "Driver"); pages[1] = L(3, "Settings"); pages[2] = NULL;
    ports[0] = L(10, "Parallel"); ports[1] = L(11, "Serial"); ports[2] = L(12, "Print to file");
    ports[3] = L(13, "USB Printer"); ports[4] = NULL;
    ptypes[0] = L(33, "Fanfold"); ptypes[1] = L(34, "Single"); ptypes[2] = NULL;
    quals[0] = L(35, "Draft (72 dpi)"); quals[1] = L(36, "Letter (240 dpi)"); quals[2] = NULL;
    aspects[0] = L(37, "Portrait"); aspects[1] = L(38, "Landscape"); aspects[2] = NULL;
    shades[0] = L(39, "Black & White"); shades[1] = L(40, "Greyscape"); shades[2] = L(41, "Color");
    shades[3] = L(42, "Greyscape 2"); shades[4] = NULL;
    images[0] = L(43, "Positive"); images[1] = L(44, "Negative"); images[2] = NULL;
    dims[0] = L(45, "Ignore"); dims[1] = L(46, "Bounded"); dims[2] = L(47, "Absolute"); dims[3] = L(48, "Pixel");
    dims[4] = L(49, "Multiply"); dims[5] = NULL;
    dithers[0] = L(50, "Ordered"); dithers[1] = L(51, "Halftone"); dithers[2] = L(52, "Floyd-Steinberg");
    dithers[3] = NULL;
    for (i = 0; i < PRA_UNITS; i++) {                    /* MSG_PRINTER_DEVICE_UNIT "Unit %d" (editor.c:223-227) */
        const char *f = L(9, "Unit %d"), *q = strchr(f, '%');
        if (!q || q[1] != 'd' || strchr(q + 1, '%')) f = "Unit %d";
        snprintf(unitlab[i], sizeof(unitlab[i]), f, i);
        unitlabp[i] = unitlab[i];
    }
    unitlabp[PRA_UNITS] = NULL;
    b_driver = bind(p, "Driver", NULL, AD_VALUE, NULL);
    b_port = bind(p, "Port", NULL, AD_VALUE, NULL);
    b_dev = bind(p, "DeviceName", NULL, AD_VALUE, NULL);
    b_maxw = bind(p, "PrintMaxWidth", NULL, AD_VALUE, NULL);
    b_maxh = bind(p, "PrintMaxHeight", NULL, AD_VALUE, NULL);
    b_xo = bind(p, "PrintXOffset", NULL, AD_VALUE, NULL);
    b_yo = bind(p, "PrintYOffset", NULL, AD_VALUE, NULL);
    g = VGroup,
        Child, HGroup,
            Child, LLabel1(L(6, "Printer Unit:")),
            Child, o_unitcyc = CycleObject, MUIA_Cycle_Entries, (ULONG)unitlabp, End,
            Child, LLabel1(L(5, "Name:")),
            Child, bstr(p, "UnitName", StringObject, StringFrame, MUIA_String_MaxLen, 32, MUIA_CycleChain, 1, End),
            End,
        Child, RegisterGroup(pages),
            Child, HGroup,
                Child, VGroup,
                    Child, CLabel(L(4, "Select Driver:")),
                    Child, ListviewObject, MUIA_Listview_List, o_drvlist = ListObject, InputListFrame,
                        MUIA_List_ConstructHook, MUIV_List_ConstructHook_String,
                        MUIA_List_DestructHook, MUIV_List_DestructHook_String, MUIA_List_AdjustWidth, TRUE, End, End,
                    End,
                Child, BalanceObject, End,
                Child, VGroup,
                    Child, o_drvtext = TextObject, MUIA_Text_Contents, (ULONG)"generic", End,
                    Child, HGroup,
                        Child, o_portcyc = CycleObject, MUIA_Cycle_Entries, (ULONG)ports, End,
                        Child, HVSpace,
                        Child, Label(L(7, "Unit:")),
                        Child, punit = num_str(),
                        End,
                    Child, HGroup,
                        Child, o_custom = MUI_MakeObject(MUIO_Checkmark, NULL),
                        Child, Label(L(8, "Custom device:")),
                        Child, o_devstr = StringObject, StringFrame, MUIA_String_Format, MUIV_String_Format_Right,
                            MUIA_String_MaxLen, 32, End,
                        End,
                    Child, HVSpace,
                    End,
                End,
            Child, HGroup,
                Child, ColGroup(2),
                    Child, LLabel(L(14, "Paper Type:")), Child, cycle(p, "PaperType", ptypes),
                    Child, LLabel(L(15, "Paper Size:")), Child, o_psize = cycle(p, "PaperSize", psizes),
                    Child, o_units = CycleObject, MUIA_Cycle_Entries, (ULONG)ulabels, End,
                    Child, HGroup, Child, o_maxw = dec_str(), Child, CLabel("x"), Child, o_maxh = dec_str(), End,
                    Child, LLabel(L(16, "Quality:")), Child, cycle(p, "Quality", quals),
                    Child, LLabel(L(17, "Pitch:")), Child, cycle(p, "Pitch", pitches),
                    Child, LLabel(L(18, "Spacing:")), Child, cycle(p, "Spacing", spacings),
                    Child, LLabel(L(19, "Left Margin:")), Child, bstr(p, "LeftMargin", num_str()),
                    Child, LLabel(L(20, "Right Margin:")), Child, bstr(p, "RightMargin", num_str()),
                    Child, LLabel(L(21, "Lines per Page:")), Child, bstr(p, "PaperLength", num_str()),
                    Child, LLabel(L(22, "Density:")), Child, bslider(p, "Density", 1, 7),
                    End,
                Child, ColGroup(2),
                    Child, LLabel(L(23, "Aspect:")), Child, cycle(p, "Aspect", aspects),
                    Child, LLabel(L(24, "Shade:")), Child, cycle(p, "Shade", shades),
                    Child, LLabel(L(25, "Image:")), Child, cycle(p, "Image", images),
                    Child, LLabel(L(26, "Threshold:")), Child, bslider(p, "Threshold", 1, 15),
                    Child, LLabel(L(27, "Dithering:")), Child, cycle(p, "Dithering", dithers),
                    Child, LLabel(L(28, "Dimensions:")), Child, cycle(p, "Dimensions", dims),
                    Child, HGroup, Child, LLabel(L(29, "Offset (")), Child, o_offunits = LLabel("mm"),
                        Child, LLabel("): "), End,
                    Child, HGroup, Child, o_xo = dec_str(), Child, CLabel("x"), Child, o_yo = dec_str(), End,
                    Child, LLabel(L(30, "Center Image:")), Child, bcheck(p, "CenterImage"),
                    Child, LLabel(L(31, "AntiAlias:")), Child, bcheck(p, "AntiAlias"),
                    Child, LLabel(L(32, "Integer Scaling:")), Child, bcheck(p, "IntegerScaling"),
                    End,
                End,
            End,
        Child, HGroup, Child, o_test = SimpleButton(cat_str(PW_CAT, 0, "_Test")), Child, HSpace(0), End,
        End;
    if (!g) return NULL;
    bind(p, "DeviceUnit", punit, AD_STRING, NULL);
    fill_drivers();
    DoMethod(o_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    DoMethod(o_drvlist, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&drv_hook);
    DoMethod(o_portcyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&port_hook);
    DoMethod(o_custom, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&port_hook);
    DoMethod(o_devstr, MUIM_Notify, MUIA_String_Contents, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&port_hook);
    DoMethod(o_custom, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, o_portcyc, 3, MUIM_Set, MUIA_Disabled,
             MUIV_TriggerValue);
    DoMethod(o_custom, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, o_devstr, 3, MUIM_Set, MUIA_Disabled,
             MUIV_NotTriggerValue);
    DoMethod(o_units, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&size_hook, 1);
    DoMethod(o_psize, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&size_hook, 1);
    {
        Object *os[4];
        os[0] = o_maxw; os[1] = o_maxh; os[2] = o_xo; os[3] = o_yo;
        for (i = 0; i < 4; i++)
            DoMethod(os[i], MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
                     (ULONG)&size_hook, 0);
    }
    DoMethod(o_unitcyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&unit_hook);
    return g;
}

static void after(Page *p)
{
    pp = p;
    quiet = 1;
    snprintf(drvname, sizeof(drvname), "%s", value_get(b_driver));
    nnset(o_drvlist, MUIA_List_Active, MUIV_List_Active_Off);
    set(o_drvtext, MUIA_Text_Contents, (ULONG)drvname);
    nnset(o_unitcyc, MUIA_Cycle_Active, cur_unit);
    quiet = 0;
    show_port();
    quiet = 1;
    show_sizes();
    quiet = 0;
}

/* Save, Use, Test (ExportFH -> Gadgets2PrinterPrefs, editor.c:597-684): every field from its gadget */
static int before(Page *p)
{
    int i;
    char g[400], err[200];
    u8 *t, *gf;
    LONG act = 0;
    take_port();
    take_sizes();
    if (page_collect(p)) return 0;
    for (i = 0; i < p->nb; i++) {
        Bind *b = &p->b[i];
        bind_text(b, g, sizeof(g));
        if (key_set(&p->st, b->k, g, err, sizeof(err))) return 0;
    }
    t = pf_need(&p->st.pf, &ch[CH_TXT], NULL);
    gf = pf_need(&p->st.pf, &ch[CH_GFX], NULL);
    if (!t || !gf) return 0;
    get(o_psize, MUIA_Cycle_Active, &act);
    pra_w16(t + 50, (unsigned)act << 4);                 /* pt_PaperSize = position << 4 (645) */
    if (act != 4) {                                       /* UpdatePrintMax (647): a listed paper's size */
        long w, h;
        pra_paper((unsigned)act << 4, &w, &h);
        pra_w16(gf + 32, (unsigned)w);
        pra_w16(gf + 34, (unsigned)h);
    }
    gf[24] = 0;                                           /* pg_ColorCorrect = 0 (662) */
    gf[28] = 0;
    gf[29] &= 7;                                          /* the three flags alone (666-669) */
    p->st.changed = 1;
    return 1;
}

static void pr_exit(void)
{
    o_unitcyc = o_drvlist = o_drvtext = o_portcyc = o_custom = o_devstr = o_units = o_maxw = o_maxh = NULL;
    o_xo = o_yo = o_offunits = o_psize = NULL;
    b_driver = b_port = b_dev = b_unit = b_maxw = b_maxh = b_xo = b_yo = NULL;
    pp = NULL;
}
#endif /* AP_NO_GUI */

static const Module mod = {
    .name = "Printer_Apollo", .title = "Printer", .version = "0.1", .kind = MK_IFF, .file = "printer.prefs",
    .editor = "SYS:Prefs/Printer",
    /* prefseditor class: Use = ENV, Save = Use then ENVARC, plain Open(MODE_NEWFILE), no protection bits
     * (prefseditor.c:337-367, 411-442); the reader never looks at PRHD (prefs.c:88-108) */
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_NEED_CHUNK | XF_UNITS,
    .check_chunk = check_chunk,
    .catalog = "System/Classes/Zune/SystemPrefsWindow.catalog", .cat_load = 11, .cat_save = 10,
    .txt_load = "Import", .txt_save = "Export", .icon_tool = "SYS:Prefs/Printer",
    .chunks = ch, .nchunks = SIZEOF(ch), .keys = keys, .nkeys = SIZEOF(keys), .init = init,
    .categories = AP_CATEGORY_APOLLOOS,  /* an editor of ApolloOS itself: that category only */
    .page = PAGE(page), .wintitle = "Printer Preferences", .after = AFTER(after), .before_write = BEFORE(before),
    .exit = EXIT(pr_exit),
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS Printer 0.1",
           "Printer driver, port, paper, text and graphics settings of units 0-9 of ApolloOS (printer.prefs, printer1-9.prefs).",
           "ApolloOS")
AP_MODULE(mod, Printer_Apollo, "0.1 (25.11.2026)")

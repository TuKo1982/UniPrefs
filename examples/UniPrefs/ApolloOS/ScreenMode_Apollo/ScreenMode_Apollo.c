/* ScreenMode_Apollo - screenmode.prefs as ApolloOS Prefs/ScreenMode 1.12 (10.08.2021) edits it: the Workbench
 * display mode, size, depth and autoscroll. Spec: docs/screenmode-apollo-spec-2026-11-25.md; "file:line" are the
 * ApolloOS sources (workbench/prefs/screenmode, git 6230dc2a). Our own code: no AROS source is copied. */
#include "kit.h"
#include "sma.h"

/* FORM PREF, PRHD 6 (zeros), SCRM 28 (prefs.c:123-200). The reader (prefs.c:53-119) stops at the first SCRM
 * (StopChunk + one ParseIFF), never looks at PRHD, reads up to 28 bytes into a zeroed struct (a short chunk gives
 * zeros after its end) and fails without a SCRM. */
static const PChunkSel scrm_ch[] = { { PF_ID('S','C','R','M'), SMA_SIZE, 0, 0, 0 } };
static const Key scrm_keys[] = {
    { .name = "DisplayID", .label = "Display mode ID", .type = KT_HEX, .off = SMA_OFF_ID, .size = 4, .min = NOR,
      .help = "The display mode (0xFFFFFFFF = none)" },
    { .name = "Width", .label = "Width (-1 = default)", .type = KT_INT, .off = SMA_OFF_W, .size = 2,
      .flags = KF_SIGNED, .min = NOR, .help = "-1 = the mode's nominal width" },
    { .name = "Height", .label = "Height (-1 = default)", .type = KT_INT, .off = SMA_OFF_H, .size = 2,
      .flags = KF_SIGNED, .min = NOR, .help = "-1 = the mode's nominal height" },
    { .name = "Depth", .label = "Depth (bits)", .type = KT_INT, .off = SMA_OFF_DEPTH, .size = 2, .min = NOR },
    { .name = "AutoScroll", .label = "Autoscroll", .type = KT_BOOL, .off = SMA_OFF_CTRL, .size = 2, .mask = 1,
      .min = NOR },
};

#ifndef AP_NO_GUI
#include <graphics/displayinfo.h>
#include <graphics/modeid.h>
#include <intuition/preferences.h>
#include <devices/timer.h>
#define CATALOG "System/Prefs/ScreenMode.catalog"      /* locale.c:12, numbers = screenmode.cd order */

/* the Workbench screen's mode and GetPrefs' Workbench size (prefs.c:265-284); intuition.library is opened here
 * when UniPrefs runs from the CLI */
static void sma_wb(unsigned long *id, unsigned *w, unsigned *h, unsigned *depth)
{
    struct Library *own = NULL;
    struct Screen *s;
    struct Preferences *pr;
    *id = SMA_INVALID;
    *w = *h = *depth = 0;
    if (!IntuitionBase) {
        own = OpenLibrary((STRPTR)"intuition.library", 39);
        if (!own) return;
        IntuitionBase = (void *)own;
    }
    if ((pr = AllocMem(sizeof(*pr), MEMF_CLEAR)) != NULL) {
        GetPrefs(pr, sizeof(*pr));
        *w = pr->wb_Width;
        *h = pr->wb_Height;
        *depth = pr->wb_Depth;
        FreeMem(pr, sizeof(*pr));
    }
    if ((s = LockPubScreen(NULL)) != NULL) {
        *id = GetVPModeID(&s->ViewPort);
        UnlockPubScreen(NULL, s);
    }
    if (own) {
        IntuitionBase = NULL;
        CloseLibrary(own);
    }
}
#else
static void sma_wb(unsigned long *id, unsigned *w, unsigned *h, unsigned *depth)
{
    *id = SMA_INVALID;            /* the host tests: no public screen, GetPrefs of a cleared struct */
    *w = *h = *depth = 0;
}
#endif

static void scrm_init(PFile *pf)
{
    unsigned long id;
    unsigned w, h, d;
    u8 *p = pf_need(pf, &scrm_ch[0], NULL);
    sma_wb(&id, &w, &h, &d);
    if (p) sma_default(p, id, w, h, d);
}

/* a SCRM of any size was taken (MF_VARCHUNKS): the editor read it into a zeroed 28-byte struct (prefs.c:56, 73) */
static void scrm_after_load(PFile *pf)
{
    pf_resize(pf, &scrm_ch[0], SMA_SIZE);
}

#ifndef AP_NO_GUI
/* ---- the window (smeditor.c:123-152, smselector.c, smproperties.c, smattributes.c) ---- */
#define SMA_MAXMODES 256
static Page *sp;
static Bind *b_id, *b_w, *b_h, *b_d, *b_as;
static Object *o_list, *o_props, *o_wstr, *o_hstr, *o_wdef, *o_hdef, *o_depth, *o_as, *o_attrs;
static Object *o_vw, *o_vh, *o_minw, *o_minh, *o_maxw, *o_maxh, *o_cols, *o_fh, *o_fk, *o_feat;
static ULONG *m_ids;
static char (*m_names)[32];
static int m_n;
static ULONG cur_id = INVALID_ID;
static long def_w, def_h, min_w, min_h, max_w = 16368, max_h = 16384;
static int var_depth = 1, quiet;
static unsigned cur_maxd = 8;
static char t_attr[9][16], t_feat[600], t_hex[9];

HOOK(disp_func)
{
    char **a = (char **)o;
    LONG i = (LONG)args;
    (void)h;
    if (args) {
        i--;
        snprintf(t_hex, sizeof(t_hex), "%08lx", (unsigned long)m_ids[i]);   /* smselector.c:73 */
        a[0] = t_hex;
        a[1] = m_names[i];
    } else {
        a[0] = (char *)TR(7, "Mode ID");
        a[1] = (char *)TR(8, "Description");
    }
    return 0;
}
HOOKDEF(disp_hook, disp_func);

/* the list: every mode of the display database but the default monitor's, with a name, DIPF_IS_WB, available and
 * with dimensions (smselector.c:103-145) */
static void fill_modes(void)
{
    ULONG id = INVALID_ID;
    struct NameInfo ni;
    struct DisplayInfo di;
    struct DimensionInfo dim;
    DisplayInfoHandle hd;
    m_n = 0;
    while ((id = NextDisplayInfo(id)) != INVALID_ID && m_n < SMA_MAXMODES) {
        if ((id & MONITOR_ID_MASK) == DEFAULT_MONITOR_ID) continue;
        if (!(hd = FindDisplayInfo(id))) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&ni, sizeof(ni), DTAG_NAME, 0)) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&di, sizeof(di), DTAG_DISP, 0)) continue;
        if (!(di.PropertyFlags & DIPF_IS_WB) || di.NotAvailable) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, 0)) continue;
        m_ids[m_n] = id;
        memcpy(m_names[m_n], ni.Name, sizeof(m_names[0]));
        m_names[m_n][31] = 0;
        DoMethod(o_list, MUIM_List_InsertSingle, (ULONG)(m_n + 1), MUIV_List_Insert_Bottom);
        m_n++;
    }
}

static void set_num(Object *o, long v)
{
    char t[16];
    snprintf(t, sizeof(t), "%ld", v);
    nnset(o, MUIA_String_Contents, (ULONG)t);
}

static long get_num(Object *o)
{
    char *s = NULL;
    get(o, MUIA_String_Contents, &s);
    return s ? atol(s) : 0;
}

/* "Mode Attributes" (smattributes.c:210-333) */
static void show_attrs(ULONG id)
{
    struct DisplayInfo di;
    struct DimensionInfo dim;
    struct MonitorInfo mi;
    int have_di = GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof(di), DTAG_DISP, id) != 0;
    unsigned long hz, khz;
    int i;
    for (i = 0; i < 9; i++) t_attr[i][0] = 0;
    if (GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, id)) {
        snprintf(t_attr[0], 16, "%ld", (long)(dim.Nominal.MaxX - dim.Nominal.MinX + 1));
        snprintf(t_attr[1], 16, "%ld", (long)(dim.Nominal.MaxY - dim.Nominal.MinY + 1));
        snprintf(t_attr[2], 16, "%d", (int)dim.MinRasterWidth);
        snprintf(t_attr[3], 16, "%d", (int)dim.MinRasterHeight);
        snprintf(t_attr[4], 16, "%d", (int)dim.MaxRasterWidth);
        snprintf(t_attr[5], 16, "%d", (int)dim.MaxRasterHeight);
        snprintf(t_attr[6], 16, "%lu", sma_colors(dim.MaxDepth));
    }
    if (have_di && GetDisplayInfoData(NULL, (UBYTE *)&mi, sizeof(mi), DTAG_MNTR, id)
        && sma_rates(mi.TotalColorClocks, mi.TotalRows, &hz, &khz)) {
        snprintf(t_attr[7], 16, "%luHz", hz);
        snprintf(t_attr[8], 16, "%lukHz", khz);
    }
    set(o_vw, MUIA_Text_Contents, (ULONG)t_attr[0]);
    set(o_vh, MUIA_Text_Contents, (ULONG)t_attr[1]);
    set(o_minw, MUIA_Text_Contents, (ULONG)t_attr[2]);
    set(o_minh, MUIA_Text_Contents, (ULONG)t_attr[3]);
    set(o_maxw, MUIA_Text_Contents, (ULONG)t_attr[4]);
    set(o_maxh, MUIA_Text_Contents, (ULONG)t_attr[5]);
    set(o_cols, MUIA_Text_Contents, (ULONG)t_attr[6]);
    set(o_fh, MUIA_Text_Contents, (ULONG)t_attr[7]);
    set(o_fk, MUIA_Text_Contents, (ULONG)t_attr[8]);
    t_feat[0] = 0;
    if (have_di) {
        static const ULONG fl[7] = { DIPF_IS_LACE, DIPF_IS_ECS, DIPF_IS_DUALPF, DIPF_IS_GENLOCK, DIPF_IS_DRAGGABLE,
                                     DIPF_IS_PANELLED, DIPF_IS_BEAMSYNC };
        static const char *const fe[7] = { "Interlaced\n", "Requires ECS\n", "Dual playfields\n", "Supports genlock\n",
                                           "Draggable\n", "Panelled for scan conversion\n",
                                           "Supports beam synchronization\n" };
        for (i = 0; i < 7; i++)
            if (di.PropertyFlags & fl[i]) {
                size_t n = strlen(t_feat);
                snprintf(t_feat + n, sizeof(t_feat) - n, "%s", TR(15 + i, fe[i]));
            }
    }
    set(o_feat, MUIA_Floattext_Text, (ULONG)t_feat);
    set(o_attrs, MUIA_Disabled, id == INVALID_ID);
}

/* MUIA_ScreenModeProperties_DisplayID (smproperties.c:223-337) */
static void props_id(ULONG id)
{
    struct DimensionInfo dim;
    ULONG sel = 0, lo, hi;
    long w, h;
    unsigned dlo, dhi;
    int cap;
    quiet = 1;
    if (!GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, id)) {
        id = BestModeID(TAG_DONE);
        nnset(o_wdef, MUIA_Selected, TRUE);
        nnset(o_hdef, MUIA_Selected, TRUE);
    }
    if (GetDisplayInfoData(NULL, (UBYTE *)&dim, sizeof(dim), DTAG_DIMS, id)) {
        def_w = dim.Nominal.MaxX - dim.Nominal.MinX + 1;
        def_h = dim.Nominal.MaxY - dim.Nominal.MinY + 1;
        min_w = dim.MinRasterWidth;
        min_h = dim.MinRasterHeight;
        max_w = dim.MaxRasterWidth;
        max_h = dim.MaxRasterHeight;
        get(o_wdef, MUIA_Selected, &sel);
        w = sel ? def_w : sma_adjust(get_num(o_wstr), min_w, max_w);
        get(o_hdef, MUIA_Selected, &sel);
        h = sel ? def_h : sma_adjust(get_num(o_hstr), min_h, max_h);
        cur_maxd = dim.MaxDepth;
        sma_depth_range(dim.MaxDepth, &dlo, &dhi, &var_depth);
        get(o_depth, MUIA_Numeric_Value, &lo);
        hi = var_depth ? (lo > dhi ? dhi : lo) : dhi;
        SetAttrs(o_depth, MUIA_NoNotify, TRUE, MUIA_Numeric_Min, dlo, MUIA_Numeric_Max, dhi, MUIA_Numeric_Value, hi,
                 MUIA_Disabled, !var_depth, TAG_DONE);
    } else {
        id = INVALID_ID;
        w = get_num(o_wstr);
        h = get_num(o_hstr);
    }
    cap = max_w > def_w || max_h > def_h;
    cur_id = id;
    set(o_props, MUIA_Disabled, id == INVALID_ID);
    if (id == INVALID_ID) {
        nnset(o_wdef, MUIA_Selected, TRUE);
        nnset(o_hdef, MUIA_Selected, TRUE);
    } else {
        get(o_hdef, MUIA_Selected, &sel);
        set(o_hstr, MUIA_Disabled, sel);
        get(o_wdef, MUIA_Selected, &sel);
        set(o_wstr, MUIA_Disabled, sel);
    }
    set_num(o_wstr, w);
    set_num(o_hstr, h);
    SetAttrs(o_as, MUIA_NoNotify, TRUE, MUIA_Disabled, !cap, MUIA_Selected, cap, TAG_DONE);
    quiet = 0;
}

/* MUIA_ScreenModeProperties_Width / _Height (smproperties.c:346-376): -1 = the nominal size */
static void props_dim(int height, long v)
{
    Object *s = height ? o_hstr : o_wstr, *c = height ? o_hdef : o_wdef;
    long def = height ? def_h : def_w;
    if ((short)v == -1) v = def;
    else v = sma_adjust(v, height ? min_h : min_w, height ? max_h : max_w);
    set_num(s, v);
    nnset(c, MUIA_Selected, v == def);
    set(s, MUIA_Disabled, v == def);
}

/* the gadgets from the file's values (ScreenmodePrefs2Gadgets, smeditor.c:89-121) */
static void prefs2gadgets(void)
{
    ULONG id = strtoul(value_get(b_id), NULL, 16);
    long w = atol(value_get(b_w)), h = atol(value_get(b_h)), d = atol(value_get(b_d));
    int i;
    for (i = 0; i < m_n && m_ids[i] != id; i++) ;
    if (i < m_n) nnset(o_list, MUIA_List_Active, i);       /* an unlisted mode leaves the list as it was (232-243) */
    props_id(id);
    props_dim(0, w);
    props_dim(1, h);
    if (var_depth) nnset(o_depth, MUIA_Numeric_Value, sma_depth_shown((int)(short)d, cur_maxd));
    if (cur_id != INVALID_ID) {
        ULONG dis = 0;
        get(o_as, MUIA_Disabled, &dis);
        if (!dis) nnset(o_as, MUIA_Selected, strcmp(value_get(b_as), "Yes") == 0);
    }
    show_attrs(id);
}

/* the file's values from the gadgets (Gadgets2ScreenmodePrefs, smeditor.c:46-87): no mode selected = the defaults */
static void gadgets2prefs(void)
{
    LONG act = MUIV_List_Active_Off;
    ULONG v = 0;
    char t[16];
    get(o_list, MUIA_List_Active, &act);
    if (act == MUIV_List_Active_Off) {
        unsigned long id;
        unsigned w, h, d;
        sma_wb(&id, &w, &h, &d);
        snprintf(t, sizeof(t), "0x%08lX", id); value_set(b_id, t);
        snprintf(t, sizeof(t), "%d", (int)(short)w); value_set(b_w, t);
        snprintf(t, sizeof(t), "%d", (int)(short)h); value_set(b_h, t);
        snprintf(t, sizeof(t), "%u", d); value_set(b_d, t);
        value_set(b_as, "No");
        return;
    }
    snprintf(t, sizeof(t), "0x%08lX", (unsigned long)cur_id); value_set(b_id, t);
    snprintf(t, sizeof(t), "%d", (int)(short)sma_store_dim((unsigned)get_num(o_wstr), (unsigned)def_w));
    value_set(b_w, t);
    snprintf(t, sizeof(t), "%d", (int)(short)sma_store_dim((unsigned)get_num(o_hstr), (unsigned)def_h));
    value_set(b_h, t);
    get(o_depth, MUIA_Numeric_Value, &v);
    snprintf(t, sizeof(t), "%lu", (unsigned long)(v & 0xFFFF)); value_set(b_d, t);
    v = 0;
    get(o_as, MUIA_Selected, &v);
    value_set(b_as, v ? "Yes" : "No");
}

/* the list: a click sets the properties and the attributes (smeditor.c:163-175) */
HOOK(list_func)
{
    LONG act = MUIV_List_Active_Off;
    (void)h; (void)o; (void)args;
    if (quiet) return 0;
    get(o_list, MUIA_List_Active, &act);
    if (act < 0 || act >= m_n) return 0;
    props_id(m_ids[act]);
    show_attrs(m_ids[act]);
    gadgets2prefs();
    return 0;
}
HOOKDEF(list_hook, list_func);

/* Width / Height: Return (MUIA_String_Acknowledge), "default" ticked (smproperties.c:123-170) */
HOOK(dim_func)
{
    int which = (int)args[0];
    ULONG sel = 0;
    (void)h; (void)o;
    if (quiet) return 0;
    if (which >= 2) {                         /* a default box */
        Object *c = which == 2 ? o_wdef : o_hdef;
        get(c, MUIA_Selected, &sel);
        set(which == 2 ? o_wstr : o_hstr, MUIA_Disabled, sel);
        if (sel) props_dim(which - 2, -1);
    } else
        props_dim(which, get_num(which ? o_hstr : o_wstr));
    gadgets2prefs();
    return 0;
}
HOOKDEF(dim_hook, dim_func);

HOOK(chg_func)
{
    (void)h; (void)o; (void)args;
    if (!quiet) gadgets2prefs();
    return 0;
}
HOOKDEF(chg_hook, chg_func);

/* Test (smeditor.c:276-542): a screen of the shown settings for 7 seconds with a test card; nothing is written */
static void test_card(struct Screen *scr, long w, long h, unsigned depth, const char *name)
{
    static const ULONG rgb[9] = { 0x000000, 0xffffff, 0x9f9f9f, 0xffff00, 0x00ffff, 0x00ff00, 0xff00ff, 0xff0000,
                                  0x0000ff };
    struct RastPort *rp = &scr->RastPort;
    int maxc = depth > 2 ? 9 : 1 << depth, c;
    long bl = 2 * (w - 1) / 10, bw = 8 * (w - 1) / 10 - bl, x1, x2, t, bh;
    for (c = 0; c < maxc; c++) {
        ULONG r = (rgb[c] >> 16) & 0xff, g = (rgb[c] >> 8) & 0xff, b = rgb[c] & 0xff;
        SetRGB32(&scr->ViewPort, c, r * 0x01010101UL, g * 0x01010101UL, b * 0x01010101UL);
    }
    SetBPen(rp, 0);
    SetAPen(rp, 0);
    RectFill(rp, 0, 0, w - 1, h - 1);
    SetAPen(rp, 1);
    for (c = 1; c < 10; c++) {
        Move(rp, c * (w - 1) / 10, 0); Draw(rp, c * (w - 1) / 10, h - 1);
        Move(rp, 0, c * (h - 1) / 10); Draw(rp, w - 1, c * (h - 1) / 10);
    }
    DrawEllipse(rp, w >> 1, h >> 1, (w - 4) >> 1, (h - 4) >> 1);
    DrawEllipse(rp, (w >> 1) - 1, (h >> 1) - 1, (w - 4) >> 1, (h - 4) >> 1);
    SetAPen(rp, 7 % maxc);
    Move(rp, w - 1, 0); Draw(rp, w - 1, h - 1); Draw(rp, 0, h - 1);
    SetAPen(rp, 5 % maxc);
    Draw(rp, 0, 0); Draw(rp, w - 1, 0);
    t = 2 * (h - 1) / 10 + 1; bh = 6 * (h - 1) / 10 - t - 1;
    for (x1 = 1, c = 0; c < 6; c++, x1 = x2) {
        x2 = (c + 1) * bw / 6;
        SetAPen(rp, (c + 3) % maxc);
        RectFill(rp, bl + x1, t, bl + x2 - 1, t + bh);
    }
    t = 6 * (h - 1) / 10 + 1; bh = 7 * (h - 1) / 10 - t - 1;
    for (x1 = 1, c = 0; c < 6; c++, x1 = x2) {
        x2 = (c + 1) * bw / 6;
        SetAPen(rp, (8 - c) % maxc);
        RectFill(rp, bl + x1, t, bl + x2 - 1, t + bh);
    }
    if (depth > 4) {                          /* bug 5 not copied: each grey bar is drawn with the pen it set */
        t = 7 * (h - 1) / 10 + 1; bh = 8 * (h - 1) / 10 - t - 1;
        for (x1 = 1, c = 0; c < 12; c++, x1 = x2) {
            x2 = (c + 1) * bw / 12;
            if (c) {
                ULONG v = (ULONG)(c * (0xFF / 12)) * 0x01010101UL;
                SetRGB32(&scr->ViewPort, c + 10, v, v, v);
                SetAPen(rp, c + 10);
            } else
                SetAPen(rp, 0);
            RectFill(rp, bl + x1, t, bl + x2 - 1, t + bh);
        }
    }
    {
        struct TextExtent te;
        long nx = w >> 2, ny = (h >> 1) - rp->TxHeight - 1, mx = (w >> 1) + (w >> 2), my = (h >> 1) + rp->TxHeight + 1;
        ULONG fit = TextFit(rp, (STRPTR)name, strlen(name), &te, NULL, 1, mx - nx + 1, rp->TxHeight + 1);
        SetAPen(rp, 0);
        RectFill(rp, nx, ny, mx, my);
        SetAPen(rp, 1);
        RectFill(rp, nx + 1, ny + 1, mx - 1, ny + 2);
        RectFill(rp, nx + 1, ny + 2, nx + 2, my - 1);
        RectFill(rp, mx - 1, ny + 2, mx - 1, my - 1);
        RectFill(rp, nx + 2, my - 2, mx - 2, my - 1);
        if (fit) {
            Move(rp, (w >> 1) - (te.te_Width >> 1), (h >> 1) + (te.te_Height >> 1));
            Text(rp, (STRPTR)name, fit);
        }
    }
}

HOOK(test_func)
{
    struct MsgPort *mp;
    struct timerequest *tr;
    struct Screen *scr;
    LONG act = MUIV_List_Active_Off;
    ULONG d = 1;
    long w = get_num(o_wstr), hh = get_num(o_hstr);
    (void)h; (void)o; (void)args;
    get(o_list, MUIA_List_Active, &act);
    get(o_depth, MUIA_Numeric_Value, &d);
    if (!(mp = CreateMsgPort())) return 0;
    if ((tr = (struct timerequest *)CreateIORequest(mp, sizeof(*tr))) != NULL) {
        if (!OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)tr, 0)) {
            tr->tr_node.io_Command = TR_ADDREQUEST;
            tr->tr_time.tv_secs = 7;
            tr->tr_time.tv_micro = 0;
            scr = OpenScreenTags(NULL, SA_Title, (ULONG)"ScreenMode Test", SA_Width, (ULONG)(UWORD)w,
                                 SA_Height, (ULONG)(UWORD)hh, SA_Depth, (ULONG)(UBYTE)d, SA_DisplayID, cur_id, TAG_DONE);
            if (scr) {
                test_card(scr, (UWORD)w, (UWORD)hh, (UBYTE)d,
                          act >= 0 && act < m_n ? m_names[act] : "");
                DoIO((struct IORequest *)tr);
                CloseScreen(scr);
            }
            CloseDevice((struct IORequest *)tr);
        }
        DeleteIORequest((struct IORequest *)tr);
    }
    DeleteMsgPort(mp);
    return 0;
}
HOOKDEF(test_hook, test_func);

static Object *attr_box(void)
{
    return TextObject, TextFrame, MUIA_FixWidthTxt, "000000", End;    /* makeSMLabel1 (smattributes.c:62-70) */
}

static Object *dim_str(void)
{
    return StringObject, StringFrame, MUIA_String_Accept, "0123456789", MUIA_String_MaxLen, 6,
        MUIA_CycleChain, TRUE, MUIA_FixWidthTxt, "00000", End;
}

static Object *check_box(void)
{
    return ImageObject, ImageButtonFrame, MUIA_InputMode, MUIV_InputMode_Toggle, MUIA_Image_Spec, MUII_CheckMark,
        MUIA_Image_FreeVert, TRUE, MUIA_Background, MUII_ButtonBack, MUIA_ShowSelState, FALSE,
        MUIA_CycleChain, TRUE, End;
}

static Object *hleft(Object *o)
{
    return HGroup, MUIA_Group_Spacing, 0, Child, o, Child, HSpace(0), End;
}

static Object *page_sm(Page *p)
{
    Object *g, *test;
    sp = p;
    p->wintitle = TR(0, "ScreenMode Preferences");
    if (!m_ids) m_ids = malloc(SMA_MAXMODES * sizeof(ULONG));
    if (!m_names) m_names = malloc(SMA_MAXMODES * sizeof(m_names[0]));
    if (!m_ids || !m_names) return NULL;
    b_id = bind(p, "DisplayID", NULL, AD_VALUE, NULL);
    b_w = bind(p, "Width", NULL, AD_VALUE, NULL);
    b_h = bind(p, "Height", NULL, AD_VALUE, NULL);
    b_d = bind(p, "Depth", NULL, AD_VALUE, NULL);
    b_as = bind(p, "AutoScroll", NULL, AD_VALUE, NULL);
    o_list = ListObject, InputListFrame, MUIA_List_AutoVisible, TRUE, MUIA_List_DisplayHook, (ULONG)&disp_hook,
        MUIA_List_Format, "BAR,", MUIA_List_Title, TRUE, End;
    o_props = ColGroup(4), GroupFrame,
        Child, Label1(TR(1, "\33lWidth:")), Child, hleft(o_wstr = dim_str()),
        Child, o_wdef = check_box(), Child, Label1(TR(2, "\33l_default")),
        Child, Label1(TR(3, "\33lHeight:")), Child, hleft(o_hstr = dim_str()),
        Child, hleft(o_hdef = check_box()), Child, Label1(TR(2, "\33l_default")),
        Child, Label1(TR(4, "\33lDepth:")), Child, hleft(o_depth = SliderObject, MUIA_CycleChain, TRUE, End),
        Child, RectangleObject, End, Child, RectangleObject, End,
        Child, Label1(TR(5, "\33lAutoscroll")), Child, hleft(o_as = check_box()),
        Child, RectangleObject, End, Child, RectangleObject, End,
        End;
    o_attrs = VGroup, GroupFrame,
        Child, HGroup, Child, ColGroup(5),
            Child, LLabel1(TR(10, "Visible Size")), Child, LLabel1(": "), Child, o_vw = attr_box(),
            Child, Label1("x"), Child, o_vh = attr_box(),
            Child, LLabel1(TR(11, "Minimum Size")), Child, LLabel1(": "), Child, o_minw = attr_box(),
            Child, Label1("x"), Child, o_minh = attr_box(),
            Child, LLabel1(TR(12, "Maximum Size")), Child, LLabel1(": "), Child, o_maxw = attr_box(),
            Child, Label1("x"), Child, o_maxh = attr_box(),
            Child, LLabel1(TR(13, "Maximum Colors")), Child, LLabel1(": "), Child, o_cols = TextObject, End,
            Child, RectangleObject, End, Child, RectangleObject, End,
            Child, LLabel1(TR(14, "Frequency")), Child, LLabel1(": "), Child, o_fh = attr_box(),
            Child, Label1(","), Child, o_fk = attr_box(),
            End, Child, RectangleObject, End, End,
        Child, ScrollgroupObject, MUIA_Scrollgroup_Contents, o_feat = FloattextObject, NoFrame, End, End,
        End;
    g = VGroup,
        Child, HGroup,
            Child, VGroup, MUIA_Weight, 70,
                Child, CLabel(TR(6, "Display Mode")),
                Child, ListviewObject, MUIA_Listview_List, o_list, MUIA_CycleChain, TRUE, End,
                Child, o_props,
                End,
            Child, VGroup, MUIA_Weight, 30,
                Child, CLabel(TR(9, "Mode Attributes")),
                Child, o_attrs,
                End,
            End,
        Child, HGroup, Child, test = SimpleButton(cat_str("System/Classes/Zune/PrefsWindow.catalog", 0,
                                                          "_Test")), Child, HSpace(0), End,
        End;
    if (!g) return NULL;
    fill_modes();
    DoMethod(o_list, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&list_hook);
    DoMethod(o_wstr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&dim_hook, 0);
    DoMethod(o_hstr, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&dim_hook, 1);
    DoMethod(o_wdef, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&dim_hook, 2);
    DoMethod(o_hdef, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&dim_hook, 3);
    DoMethod(o_depth, MUIM_Notify, MUIA_Numeric_Value, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&chg_hook);
    DoMethod(o_as, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&chg_hook);
    DoMethod(test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    return g;
}

/* after every read (start-up, Open, Last Saved, Restore) and Reset: Reset To Defaults and a start without a file
 * leave no mode selected (smeditor.c:544-561, prefseditor.c:71-80) */
static void sm_after(Page *p)
{
    sp = p;
    quiet = 1;
    if (p->st.fresh) nnset(o_list, MUIA_List_Active, MUIV_List_Active_Off);
    prefs2gadgets();
    quiet = 0;
}

/* Save, Use, Save As (ExportFH, smeditor.c:235-248): the values come from the gadgets */
static int sm_before(Page *p)
{
    gadgets2prefs();
    return page_collect(p) == 0;
}

static void sm_exit(void)
{
    o_list = o_props = o_wstr = o_hstr = o_wdef = o_hdef = o_depth = o_as = o_attrs = NULL;
    o_vw = o_vh = o_minw = o_minh = o_maxw = o_maxh = o_cols = o_fh = o_fk = o_feat = NULL;
    b_id = b_w = b_h = b_d = b_as = NULL;
    m_n = 0;
    sp = NULL;
}
#endif /* AP_NO_GUI */

static const Module mod = {
    .name = "ScreenMode_Apollo", .title = "ScreenMode", .version = "0.1", .kind = MK_IFF,
    .file = "screenmode.prefs", .editor = "SYS:Prefs/ScreenMode",
    /* prefseditor class: Use = ENV, Save = Use then ENVARC (prefseditor.c:411-442), plain Open(MODE_NEWFILE), no
     * protection bits (prefseditor.c:337-367); the reader: see scrm_ch */
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_VARCHUNKS | MF_AFTERLOAD | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_CHUNK_FIRST | XF_NEED_CHUNK,
    .catalog = "System/Classes/Zune/SystemPrefsWindow.catalog", .cat_load = 11, .cat_save = 10,
    .txt_load = "Import", .txt_save = "Export", .icon_tool = "SYS:Prefs/Screenmode",
    .chunks = scrm_ch, .nchunks = SIZEOF(scrm_ch), .keys = scrm_keys, .nkeys = SIZEOF(scrm_keys),
    .init = scrm_init, .after_load = scrm_after_load,
    .categories = AP_CATEGORY_APOLLOOS,  /* an editor of ApolloOS itself: that category only */
    .page = PAGE(page_sm), .after = AFTER(sm_after), .before_write = BEFORE(sm_before), .exit = EXIT(sm_exit),
    .wintitle = "ScreenMode Preferences",
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS ScreenMode Preferences 1.12",
           "The Workbench screen's display mode, size, depth and autoscroll of ApolloOS (screenmode.prefs).",
           "ApolloOS")
AP_MODULE(mod, ScreenMode_Apollo, "0.1 (25.11.2026)")

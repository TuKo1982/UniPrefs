/* Pointer_Apollo - pointer.prefs as the ApolloOS Pointer editor (SYS:Prefs/Pointer, "Pointer 1.5 (19.01.2020)",
 * AROS workbench/prefs/pointer, git 6230dc2a) edits it: for the normal and the busy pointer an image file, an alpha
 * value and a hot spot (AROS NPTR chunks, prefs/pointer.h:126-135). Spec with every source line:
 * docs/pointer-apollo-spec-2026-11-25.md. Original bugs not copied (spec numbers):
 *  1 a file with one pointer only writes the other one zeroed (no file name, alpha 0) at the start and from the CLI
 *    (the global array is BSS, prefs.c:42, 95-111): the other pointer keeps the defaults (or the values before an
 *    Import);
 *  2 the preview loads its picture when the name is set before the window is open (ppreview.c:220-221, the
 *    MADF_SETUP test commented out): loaded at setup only here;
 *  3 a file given with FROM but neither USE nor SAVE is not read: the window opens on ENV: (main.c:37-41): the page
 *    shows that file (UniPrefs' FROM).
 * The page's preview draws a picture with an alpha channel without blending (no WritePixelArrayAlpha in the NDK). */
#include "kit.h"
#include "apollo_spw.h"

/* NewPointerPrefs: npp_Which 0, npp_AlphaValue 2, npp_WhichInFile 4, npp_X 8, npp_Y 10, the file name from 12, NUL
 * ended; the chunk is 12 + strlen + 1 bytes (prefs.c:188); the default: "Images:Pointers/" (prefs.c:299) */
static const PChunkSel pt_ch[] = {
    { PF_ID('N','P','T','R'), 29, 0, 2, 0 },      /* WBP_NORMAL */
    { PF_ID('N','P','T','R'), 29, 0, 2, 1 },      /* WBP_BUSY */
};

/* the file name: the chunk keeps its NUL (a set file name is followed by one) */
static int pt_nul(ModState *st, const Key *k, char *err, int errlen)
{
    u32 n;
    u8 *d = pf_find(&st->pf, &st->m->chunks[k->chunk], &n);
    (void)err; (void)errlen;
    if (!d) return 0;
    if (!(d = pf_resize(&st->pf, &st->m->chunks[k->chunk], n + 1))) return 1;
    d[n] = 0;
    return 0;
}

/* npp_X, npp_Y as the file has them: the hot spot negated (npp_X = - hot spot, pteditor.c:74-77, 90-91) */
#define PT_KEYS(pfx, c) \
    { .name = pfx ".File", .label = pfx " pointer file", .type = KT_VSTR, .chunk = c, .off = 12, .size = 1023, \
      .min = NOR, .hook = pt_nul, .help = "Picture file of the pointer" }, \
    { .name = pfx ".Alpha", .label = pfx " alpha", .type = KT_INT, .chunk = c, .off = 2, .size = 2, .min = 0, \
      .max = 65535, .help = "The editor's slider sets 20-255 times 257" }, \
    { .name = pfx ".X", .label = pfx " x", .type = KT_INT, .chunk = c, .off = 8, .size = 2, \
      .flags = KF_SIGNED, .min = -32768, .max = 32767, .help = "Minus the hot spot's x (the file's npp_X)" }, \
    { .name = pfx ".Y", .label = pfx " y", .type = KT_INT, .chunk = c, .off = 10, .size = 2, \
      .flags = KF_SIGNED, .min = -32768, .max = 32767, .help = "Minus the hot spot's y (the file's npp_Y)" }
static const Key pt_keys[] = { PT_KEYS("Normal", 0), PT_KEYS("Busy", 1) };

/* Prefs_Default (prefs.c:290-303): everything 0, alpha 0xffff, "Images:Pointers/" */
static void pt_init(PFile *pf)
{
    int i;
    for (i = 0; i < 2; i++) {
        u8 *d = pf_need(pf, &pt_ch[i], NULL);
        if (!d) continue;
        d[2] = d[3] = 0xFF;
        memcpy(d + 12, "Images:Pointers/", 17);
    }
}

/* the reader (prefs.c:78-117): every NPTR of 12 bytes or more; a shorter one is passed over */
static int pt_check(u32 id, const u8 *d, u32 n)
{
    (void)d;
    if (!id) return 0;
    return n < 12 ? 1 : 0;
}

/* what is kept of a chunk read: at most 1036 bytes are read (sizeof ExtPointerPrefs, prefs.c:95), the name up to
 * its NUL and at most 1023 characters (Strlcpy, prefs.c:107); written back as 12 + length + 1 (prefs.c:188) */
static void pt_after_load(PFile *pf)
{
    int i;
    for (i = 0; i < 2; i++) {
        u32 n, l = 0, max;
        u8 *d = pf_find(pf, &pt_ch[i], &n);
        if (!d || n < 12) continue;
        max = (n > 1036 ? 1036 : n) - 12;
        while (l < max && d[12 + l]) l++;
        if (l > 1023) l = 1023;
        if ((d = pf_resize(pf, &pt_ch[i], 12 + l + 1)) != NULL) d[12 + l] = 0;
    }
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Pointer.catalog"   /* locale.c:12; numbers: catalogs/pointer.cd in order from 0 */
#include <datatypes/datatypes.h>
#include <datatypes/datatypesclass.h>
#include <datatypes/pictureclass.h>
#define __NOLIBBASE__
#include <proto/datatypes.h>
struct Library *DataTypesBase;

/* ---- the preview (ppreview.c): the picture centred on a checked background, a box round it, the hot spot's
 * cross while Set / View is on; a click inside then moves the hot spot ---- */
#define PVA_File    (TAG_USER | 0x41505001)
#define PVA_HotX    (TAG_USER | 0x41505002)
#define PVA_HotY    (TAG_USER | 0x41505003)
#define PVA_SetHot  (TAG_USER | 0x41505004)
#define PVA_Moved   (TAG_USER | 0x41505005)

struct PvData {
    char file[1024];
    Object *dto;
    struct BitMapHeader *bmhd;
    struct BitMap *bm;
    struct MUI_EventHandlerNode eh;
    LONG ox, oy, dw, dh;
    UWORD hx, hy;
    LONG fill1, fill2;
    BOOL sethot, setup;
};

static void pv_kill(struct PvData *d)
{
    d->bm = NULL;
    d->bmhd = NULL;
    if (d->dto) { DisposeDTObject(d->dto); d->dto = NULL; }
}

/* setup_datatype (ppreview.c:64-117): no DOS requesters, the picture remapped to the window's screen */
static void pv_load(Object *obj, struct PvData *d)
{
    struct Process *me = (struct Process *)FindTask(NULL);
    APTR old;
    pv_kill(d);
    if (!DataTypesBase || !d->file[0] || !d->setup) return;
    old = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;
    d->dto = NewDTObject((APTR)d->file, DTA_GroupID, GID_PICTURE, OBP_Precision, PRECISION_IMAGE,
                         PDTA_Screen, (ULONG)_screen(obj), PDTA_DestMode, PMODE_V43, PDTA_UseFriendBitMap, TRUE, TAG_DONE);
    me->pr_WindowPtr = old;
    if (d->dto) {
        struct FrameInfo fri;
        memset(&fri, 0, sizeof(fri));
        DoMethod(d->dto, DTM_FRAMEBOX, 0, (ULONG)&fri, (ULONG)&fri, sizeof(fri), 0);
        if (fri.fri_Dimensions.Depth > 0 && DoMethod(d->dto, DTM_PROCLAYOUT, 0, 1)) {
            GetDTAttrs(d->dto, PDTA_BitMapHeader, (ULONG)&d->bmhd, TAG_DONE);
            if (d->bmhd) {
                GetDTAttrs(d->dto, PDTA_DestBitMap, (ULONG)&d->bm, TAG_DONE);
                if (!d->bm) GetDTAttrs(d->dto, PDTA_BitMap, (ULONG)&d->bm, TAG_DONE);
                if (d->bm) return;
            }
        }
    }
    pv_kill(d);
}

static void pv_draw(Object *obj, struct PvData *d)
{
    struct RastPort *rp = _rp(obj);
    LONG bw, bh, x, y;
    d->ox = d->oy = -1;
    if (!d->bm || !d->bmhd) return;
    bw = d->bmhd->bmh_Width;
    bh = d->bmhd->bmh_Height;
    if (_width(obj) > bw + 2) { d->dw = bw; d->ox = (_width(obj) - bw) / 2 + _left(obj); }
    else { d->dw = _width(obj); d->ox = _left(obj); }
    if (_height(obj) > bh + 2) { d->dh = bh; d->oy = (_height(obj) - bh) / 2 + _top(obj); }
    else { d->dh = _height(obj); d->oy = _top(obj); }
    for (x = 0; x < d->dw; x += 5)                /* 5-pixel checks (ppreview.c:336-357) */
        for (y = 0; y < d->dh; y += 5) {
            LONG fw = x + 4 > d->dw ? d->dw - x : 4, fh = y + 4 > d->dh ? d->dh - y : 4;
            LONG pen = ((x / 5 + y / 5) % 2) == 0 ? (d->fill1 == -1 ? _dri(obj)->dri_Pens[SHINEPEN] : d->fill1)
                                                  : (d->fill2 == -1 ? _dri(obj)->dri_Pens[SHADOWPEN] : d->fill2);
            SetAPen(rp, pen);
            RectFill(rp, d->ox + x, d->oy + y, d->ox + x + fw, d->oy + y + fh);
        }
    if (d->bmhd->bmh_Masking == mskHasMask) {
        APTR mask = NULL;
        GetDTAttrs(d->dto, PDTA_MaskPlane, (ULONG)&mask, TAG_DONE);
        if (mask) BltMaskBitMapRastPort(d->bm, 0, 0, rp, d->ox, d->oy, d->dw, d->dh, 0xE0, (PLANEPTR)mask);
    } else
        BltBitMapRastPort(d->bm, 0, 0, rp, d->ox, d->oy, d->dw, d->dh, 0xC0);
    SetAPen(rp, 1);
    Move(rp, d->ox - 1, d->oy - 1);
    Draw(rp, d->ox + d->dw + 1, d->oy - 1);
    Draw(rp, d->ox + d->dw + 1, d->oy + d->dh + 1);
    Draw(rp, d->ox - 1, d->oy + d->dh + 1);
    Draw(rp, d->ox - 1, d->oy - 1);
    if (d->sethot) {
        SetDrMd(rp, COMPLEMENT);
        if (d->hx < d->dw) { Move(rp, d->ox + d->hx, d->oy); Draw(rp, d->ox + d->hx, d->oy + d->dh); }
        if (d->hy < d->dh) { Move(rp, d->ox, d->oy + d->hy); Draw(rp, d->ox + d->dw, d->oy + d->hy); }
        SetDrMd(rp, JAM2);
    }
}

static ULONG pv_dispatch(register struct IClass *cl __asm("a0"), register Object *obj __asm("a2"),
                         register Msg msg __asm("a1"))
{
    struct PvData *d = INST_DATA(cl, obj);
    switch (msg->MethodID) {
    case OM_NEW:
        if (!(obj = (Object *)DoSuperMethodA(cl, obj, msg))) return 0;
        d = INST_DATA(cl, obj);
        d->fill1 = d->fill2 = -1;
        d->ox = d->oy = -1;
        return (ULONG)obj;
    case OM_SET: {
        struct TagItem *tags = ((struct opSet *)msg)->ops_AttrList, *t;
        int redraw = 0, load = 0;
        while ((t = NextTagItem(&tags)) != NULL)
            switch (t->ti_Tag) {
            case PVA_File:
                snprintf(d->file, sizeof(d->file), "%s", t->ti_Data ? (char *)t->ti_Data : "");
                load = redraw = 1;
                break;
            case PVA_HotX: d->hx = (UWORD)t->ti_Data; redraw = 1; break;
            case PVA_HotY: d->hy = (UWORD)t->ti_Data; redraw = 1; break;
            case PVA_SetHot: d->sethot = t->ti_Data != 0; redraw = 1; break;
            }
        if (load) pv_load(obj, d);
        if (redraw && d->setup) MUI_Redraw(obj, MADF_DRAWOBJECT);
        break;
    }
    case OM_GET: {
        struct opGet *g = (struct opGet *)msg;
        switch (g->opg_AttrID) {
        case PVA_HotX: *g->opg_Storage = d->hx; return TRUE;
        case PVA_HotY: *g->opg_Storage = d->hy; return TRUE;
        case PVA_Moved: *g->opg_Storage = 0; return TRUE;
        }
        break;
    }
    case MUIM_AskMinMax: {
        struct MUIP_AskMinMax *m = (struct MUIP_AskMinMax *)msg;
        DoSuperMethodA(cl, obj, msg);
        m->MinMaxInfo->MinWidth += 64; m->MinMaxInfo->MinHeight += 64;   /* ppreview.c:446-451 */
        m->MinMaxInfo->DefWidth += 64; m->MinMaxInfo->DefHeight += 64;
        m->MinMaxInfo->MaxWidth = MUI_MAXMAX; m->MinMaxInfo->MaxHeight = MUI_MAXMAX;
        return 0;
    }
    case MUIM_Setup:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d->setup = TRUE;
        d->eh.ehn_Events = IDCMP_MOUSEBUTTONS;
        d->eh.ehn_Object = obj;
        d->eh.ehn_Class = cl;
        DoMethod(_win(obj), MUIM_Window_AddEventHandler, (ULONG)&d->eh);
        pv_load(obj, d);
        return TRUE;
    case MUIM_Cleanup:
        pv_kill(d);
        d->setup = FALSE;
        DoMethod(_win(obj), MUIM_Window_RemEventHandler, (ULONG)&d->eh);
        break;
    case MUIM_Show:
        if (!DoSuperMethodA(cl, obj, msg)) return FALSE;
        d->fill1 = ObtainBestPen(_screen(obj)->ViewPort.ColorMap, 0x9C9C9C9C, 0xBDBDBDBD, 0xE4E4E4E4,
                                 OBP_Precision, PRECISION_GUI, OBP_FailIfBad, FALSE, TAG_DONE);
        d->fill2 = ObtainBestPen(_screen(obj)->ViewPort.ColorMap, 0xD3D3D3D3, 0xD7D7D7D7, 0xE4E4E4E4,
                                 OBP_Precision, PRECISION_GUI, OBP_FailIfBad, FALSE, TAG_DONE);
        return TRUE;
    case MUIM_Hide:                                       /* ppreview.c:522-535 */
        if (d->fill1 != -1) ReleasePen(_screen(obj)->ViewPort.ColorMap, d->fill1);
        if (d->fill2 != -1) ReleasePen(_screen(obj)->ViewPort.ColorMap, d->fill2);
        d->fill1 = d->fill2 = -1;
        break;
    case MUIM_Draw:
        DoSuperMethodA(cl, obj, msg);
        if (((struct MUIP_Draw *)msg)->flags & MADF_DRAWOBJECT) pv_draw(obj, d);
        return 0;
    case MUIM_HandleEvent: {
        struct IntuiMessage *im = ((struct MUIP_HandleEvent *)msg)->imsg;
        if (d->sethot && d->ox != -1 && im && im->Class == IDCMP_MOUSEBUTTONS && im->Code == SELECTUP
            && im->MouseX >= d->ox && im->MouseX <= d->ox + d->dw && im->MouseY >= d->oy && im->MouseY <= d->oy + d->dh) {
            d->hx = (UWORD)(im->MouseX - d->ox);
            d->hy = (UWORD)(im->MouseY - d->oy);
            MUI_Redraw(obj, MADF_DRAWOBJECT);
            set(obj, PVA_Moved, TRUE);                    /* the page notes the change */
        }
        return 0;
    }
    }
    return DoSuperMethodA(cl, obj, msg);
}

static struct MUI_CustomClass *pv_mcc;
static Object *pt_prev, *pt_cyc, *pt_str, *pt_alpha, *pt_hot;
static Bind *pt_b[2][4];                               /* File, Alpha, X, Y */
static int pt_cur;
static const char *pt_types[3];

static void pt_show(int i)
{
    LONG a = atol(value_get(pt_b[i][1]));
    const char *f = value_get(pt_b[i][0]);
    set(pt_str, MUIA_String_Contents, (ULONG)f);
    SetAttrs(pt_alpha, MUIA_NoNotify, TRUE, MUIA_Numeric_Value, a >> 8, TAG_DONE);
    SetAttrs(pt_prev, PVA_File, (ULONG)f, PVA_HotX, (UWORD)-atol(value_get(pt_b[i][2])),
             PVA_HotY, (UWORD)-atol(value_get(pt_b[i][3])), TAG_DONE);
}

/* the shown pointer's gadgets into its settings (cycleFunction, pteditor.c:62-77): the alpha as slider x 0x0101,
 * the hot spot negated */
static void pt_store(int i)
{
    char *s = NULL, t[16];
    LONG a = 0, hx = 0, hy = 0;
    get(pt_str, MUIA_String_Contents, &s);
    value_set(pt_b[i][0], s ? s : "");
    get(pt_alpha, MUIA_Numeric_Value, &a);
    snprintf(t, sizeof(t), "%ld", (long)(a * 0x0101));
    value_set(pt_b[i][1], t);
    get(pt_prev, PVA_HotX, &hx);
    get(pt_prev, PVA_HotY, &hy);
    snprintf(t, sizeof(t), "%ld", (long)(WORD)-hx);
    value_set(pt_b[i][2], t);
    snprintf(t, sizeof(t), "%ld", (long)(WORD)-hy);
    value_set(pt_b[i][3], t);
}

HOOK(pt_cyc_func)
{
    LONG e = 0;
    (void)h; (void)o; (void)args;
    get(pt_cyc, MUIA_Cycle_Active, &e);
    pt_store(pt_cur);
    pt_cur = e ? 1 : 0;
    pt_show(pt_cur);
    return 0;
}
HOOKDEF(pt_cyc_hook, pt_cyc_func);

/* a new name (Return, or chosen in the requester): the preview loads it (filenameFunction, pteditor.c:99-115) */
HOOK(pt_file_func)
{
    char *s = NULL;
    (void)h; (void)o; (void)args;
    get(pt_str, MUIA_String_Contents, &s);
    set(pt_prev, PVA_File, (ULONG)(s ? s : ""));
    return 0;
}
HOOKDEF(pt_file_hook, pt_file_func);

HOOK(pt_moved_func) { (void)h; (void)o; (void)args; pt_store(pt_cur); return 0; }
HOOKDEF(pt_moved_hook, pt_moved_func);

static Object *pt_page(Page *p)
{
    Object *row;
    int i, j;
    static const char *const kn[2][4] = { { "Normal.File", "Normal.Alpha", "Normal.X", "Normal.Y" },
                                          { "Busy.File", "Busy.Alpha", "Busy.X", "Busy.Y" } };
    p->wintitle = TR(0, "Pointer Preferences");
    if (!DataTypesBase) DataTypesBase = OpenLibrary((STRPTR)"datatypes.library", 39);
    if (!pv_mcc && !(pv_mcc = MUI_CreateCustomClass(NULL, (STRPTR)MUIC_Area, NULL, sizeof(struct PvData),
                                                    (APTR)pv_dispatch)))
        return NULL;
    for (i = 0; i < 2; i++)
        for (j = 0; j < 4; j++) pt_b[i][j] = bind(p, kn[i][j], NULL, AD_VALUE, NULL);
    pt_types[0] = TR(6, "Normal");
    pt_types[1] = TR(7, "Busy");
    pt_types[2] = NULL;
    pt_cur = 0;
    pt_prev = NewObject(pv_mcc->mcc_Class, NULL, MUIA_Frame, MUIV_Frame_Group, TAG_DONE);
    pt_cyc = CycleObject, MUIA_Cycle_Entries, (ULONG)pt_types, MUIA_CycleChain, 1, End;
    pt_str = StringObject, StringFrame, MUIA_String_MaxLen, 1024, MUIA_CycleChain, 1, End;
    pt_alpha = SliderObject, MUIA_Numeric_Min, 20, MUIA_Numeric_Max, 255, MUIA_CycleChain, 1, End;
    pt_hot = TextObject, ButtonFrame, MUIA_Font, MUIV_Font_Button, MUIA_Text_Contents, (ULONG)TR(8, "Set / View"),
        MUIA_Text_PreParse, (ULONG)"\33c", MUIA_InputMode, MUIV_InputMode_Toggle, MUIA_Background, MUII_ButtonBack,
        MUIA_CycleChain, 1, End;
    if (!pt_prev || !pt_cyc || !pt_str || !pt_alpha || !pt_hot) return NULL;
    DoMethod(pt_cyc, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&pt_cyc_hook);
    DoMethod(pt_str, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&pt_file_hook);
    DoMethod(pt_hot, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, (ULONG)pt_prev, 3, MUIM_Set, PVA_SetHot,
             MUIV_TriggerValue);
    DoMethod(pt_prev, MUIM_Notify, PVA_Moved, TRUE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&pt_moved_hook);
    row = apw_buttons(p);
    return VGroup,
        Child, HGroup,                                                      /* pteditor.c:134-172 */
            Child, pt_prev,
            Child, ColGroup(2), GroupFrame,
                Child, Label2(TR(5, "Type")), Child, pt_cyc,
                Child, Label2(TR(4, "Filename")), Child, PopaslObject, MUIA_Popasl_Type, ASL_FileRequest,
                    MUIA_Popstring_String, pt_str, MUIA_Popstring_Button, PopButton(MUII_PopFile), End,
                Child, Label2(TR(3, "Alpha")), Child, pt_alpha,
                Child, Label2(TR(2, " Hotspot")), Child, pt_hot,
                End,
            End,
        Child, row,
        End;
}

static void pt_after(Page *p) { (void)p; if (pt_prev) pt_show(pt_cur); }

/* every export takes the shown pointer from the gadgets first (Gadgets2PTPrefs, pteditor.c:222-229); Save and Use
 * read the page before before_write: read again */
static int pt_before(Page *p) { if (pt_prev) pt_store(pt_cur); return page_collect(p) == 0; }

static void pt_exit(void)
{
    pt_prev = pt_cyc = pt_str = pt_alpha = pt_hot = NULL;
    memset(pt_b, 0, sizeof(pt_b));
    apw_pg = NULL;
    apw_revert = NULL;
    if (pv_mcc) { MUI_DeleteCustomClass(pv_mcc); pv_mcc = NULL; }
    if (DataTypesBase) { CloseLibrary(DataTypesBase); DataTypesBase = NULL; }
}
#endif

static const Module mod = {
    .name = "Pointer_Apollo", .title = "Pointer", .version = "0.1", .kind = MK_IFF, .file = "pointer.prefs",
    .editor = "SYS:Prefs/Pointer",
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_VARCHUNKS | MF_AFTERLOAD | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_NEED_CHUNK, .check_chunk = pt_check, .after_load = pt_after_load,
    .catalog = APW_SPW_CATALOG_NAME, .cat_load = 11, .cat_save = 10, .txt_load = "Import", .txt_save = "Export",
    .chunks = pt_ch, .nchunks = SIZEOF(pt_ch), .keys = pt_keys, .nkeys = SIZEOF(pt_keys), .init = pt_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(pt_page), .wintitle = "Pointer Preferences", .after = AFTER(pt_after), .before_write = BEFORE(pt_before),
    .exit = EXIT(pt_exit),
};

AP_INFO_OS("Renaud Schweingruber",
           "ApolloOS Pointer 1.5",
           "The normal and the busy mouse pointer: picture file, alpha and hot spot (pointer.prefs), as the ApolloOS Pointer editor.",
           "ApolloOS")
AP_MODULE(mod, Pointer_Apollo, "0.1 (25.11.2026)")

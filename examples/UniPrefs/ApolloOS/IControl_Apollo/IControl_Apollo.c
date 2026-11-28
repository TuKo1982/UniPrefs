/* IControl_Apollo - ApolloOS Prefs/IControl 1.4 (AROS, workbench/prefs/icontrol, git 6230dc2a): icontrol.prefs, one
 * 34-byte ICTL chunk (compiler/include/prefs/icontrol.h:23-34). A Zune PrefsEditor: three register pages (Screens,
 * Menus, Windows), Test/Revert/Save/Use/Cancel. Spec: docs/icontrol-apollo-spec-2026-11-25.md.
 *
 * Original bugs not copied (spec section 8): 2 the CLI writes the file without checking it (here: the host's error);
 * 3 the menu preview pictures are compiled in (here: left out); see the spec for the list.
 */
#include "kit.h"
#include "apollo_b.h"
#include "apollo_prefswin.h"

/* the reader (prefs.c:66-127): StopChunk ICTL, one ParseIFF: the FIRST ICTL decides, its size must be exactly
 * sizeof(struct IControlPrefs) = 34 (prefs.c:94), else the read fails; a file without ICTL fails; PRHD never read */
static const PChunkSel ictl_ch[] = { { PF_ID('I','C','T','L'), 34, 0, 0, 0 } };

static const char *const menutype_names[] = { "PullDown", "PopUp", NULL };
static const char *const menulook_names[] = { "Classic", "3D", NULL };

static const Key ictl_keys[] = {
    /* not in the GUI, written back as read (prefs.c:104-113, 142-151) */
    { .name = "TimeOut", .label = "Verify timeout (1/50 s)", .type = KT_INT, .off = 16, .size = 2, .min = 0, .max = 65535 },
    { .name = "MetaDrag", .label = "Drag control key(s)", .type = KT_HEX, .off = 18, .size = 2, .min = 0, .max = 0xFFFF,
      .help = "Input event qualifiers (IEQUALIFIER_*), 0x0040 = lcommand" },
    { .name = "CoerceColors", .label = "Coerce colours", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 0, .min = NOR },
    { .name = "CoerceLace", .label = "Coerce interlace", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 1, .min = NOR },
    { .name = "StrGadFilter", .label = "String gadget filter", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 2, .min = NOR },
    { .name = "MenuSnap", .label = "Menu snap", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 3, .min = NOR },
    { .name = "ModePromote", .label = "Mode promotion", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 4, .min = NOR },
    { .name = "AvoidWinBorderErase", .label = "Avoid window border erase", .type = KT_BOOL, .off = 20, .size = 4,
      .mask = 1u << 14, .min = NOR, .help = "Set by every Save, Use and Test of the window" },
    /* the GUI (icontroleditor.c:201-226) */
    { .name = "MenuLook", .label = "Look", .type = KT_ENUM, .off = 20, .size = 4, .mask = 1u << 15, .names = menulook_names, .min = NOR },
    { .name = "MenuType", .label = "Type", .type = KT_ENUM, .off = 20, .size = 4, .mask = 1u << 16, .names = menutype_names, .min = NOR },
    { .name = "PullDownTitle", .label = "Pull-Down on Screen Title", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 17, .min = NOR },
    { .name = "ScreenActivation", .label = "Screen activation", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 26, .min = NOR },
    { .name = "FrontmostDefault", .label = "Set Frontmost as default", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 27, .min = NOR },
    { .name = "OffscreenMove", .label = "Offscreen move", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 28, .min = NOR },
    { .name = "PrivilegedRefresh", .label = "Privileged refresh", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 29, .min = NOR },
    { .name = "OpaqueMove", .label = "Opaque move", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 30, .min = NOR },
    { .name = "StickyMenus", .label = "Sticky", .type = KT_BOOL, .off = 20, .size = 4, .mask = 1u << 31, .min = NOR },
    { .name = "KeyWBToFront", .label = "Amiga+ Workbench to front", .type = KT_CHAR, .off = 24, .min = NOR },
    { .name = "KeyFrontToBack", .label = "Amiga+ front screen to back", .type = KT_CHAR, .off = 25, .min = NOR },
    { .name = "KeyReqTrue", .label = "Amiga+ requester OK", .type = KT_CHAR, .off = 26, .min = NOR },
    { .name = "KeyReqFalse", .label = "Amiga+ requester Cancel", .type = KT_CHAR, .off = 27, .min = NOR },
    /* ic_VDragModes[0] (icontrol.h:65-68) */
    { .name = "DragBoundTop", .label = "at the top", .type = KT_BOOL, .off = 30, .size = 2, .mask = 0x0001, .min = NOR },
    { .name = "DragBoundBottom", .label = "at the bottom", .type = KT_BOOL, .off = 30, .size = 2, .mask = 0x0002, .min = NOR },
    { .name = "DragBoundLeft", .label = "on the left", .type = KT_BOOL, .off = 30, .size = 2, .mask = 0x0004, .min = NOR },
    { .name = "DragBoundRight", .label = "on the right", .type = KT_BOOL, .off = 30, .size = 2, .mask = 0x0008, .min = NOR },
};

/* Prefs_Default (prefs.c:291-314): TimeOut 50, MetaDrag IEQUALIFIER_LCOMMAND, ICF_3DMENUS | ICF_MODEPROMOTE |
 * ICF_MENUSNAP | ICF_STRGAD_FILTER | ICF_COERCE_LACE | ICF_OFFSCREENLAYERS = 0x1000801E, keys N M V B, drag modes 0 */
static void ictl_init(PFile *pf)
{
    u8 *d = pf_need(pf, &ictl_ch[0], NULL);
    if (!d) return;
    d[17] = 50;
    d[19] = 0x40;
    apb_put(d + 20, 4, 0x1000801E);
    d[24] = 'N'; d[25] = 'M'; d[26] = 'V'; d[27] = 'B';
}

/* the first ICTL only, of exactly 34 bytes (prefs.c:82-94) */
static int ictl_seen;
static int ictl_check(u32 id, const u8 *d, u32 n)
{
    (void)d;
    if (!id) { ictl_seen = 0; return 0; }
    if (ictl_seen) return 1;
    ictl_seen = 1;
    return n == 34 ? 0 : -1;
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/IControl.catalog"   /* locale.c:12, numbers = icontrol.cd order */
#include <libraries/commodities.h>
#define __NOLIBBASE__
#include <proto/commodities.h>
static struct Library *CxBase;

static Object *meta_s, *title_c, *type_c;
static Bind *meta_b;

/* the hotkey string: the qualifiers of ic_MetaDrag (IControlPrefs2Gadgets 280-281); ParseIX of the text gives the
 * new qualifiers, a text it refuses leaves them as they were (243-244) */
static void meta_show(void)
{
    char t[160];
    apw_qual_text((unsigned)strtoul(value_get(meta_b), NULL, 0), t, sizeof(t));
    nnset(meta_s, MUIA_String_Contents, (ULONG)t);
}
HOOK(meta_func)
{
    char *t = NULL, v[16];
    IX ix;
    (void)h; (void)o; (void)args;
    get(meta_s, MUIA_String_Contents, &t);
    memset(&ix, 0, sizeof(ix));
    ix.ix_Version = IX_VERSION;
    if (CxBase && t && !ParseIX((STRPTR)t, &ix)) {
        snprintf(v, sizeof(v), "0x%08lX", (unsigned long)ix.ix_Qualifier);
        value_set(meta_b, v);
    }
    meta_show();
    return 0;
}
HOOKDEF(meta_hook, meta_func);

/* "Pull-Down on Screen Title" ghosted with pull-down menus (SetPreviewImage 177) */
HOOK(type_func)
{
    (void)h; (void)o;
    set(title_c, MUIA_Disabled, args[0] == 0);
    return 0;
}
HOOKDEF(type_hook, type_func);

static Object *chk(Page *p, const char *key)
{
    Object *c = MUI_MakeObject(MUIO_Checkmark, NULL);
    bind(p, key, c, AD_CHECK, NULL);
    return c;
}

/* [label] [x] in a ColGroup(4) centred by spaces (icontroleditor.c:343-351) */
static Object *row4(Object *g, const char *label, Object *c)
{
    DoMethod(g, OM_ADDMEMBER, (ULONG)HSpace(0));
    DoMethod(g, OM_ADDMEMBER, (ULONG)Label1(label));
    DoMethod(g, OM_ADDMEMBER, (ULONG)(HGroup, Child, c, Child, HSpace(0), End));
    DoMethod(g, OM_ADDMEMBER, (ULONG)HSpace(0));
    return g;
}

static const char *tabs[4], *type_lab[3], *look_lab[3];

static Object *page(Page *p)
{
    Object *pub, *bounds, *meta, *off, *fm, *stick;
    static const LONG type_id[] = { 4, 5, 0 }, look_id[] = { 7, 8, 0 };
    p->wintitle = TR(0, "IControl Preferences");
    if (!CxBase) CxBase = OpenLibrary((STRPTR)"commodities.library", 37);
    tabs[0] = TR(11, "Screens"); tabs[1] = TR(2, "Menus"); tabs[2] = TR(9, "Windows"); tabs[3] = NULL;
    type_lab[0] = "Pull-Down"; type_lab[1] = "Pop-Up"; type_lab[2] = NULL;
    look_lab[0] = "Classic"; look_lab[1] = "3D"; look_lab[2] = NULL;
    TRL(type_lab, type_id);
    TRL(look_lab, look_id);
    fm = chk(p, "FrontmostDefault");
    set(fm, MUIA_ShortHelp, (ULONG)TR(15, "Make the frontmost public screen\nthe default public screen"));
    pub = ColGroup(4), End;
    row4(pub, TR(13, "Set Frontmost as default"), fm);
    bounds = ColGroup(4), End;
    row4(bounds, TR(18, "on the left"), chk(p, "DragBoundLeft"));
    row4(bounds, TR(19, "on the right"), chk(p, "DragBoundRight"));
    row4(bounds, TR(20, "at the top"), chk(p, "DragBoundTop"));
    row4(bounds, TR(21, "at the bottom"), chk(p, "DragBoundBottom"));
    meta_s = StringObject, StringFrame, MUIA_CycleChain, 1, End;
    meta_b = bind(p, "MetaDrag", NULL, AD_VALUE, NULL);
    DoMethod(meta_s, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&meta_hook);
    meta = ColGroup(4), Child, HSpace(0), Child, Label1(TR(22, "Drag control key(s)")), Child, meta_s, Child, HSpace(0), End;
    type_c = cycle(p, "MenuType", type_lab);
    title_c = chk(p, "PullDownTitle");
    DoMethod(type_c, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&type_hook,
             MUIV_TriggerValue);
    stick = chk(p, "StickyMenus");
    off = chk(p, "OffscreenMove");
    set(off, MUIA_ShortHelp, (ULONG)TR(14, "Allow windows to be moved out of\nthe visible area"));
    return VGroup,
        Child, RegisterGroup(tabs),
            /* Screens (icontroleditor.c:336-404) */
            Child, HGroup,
                Child, HSpace(0),
                Child, VGroup,
                    Child, VSpace(0),
                    Child, VGroup, MUIA_Weight, 0, GroupFrameT(TR(12, "Public Screens")), Child, pub, End,
                    Child, VSpace(0),
                    Child, VGroup, MUIA_Weight, 0, GroupFrameT(TR(16, "Screen Dragging")),
                        Child, VSpace(0),
                        Child, Label1(TR(17, "Limit dragging to Displays bounds...")),
                        Child, VSpace(0),
                        Child, bounds,
                        Child, VSpace(0),
                        Child, meta,
                        Child, VSpace(0),
                        End,
                    Child, VSpace(0),
                    End,
                Child, HSpace(0),
                End,
            /* Menus (407-471): the preview pictures are left out */
            Child, VGroup, MUIA_Weight, 0,
                Child, ColGroup(2),
                    Child, Label1(TR(3, "Type")), Child, type_c,
                    Child, Label1(TR(6, "Look")), Child, cycle(p, "MenuLook", look_lab),
                    End,
                Child, ColGroup(3),
                    Child, HSpace(0), Child, Label1(TR(23, "Sticky")), Child, stick,
                    Child, Label1(TR(24, "Pull-Down on Screen Title")), Child, title_c,
                    End,
                Child, VSpace(0),
                End,
            /* Windows (474-483) */
            Child, VGroup,
                Child, VSpace(0),
                Child, ColGroup(4), Child, HSpace(0), Child, Label1(TR(10, "Offscreen move:")), Child, off,
                    Child, HSpace(0), End,
                Child, VSpace(0),
                End,
            End,
        Child, apw_buttons(p),
        End;
}

static void after(Page *p)
{
    char v[24];
    (void)p;
    meta_show();
    if (!key_get(&p->st, key_find(p->m, "MenuType"), v, sizeof(v)))
        set(title_c, MUIA_Disabled, !strcmp(v, "PullDown"));
}

static int before(Page *p)
{
    u8 *d = pf_find(&p->st.pf, &ictl_ch[0], NULL);
    if (d) apb_ictl_gui_write(d);
    return 1;
}

static void ex(void)
{
    if (CxBase) CloseLibrary(CxBase);
    CxBase = NULL;
}
#endif

static const Module mod = {
    .name = "IControl_Apollo", .title = "IControl", .version = "0.1", .kind = MK_IFF, .file = "icontrol.prefs",
    .editor = "SYS:Prefs/IControl", .icon_tool = "SYS:Prefs/IControl",
    /* prefseditor.c:411-442: Save = Use (ENV:) then ENVARC:, stops at a failure; no protection bits changed */
    .mflags = MF_ENVFIRST | MF_NOPROTECT | MF_PRHD_ANY | MF_EXT,
    .xflags = XF_ENVARC_FALLBACK | XF_PRHD_SHORT | XF_CHUNK_FIRST | XF_NEED_CHUNK, .check_chunk = ictl_check,
    .chunks = ictl_ch, .nchunks = SIZEOF(ictl_ch), .keys = ictl_keys, .nkeys = SIZEOF(ictl_keys), .init = ictl_init,
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "IControl Preferences", .after = AFTER(after), .before_write = BEFORE(before),
    .exit = EXIT(ex),
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS IControl 1.4",
        "Intuition settings of ApolloOS (icontrol.prefs): menu type and look, screen dragging bounds and key, offscreen windows.",
           "ApolloOS")
AP_MODULE(mod, IControl_Apollo, "0.1 (25.11.2026)")

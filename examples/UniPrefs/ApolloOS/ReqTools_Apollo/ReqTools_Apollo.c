/* ReqTools_Apollo - the ApolloOS ReqTools editor (SYS:Prefs/ReqTools, "ReqTools 41.0 (11.09.2013)", AROS
 * workbench/prefs/reqtools, git 6230dc2a). Facts with file:line in docs/reqtools-apollo-spec-2026-11-25.md.
 *
 * The file ENV:ReqTools.prefs / ENVARC:ReqTools.prefs has no header (not IFF). reqtools.library reads 100 bytes
 * (rtfuncs.c:122-162): ULONG Flags, then 6 x {ULONG Size, ULONG ReqPos, UWORD LeftOffset, TopOffset, MinEntries,
 * MaxEntries} for File, Font, Palette, Screen Mode, Volume, Other. The editor reads and writes its whole
 * struct ReqToolsPrefs instead (prefs.c:66, 112): 152 bytes on 68k, the same fields after a 52-byte header
 * (PrefsSize, a SignalSemaphore, IsLoaded) that the library takes as Flags and the first requesters (spec bug 1).
 * The module writes the 100 bytes the library reads (RTA_EDITOR_FORMAT 1 writes the editor's 152 bytes) and reads
 * both: 152 bytes or more as the editor reads them, 100 to 151 as the library reads them.
 *
 * MK_ACTION: the module reads and writes the file itself. No live effect: the editor never tells the library,
 * which reads the file once, when it is first opened (rtfuncs.c:117-165). CLI FROM,USE/S,SAVE/S (args.c:14).
 */
#include "kit.h"

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/ReqTools.catalog"   /* locale.c:15, catalogs/reqtools.cd numbers */
#else
#define TR(id, s) (s)
#endif

#define RTA_EDITOR_FORMAT 0      /* 1: write the editor's 152-byte struct (spec bug 1), 0: the library's 100 bytes */
#define RTA_LIBSIZE 100          /* RTPREFS_SIZE, compiler/include/libraries/reqtools.h:112 */
#define RTA_EDSIZE  152          /* sizeof(struct ReqToolsPrefs) on 68k, reqtools.h:99-109 */
#define RTA_HDR     52           /* PrefsSize 4 + SignalSemaphore 46 + IsLoaded 2 */
#define RTA_NREQ    6

#define RTA_ENV    "ENV:ReqTools.prefs"      /* prefs.c:32 */
#define RTA_ENVARC "ENVARC:ReqTools.prefs"   /* prefs.c:31 */

/* Flags, reqtools.h:119-138 */
#define RTA_DIRSFIRST  0x001
#define RTA_DIRSMIXED  0x002
#define RTA_IMMSORT    0x004
#define RTA_NOSCRFRONT 0x008
#define RTA_NOLED      0x010
#define RTA_DEFFONT    0x020
#define RTA_DOWHEEL    0x040
#define RTA_FKEYS      0x080
#define RTA_FANCY      0x100
#define RTA_MMBPARENT  0x200

typedef struct { u32 size, pos; u16 left, top, min, max; } RtaReq;
typedef struct { u8 hdr[RTA_HDR]; u32 flags; RtaReq rq[RTA_NREQ]; } RtaPrefs;

static u32 rta_be32(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
static u16 rta_be16(const u8 *b) { return (u16)(b[0] << 8 | b[1]); }
static void rta_put32(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }
static void rta_put16(u8 *b, u16 v) { b[0] = (u8)(v >> 8); b[1] = (u8)v; }

/* the editor's defaults (prefs.c:181-217) on its zeroed struct: Palette and Other keep Size 0, Min 0, Max 0
 * (prefs.c sets none of them; bug 6: a Reset after a read keeps those six fields, here they are always 0) */
void rta_defaults(RtaPrefs *p)
{
    int i;
    memset(p, 0, sizeof *p);
    for (i = 0; i < RTA_NREQ; i++) {
        p->rq[i].pos = i == 5 ? 0 : 4;          /* Other: REQPOS_POINTER, the rest REQPOS_TOPLEFTSCR */
        p->rq[i].left = 25;
        p->rq[i].top = 18;
    }
    p->rq[0].size = 75; p->rq[0].min = 10; p->rq[0].max = 50;
    for (i = 1; i < 5; i++)
        if (i != 2) { p->rq[i].size = 65; p->rq[i].min = 6; p->rq[i].max = 10; }
}

/* a file's bytes: 1 = read. 152 bytes or more: the editor's layout (prefs.c:66, its header kept); 100 to 151:
 * the library's (rtfuncs.c:130-161); fewer: not read, nothing changes (bug 7: the editor's partial Read already
 * changed its settings) */
int rta_decode(RtaPrefs *p, const u8 *b, u32 len)
{
    const u8 *f;
    int i;
    if (len < RTA_LIBSIZE) return 0;
    if (len >= RTA_EDSIZE) { memcpy(p->hdr, b, RTA_HDR); f = b + RTA_HDR; }
    else { memset(p->hdr, 0, RTA_HDR); f = b; }
    p->flags = rta_be32(f);
    for (i = 0; i < RTA_NREQ; i++) {
        const u8 *r = f + 4 + 16 * i;
        p->rq[i].size = rta_be32(r); p->rq[i].pos = rta_be32(r + 4);
        p->rq[i].left = rta_be16(r + 8); p->rq[i].top = rta_be16(r + 10);
        p->rq[i].min = rta_be16(r + 12); p->rq[i].max = rta_be16(r + 14);
    }
    return 1;
}

/* the bytes Save and Use write (fmt 1: the editor's 152, 0: the library's 100); returns their number */
u32 rta_encode(const RtaPrefs *p, u8 *b, int fmt)
{
    u8 *f = b;
    int i;
    if (fmt) { memcpy(b, p->hdr, RTA_HDR); f = b + RTA_HDR; }
    rta_put32(f, p->flags);
    for (i = 0; i < RTA_NREQ; i++) {
        u8 *r = f + 4 + 16 * i;
        rta_put32(r, p->rq[i].size); rta_put32(r + 4, p->rq[i].pos);
        rta_put16(r + 8, p->rq[i].left); rta_put16(r + 10, p->rq[i].top);
        rta_put16(r + 12, p->rq[i].min); rta_put16(r + 14, p->rq[i].max);
    }
    return fmt ? RTA_EDSIZE : RTA_LIBSIZE;
}

/* the colour wheel cycle (reqtoolseditor.c:251-255, 287-293 with the real bits, bug 2) */
int rta_wheel_get(u32 flags) { return !(flags & RTA_DOWHEEL) ? 0 : (flags & RTA_FANCY) ? 2 : 1; }
u32 rta_wheel_set(u32 flags, int w)
{
    flags &= ~(u32)(RTA_DOWHEEL | RTA_FANCY);
    if (w > 0) flags |= RTA_DOWHEEL;
    if (w > 1) flags |= RTA_FANCY;
    return flags;
}

/* one file: 1 = read */
static int rta_load(const char *path, RtaPrefs *p)
{
    u8 *b = NULL;
    u32 n = 0;
    int ok;
    if (!io_load(path, &b, &n)) return 0;
    ok = rta_decode(p, b, n);
    free(b);
    return ok;
}

/* one file, Open MODE_NEWFILE and one Write (prefs.c:88-118); 1 = written */
int rta_save(const char *path, const RtaPrefs *p)
{
    u8 b[RTA_EDSIZE];
    u32 n = rta_encode(p, b, RTA_EDITOR_FORMAT);
#ifndef AP_NO_GUI
    BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
    LONG w;
    if (!fh) return 0;
    w = Write(fh, b, n);
    Close(fh);
    return w == (LONG)n;
#else
    return io_save(path, b, n);
#endif
}

/* UniPrefs ReqTools_Apollo [FROM=file] USE|SAVE, as Prefs_HandleArgs (prefs.c:122-177, main.c:38-40): FROM read,
 * else ENV:, else ENVARC:, else the defaults with a message; USE or SAVE write ENV:, SAVE then ENVARC:. Without USE
 * or SAVE the editor opens its window and FROM is not read (main.c:38-72): -1. Its RC is always 0 (main.c:77). */
static int rta_cli(const char *from, int save, char *msg, int msglen)
{
    RtaPrefs p;
    if (save == 2) return -1;
    msg[0] = 0;
    rta_defaults(&p);
    if (from) {
        if (!rta_load(from, &p)) { snprintf(msg, msglen, "Can't read from input file"); return 0; }
    } else if (!rta_load(RTA_ENV, &p) && !rta_load(RTA_ENVARC, &p)) {
        snprintf(msg, msglen, "Can't read from file " RTA_ENVARC ".\nUsing default values.");
        rta_defaults(&p);
    }
    /* "Cant' open" in the editor (prefs.c:160, 173), bug 10 */
    if (!rta_save(RTA_ENV, &p)) snprintf(msg, msglen, "Can't open " RTA_ENV " for writing.");
    if (save == 1 && !rta_save(RTA_ENVARC, &p)) snprintf(msg, msglen, "Can't open " RTA_ENVARC " for writing.");
    return 0;
}

#ifdef AP_NO_GUI
/* host tests (tests/test_core.c): a file read and written again (0 = not read), the defaults as written */
u32 rta_test_rw(const u8 *in, u32 len, u8 *out, int fmt)
{
    RtaPrefs p;
    rta_defaults(&p);
    return rta_decode(&p, in, len) ? rta_encode(&p, out, fmt) : 0;
}
u32 rta_test_defaults(u8 *out, int fmt)
{
    RtaPrefs p;
    rta_defaults(&p);
    return rta_encode(&p, out, fmt);
}
int rta_test_cli(const char *from, int save, char *msg, int len) { return rta_cli(from, save, msg, len); }
#else
/* ---- the page (reqtoolseditor.c:331-506) ------------------------------------------------------- */

static RtaPrefs cur, start;     /* shown; read at start-up (the editor's backup, prefseditor.c:83) */
static int type, quiet, tested;
static Object *c_front, *c_font, *c_fkeys, *cy_wheel, *c_imm, *c_first, *c_mixed, *c_led, *c_mmb;
static Object *cy_type, *cy_pos, *sl_size, *s_x, *s_y, *s_min, *s_max;

static LONG getv(Object *o, ULONG a) { LONG v = 0; get(o, a, &v); return v; }

static void set_num(Object *o, ULONG v)
{
    char t[12];
    snprintf(t, sizeof t, "%lu", (unsigned long)v);
    nnset(o, MUIA_String_Contents, (ULONG)t);
}

static void show_type(void)                 /* SelectDefaultsHook, reqtoolseditor.c:178-193 */
{
    RtaReq *r = &cur.rq[type];
    quiet = 1;
    nnset(cy_pos, MUIA_Cycle_Active, r->pos <= 4 ? r->pos : 0);
    nnset(sl_size, MUIA_Numeric_Value, r->size <= 100 ? r->size : 100);
    set_num(s_x, r->left); set_num(s_y, r->top); set_num(s_min, r->min); set_num(s_max, r->max);
    quiet = 0;
}

static void show_all(void)                  /* ReqToolsPrefs2Gadgets, reqtoolseditor.c:277-303 */
{
    u32 f = cur.flags;
    quiet = 1;
    nnset(c_front, MUIA_Selected, !(f & RTA_NOSCRFRONT));
    nnset(c_font, MUIA_Selected, !!(f & RTA_DEFFONT));
    nnset(c_fkeys, MUIA_Selected, !!(f & RTA_FKEYS));
    nnset(cy_wheel, MUIA_Cycle_Active, rta_wheel_get(f));
    nnset(c_imm, MUIA_Selected, !!(f & RTA_IMMSORT));
    nnset(c_first, MUIA_Selected, !!(f & RTA_DIRSFIRST));
    nnset(c_mixed, MUIA_Selected, !!(f & RTA_DIRSMIXED));
    nnset(c_led, MUIA_Selected, !(f & RTA_NOLED));
    nnset(c_mmb, MUIA_Selected, !!(f & RTA_MMBPARENT));
    quiet = 0;
    show_type();
}

enum { G_FRONT, G_FONT, G_FKEYS, G_WHEEL, G_IMM, G_FIRST, G_MIXED, G_LED, G_MMB, G_TYPE, G_POS, G_SIZE, G_X, G_Y,
       G_MIN, G_MAX };

static void flag(u32 bit, int on) { if (on) cur.flags |= bit; else cur.flags &= ~bit; }

/* every gadget into cur at once (bug 3: the editor took the Defaults gadgets only on a Position change) */
HOOK(gad_func)
{
    RtaReq *r = &cur.rq[type];
    LONG v;
    (void)h;
    if (quiet) return 0;
    switch ((int)args[0]) {
    case G_FRONT: flag(RTA_NOSCRFRONT, !getv(o, MUIA_Selected)); break;
    case G_FONT: flag(RTA_DEFFONT, getv(o, MUIA_Selected)); break;
    case G_FKEYS: flag(RTA_FKEYS, getv(o, MUIA_Selected)); break;
    case G_WHEEL: cur.flags = rta_wheel_set(cur.flags, (int)getv(o, MUIA_Cycle_Active)); break;
    case G_IMM: flag(RTA_IMMSORT, getv(o, MUIA_Selected)); break;
    case G_FIRST: flag(RTA_DIRSFIRST, getv(o, MUIA_Selected)); break;
    case G_MIXED: flag(RTA_DIRSMIXED, getv(o, MUIA_Selected)); break;
    case G_LED: flag(RTA_NOLED, !getv(o, MUIA_Selected)); break;
    case G_MMB: flag(RTA_MMBPARENT, getv(o, MUIA_Selected)); break;
    case G_TYPE: type = (int)getv(o, MUIA_Cycle_Active); show_type(); break;
    case G_POS: r->pos = (u32)getv(o, MUIA_Cycle_Active); break;
    case G_SIZE: r->size = (u32)getv(o, MUIA_Numeric_Value); break;
    default:
        v = getv(o, MUIA_String_Integer);
        if (v < 0) v = 0;
        if (v > 65535) v = 65535;            /* UWORD fields (bug 5) */
        if ((int)args[0] == G_X) r->left = (u16)v;
        else if ((int)args[0] == G_Y) r->top = (u16)v;
        else if ((int)args[0] == G_MIN) r->min = (u16)v;
        else r->max = (u16)v;
        break;
    }
    return 0;
}
HOOKDEF(gad_hook, gad_func);

static void watch(Object *o, ULONG attr, int g)
{
    DoMethod(o, MUIM_Notify, attr, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&gad_hook, g);
}

static Object *mk_check(int g, Object **out)
{
    *out = MUI_MakeObject(MUIO_Checkmark, NULL);
    set(*out, MUIA_CycleChain, 1);
    watch(*out, MUIA_Selected, g);
    return *out;
}

static Object *mk_cycle(const char **labels, int g, Object **out)
{
    *out = MUI_MakeObject(MUIO_Cycle, NULL, labels);
    set(*out, MUIA_CycleChain, 1);
    watch(*out, MUIA_Cycle_Active, g);
    return *out;
}

static Object *mk_num(int g, Object **out)    /* reqtoolseditor.c:457-463: digits, "55555" wide */
{
    *out = StringObject, StringFrame, MUIA_Weight, 0, MUIA_CycleChain, TRUE, MUIA_String_Accept, "0123456789",
        MUIA_String_MaxLen, 6, MUIA_FixWidthTxt, "55555", End;
    watch(*out, MUIA_String_Contents, g);
    return HGroup, Child, *out, Child, HVSpace, End;
}

/* the prefs window's Test and Revert (prefseditor.c:369-409): Test writes ENV:, Revert writes the start-up
 * settings back to ENV: and shows them */
HOOK(test_func)
{
    (void)h; (void)o;
    if ((int)args[0] == 0) { if (rta_save(RTA_ENV, &cur)) tested = 1; }
    else if (tested) { if (rta_save(RTA_ENV, &start)) { tested = 0; cur = start; show_all(); } }
    return 0;
}
HOOKDEF(test_hook, test_func);

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    RtaPrefs t = cur;
    (void)p;
    switch ((int)(LONG)h->h_Data) {
    case 0:                                  /* Import... (systemprefswindow.c:344-386): no message on a failure */
        if (rta_load(path, &t)) { cur = t; show_all(); }
        return 0;
    case 1:                                  /* Export... */
        return rta_save(path, &cur) ? 0 : 1;
    case 2:                                  /* Reset to Defaults (prefs.c:181) */
        rta_defaults(&cur); show_all();
        return 0;
    }
    return 1;
}
static struct Hook fileop_hook[3];

static int pending(Page *p)
{
    (void)p;
    return tested || memcmp(&cur, &start, sizeof cur) != 0;
}

/* Save: ENV:, then ENVARC: (prefseditor.c:411-442); Use: ENV:. Written only when something changed or was
 * tested: the editor ghosts Save and Use otherwise (systemprefswindow.c:225-229) */
static const char *write_rt(Page *p, int archive)
{
    static char msg[120];
    (void)p;
    if (!pending(p)) return NULL;
    if (!rta_save(RTA_ENV, &cur)) { snprintf(msg, sizeof msg, "Can't open " RTA_ENV " for writing."); return msg; }
    if (archive && !rta_save(RTA_ENVARC, &cur)) {
        snprintf(msg, sizeof msg, "Can't open " RTA_ENVARC " for writing."); return msg;
    }
    tested = 0;
    start = cur;
    return NULL;
}

/* Cancel after Test: the start-up settings back into ENV: (prefseditor.c:444-455) */
static void closing(Page *p)
{
    (void)p;
    if (tested) rta_save(RTA_ENV, &start);
    tested = 0;
}

static Object *page(Page *p)
{
    static const char *wheel[4], *types[7], *pos[6];
    static const LONG wheel_id[] = { 14, 15, 16, 0 }, type_id[] = { 20, 21, 22, 23, 24, 25, 0 },
                      pos_id[] = { 27, 28, 29, 30, 31, 0 };
    Object *b_test, *b_revert;
    int i;
    p->wintitle = TR(1, "ReqTools Preferences");
    wheel[0] = "None"; wheel[1] = "Simple"; wheel[2] = "Fancy"; wheel[3] = NULL;
    types[0] = "File"; types[1] = "Font"; types[2] = "Palette"; types[3] = "Screen Mode"; types[4] = "Volume";
    types[5] = "Other"; types[6] = NULL;
    pos[0] = "Mouse pointer"; pos[1] = "Center in window"; pos[2] = "Center on screen"; pos[3] = "Top left of window";
    pos[4] = "Top left of screen"; pos[5] = NULL;
    TRL(wheel, wheel_id); TRL(types, type_id); TRL(pos, pos_id);

    /* PrefsEditor Setup (prefseditor.c:71-80): ENV:, else ENVARC:, else the defaults */
    rta_defaults(&cur);
    if (!rta_load(RTA_ENV, &cur) && !rta_load(RTA_ENVARC, &cur)) rta_defaults(&cur);
    start = cur;
    type = 0; tested = 0;
    for (i = 0; i < 3; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;
    p->closing = closing;

    sl_size = SliderObject, MUIA_Numeric_Min, 0, MUIA_Numeric_Max, 100, MUIA_Numeric_Format, "%3ld%%",
        MUIA_CycleChain, 1, End;                 /* ReqToolsStringify: 0..100, "%3d%%" (reqtoolseditor.c:338-343) */
    watch(sl_size, MUIA_Numeric_Value, G_SIZE);
    /* the prefs window's buttons, its catalog (prefswindow.c:61, prefswindow.cd 0 and 1) */
    b_test = SimpleButton((STRPTR)cat_str("System/Classes/Zune/PrefsWindow.catalog", 0, "_Test"));
    b_revert = SimpleButton((STRPTR)cat_str("System/Classes/Zune/PrefsWindow.catalog", 1, "_Revert"));
    DoMethod(b_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&test_hook, 0);
    DoMethod(b_revert, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&test_hook, 1);

    return VGroup,
        Child, HGroup,
            Child, VGroup, MUIA_Weight, 0,
                Child, VGroup, GroupFrameT(TR(2, "General")),
                    Child, HGroup,
                        Child, ColGroup(2),
                            Child, mk_check(G_FRONT, &c_front), Child, LLabel1(TR(6, "Pop screen to front")),
                            Child, mk_check(G_FONT, &c_font), Child, LLabel1(TR(11, "Use system default font")),
                            Child, mk_check(G_FKEYS, &c_fkeys), Child, LLabel1(TR(12, "Use function keys")),
                            End,
                        Child, HVSpace,
                        End,
                    Child, HGroup,
                        Child, Label1(TR(13, "Color wheel:")),
                        Child, mk_cycle(wheel, G_WHEEL, &cy_wheel),
                        Child, HVSpace,
                        End,
                    End,
                Child, HGroup, GroupFrameT(TR(3, "File Requester")),
                    Child, ColGroup(2),
                        Child, mk_check(G_IMM, &c_imm), Child, LLabel1(TR(7, "Immediate sort")),
                        Child, mk_check(G_FIRST, &c_first), Child, LLabel1(TR(8, "Display drawers first")),
                        Child, mk_check(G_MIXED, &c_mixed), Child, LLabel1(TR(9, "Mix files and drawers")),
                        Child, mk_check(G_LED, &c_led), Child, LLabel1(TR(10, "Disk activity LED")),
                        Child, mk_check(G_MMB, &c_mmb), Child, LLabel1(TR(17, "MMB gives parent")),
                        End,
                    Child, HVSpace,
                    End,
                End,
            Child, VGroup, GroupFrameT(TR(18, "Defaults")),
                Child, HGroup,
                    Child, Label1(TR(19, "\33bRequester:")),
                    Child, mk_cycle(types, G_TYPE, &cy_type),
                    End,
                Child, RectangleObject, MUIA_VertWeight, 0, MUIA_Rectangle_HBar, TRUE, End,
                Child, ColGroup(2),
                    Child, Label1(TR(26, "Position:")), Child, mk_cycle(pos, G_POS, &cy_pos),
                    Child, Label1(TR(4, "Size (% of visible height):")), Child, sl_size,
                    Child, Label1(TR(32, "\33bOffset")), Child, HVSpace,
                    Child, Label1("X:"), Child, mk_num(G_X, &s_x),
                    Child, Label1("Y:"), Child, mk_num(G_Y, &s_y),
                    Child, Label1(TR(33, "\33bNumber of visible entries")), Child, HVSpace,
                    Child, Label1(TR(34, "Minimum:")), Child, mk_num(G_MIN, &s_min),
                    Child, Label1(TR(35, "Maximum:")), Child, mk_num(G_MAX, &s_max),
                    End,
                Child, HVSpace,
                End,
            End,
        Child, HGroup, Child, b_test, Child, HSpace(0), Child, b_revert, End,
        End;
}

static void after(Page *p)
{
    (void)p;
    show_all();
}

#endif

static const Module mod = {
    .name = "ReqTools_Apollo", .title = "ReqTools", .version = "0.1", .kind = MK_ACTION,
    .editor = "SYS:Prefs/ReqTools", .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "ReqTools Preferences", .after = AFTER(after),
    .write = WRITE(write_rt),
    .mflags = MF_EXT, .cli = rta_cli,
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS ReqTools 41.0",
           "Settings of reqtools.library (ENV:ReqTools.prefs): size, position and offsets of each requester type, "
           "file requester and general options.", "ApolloOS")
AP_MODULE(mod, ReqTools_Apollo, "0.1 (25.11.2026)")

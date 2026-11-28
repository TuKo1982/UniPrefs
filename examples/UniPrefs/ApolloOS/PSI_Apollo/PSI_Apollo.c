/* PSI_Apollo - the ApolloOS public screen inspector (SYS:Prefs/PSI, "PSI 20.1 (10.06.2010)", AROS
 * workbench/prefs/PSI with workbench/libs/muiscreen, git 6230dc2a). Facts with file:line in
 * docs/psi-apollo-spec-2026-11-25.md.
 *
 * The file env:Zune/PublicScreens.iff (Use) and envarc:Zune/PublicScreens.iff (Save), muiscreen.h:18-19:
 *   FORM PREF, PRHD 6 zero bytes (openpubfile.c:64-80), then one MPUB chunk of 1084 bytes per screen in the list's
 *   sorted order (screenlist_class.c:175-204, writepubfile.c:57-90), the fields of fileformat.h:31-67 big endian:
 *     0 Version.l  4 Name[32]  36 Title[128]  164 Font[48]  212 Background[256]  468 DisplayID.l
 *     472 Width.w  474 Height.w  476 Depth  477 OverscanType  478 AutoScroll  479 NoDrag  480 Exclusive
 *     481 Interleaved  482 SysDefault  483 Behind  484 AutoClose  485 CloseGadget  486 DummyWasForeign
 *     487 SystemPens[20]  507 Reserved[9]  516 Palette 8 x {R.l G.l B.l}  612 rsvd 12 x 12  756 rsvd2 10 x 32
 *     1076 Changed.l (written 0)  1080 UserData.l (the library writes 4 uninitialised bytes: bug 1; here 0)
 * MK_ACTION: the list is kept here; the page opens and closes screens itself through muiscreen.library.
 */
#include "kit.h"

#ifndef AP_NO_GUI
#include <graphics/displayinfo.h>
#include <intuition/screens.h>
#define CATALOG "System/Prefs/PSI.catalog"   /* psi.c:41, catalogs/psi.cd numbers */
#else
#define TR(id, s) (s)
#endif

#define PSA_SIZE    1084
#define PSA_NAME    4
#define PSA_NAMELEN 32
#define PSA_TITLE   36
#define PSA_FONT    164
#define PSA_BACK    212
#define PSA_ID      468
#define PSA_W       472
#define PSA_H       474
#define PSA_DEPTH   476
#define PSA_OSCAN   477
#define PSA_FLAGS   478          /* AutoScroll .. CloseGadget, 8 bytes */
#define PSA_PENS    487
#define PSA_PAL     516
#define PSA_CHANGED 1076
#define PSA_USER    1080
#define PSA_UNNAMED "(unnamed)"  /* PSD_INITIAL_NAME, muiscreen.h:13 */

#define PSA_USE  "env:Zune/PublicScreens.iff"     /* PSD_FILENAME_USE */
#define PSA_SAVE "envarc:Zune/PublicScreens.iff"  /* PSD_FILENAME_SAVE */

typedef struct { u8 d[PSA_SIZE]; int changed; } PsaDesc;
typedef struct { PsaDesc *v; int n, cap; } PsaList;

static u32 psa_be32(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
static void psa_put32(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }

static int psa_lc(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
static int psa_stricmp(const char *a, const char *b)
{
    while (*a && psa_lc((u8)*a) == psa_lc((u8)*b)) { a++; b++; }
    return psa_lc((u8)*a) - psa_lc((u8)*b);
}
static const char *psa_name(const PsaDesc *e) { return (const char *)e->d + PSA_NAME; }

/* ScreenList_CompareFunc (screenlist_class.c:82-90) as Zune's list calls it (list.c:3122): "(unnamed)" last,
 * the others by name, case ignored */
static int psa_cmp(const PsaDesc *e1, const PsaDesc *e2)
{
    if (!strcmp(psa_name(e1), PSA_UNNAMED)) return strcmp(psa_name(e2), PSA_UNNAMED) ? 1 : 0;
    if (!strcmp(psa_name(e2), PSA_UNNAMED)) return -1;
    return psa_stricmp(psa_name(e1), psa_name(e2));
}

/* MUIM_List_Sort of Zune (list.c, List__MUIM_Sort): a selection sort, so equal names keep its order */
void psa_sort(PsaList *l)
{
    int i, j, m;
    for (i = 0; i < l->n - 1; i++) {
        m = i;
        for (j = i + 1; j < l->n; j++)
            if (psa_cmp(&l->v[m], &l->v[j]) > 0) m = j;
        if (m != i) { PsaDesc t = l->v[i]; l->v[i] = l->v[m]; l->v[m] = t; }
    }
}

void psa_clear(PsaList *l) { free(l->v); l->v = NULL; l->n = l->cap = 0; }

/* one entry at the bottom (MUIV_List_Insert_Bottom), or sorted (Insert_Sorted = bottom, then the sort,
 * list.c:2840-2843, 2938); the construct hook clears Changed and UserData (screenlist_class.c:60-71) */
PsaDesc *psa_add(PsaList *l, const u8 *d, int sorted)
{
    PsaDesc *e;
    if (l->n == l->cap) {
        int c = l->cap ? l->cap * 2 : 8;
        PsaDesc *v = realloc(l->v, c * sizeof *v);
        if (!v) return NULL;
        l->v = v; l->cap = c;
    }
    e = &l->v[l->n++];
    memcpy(e->d, d, PSA_SIZE);
    e->changed = 0;
    psa_put32(e->d + PSA_CHANGED, 0);
    psa_put32(e->d + PSA_USER, 0);
    e->d[PSA_NAME + PSA_NAMELEN - 1] = 0;
    if (sorted) { psa_sort(l); return NULL; }
    return e;
}

/* a file read as ScreenList_Load (screenlist_class.c:145-171): 0 = not opened (OpenIFF refuses a file not
 * beginning with FORM, CAT or LIST, iffparse openiff.c:79-137; the list stays); else the list is cleared (clear),
 * then each MPUB of the FORM PREF is added sorted while it is 1084 bytes long: a chunk of another size ends the
 * read (readpubfile.c:56-97) */
int psa_parse(PsaList *l, const u8 *b, u32 len, int clear)
{
    u32 pos, end, sz;
    if (len < 12 || (memcmp(b, "FORM", 4) && memcmp(b, "CAT ", 4) && memcmp(b, "LIST", 4))) return 0;
    if (clear) l->n = 0;
    if (memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return 1;
    end = 8 + psa_be32(b + 4);
    if (end > len) end = len;
    for (pos = 12; pos + 8 <= end; pos += 8 + sz + (sz & 1)) {
        sz = psa_be32(b + pos + 4);
        if (pos + 8 + sz > end) break;                  /* a chunk past the end: ParseIFF fails */
        if (memcmp(b + pos, "MPUB", 4)) continue;
        if (sz != PSA_SIZE) break;
        psa_add(l, b + pos + 8, 1);
    }
    return 1;
}

/* the file Save, Use and Save As write: the list sorted first (screenlist_class.c:182), Changed 0 */
u8 *psa_build(PsaList *l, u32 *len)
{
    u32 n = 26 + (u32)l->n * (8 + PSA_SIZE), o = 26;
    u8 *b = malloc(n);
    int i;
    if (!b) return NULL;
    psa_sort(l);
    memcpy(b, "FORM", 4); psa_put32(b + 4, n - 8); memcpy(b + 8, "PREFPRHD", 8);
    psa_put32(b + 16, 6); memset(b + 20, 0, 6);
    for (i = 0; i < l->n; i++, o += 8 + PSA_SIZE) {
        l->v[i].changed = 0;
        psa_put32(l->v[i].d + PSA_CHANGED, 0);
        memcpy(b + o, "MPUB", 4); psa_put32(b + o + 4, PSA_SIZE);
        memcpy(b + o + 8, l->v[i].d, PSA_SIZE);
        psa_put32(b + o + 8 + PSA_USER, 0);             /* bug 1: the library writes stack bytes there */
    }
    *len = n;
    return b;
}

/* a new screen: MUIS_AllocPubScreenDesc(NULL) (allocpubscreendesc.c:52-99) from the Workbench screen's mode, size,
 * depth and flags; interleaved = its bitmap flags & BMF_INTERLEAVED as they are (8, not 1: allocpubscreendesc.c:70) */
void psa_default(u8 *d, u32 modeid, u16 w, u16 h, u8 depth, int autoscroll, u8 interleaved, int behind)
{
    static const u8 pens[12] = { 0, 1, 1, 2, 1, 3, 1, 0, 2, 1, 2, 1 };
    static const u8 pal[8][3] = { { 0xAA, 0xAA, 0xAA }, { 0, 0, 0 }, { 0xFF, 0xFF, 0xFF }, { 0x66, 0x88, 0xBB },
                                  { 0xEE, 0x44, 0x44 }, { 0x55, 0xDD, 0x55 }, { 0x00, 0x44, 0xDD },
                                  { 0xEE, 0x99, 0x00 } };
    int i, c;
    memset(d, 0, PSA_SIZE);
    strcpy((char *)d + PSA_NAME, PSA_UNNAMED);
    strcpy((char *)d + PSA_TITLE, "Zune Public Screen");    /* PSD_INITIAL_TITLE, muiscreen.h:14 */
    psa_put32(d + PSA_ID, modeid);
    d[PSA_W] = (u8)(w >> 8); d[PSA_W + 1] = (u8)w; d[PSA_H] = (u8)(h >> 8); d[PSA_H + 1] = (u8)h;
    d[PSA_DEPTH] = depth;
    d[PSA_OSCAN] = 1;                                        /* OSCAN_TEXT */
    d[PSA_FLAGS] = autoscroll ? 1 : 0;
    d[PSA_FLAGS + 3] = interleaved;
    d[PSA_FLAGS + 5] = behind ? 1 : 0;
    memcpy(d + PSA_PENS, pens, 12);
    for (i = 0; i < 8; i++)
        for (c = 0; c < 3; c++) memset(d + PSA_PAL + 12 * i + 4 * c, pal[i][c], 4);
}

/* Copy (screenpanel_class.c:148-167): the name becomes ">" and its first 30 characters */
void psa_copy_name(u8 *d)
{
    char t[PSA_NAMELEN];
    memcpy(t, d + PSA_NAME, PSA_NAMELEN);
    t[PSA_NAMELEN - 1] = 0;
    d[PSA_NAME] = '>';
    memcpy(d + PSA_NAME + 1, t, PSA_NAMELEN - 2);
    d[PSA_NAME + PSA_NAMELEN - 1] = 0;
}

static int psa_load(PsaList *l, const char *path, int clear)
{
    u8 *b = NULL;
    u32 n = 0;
    int r;
    if (!io_load(path, &b, &n)) return 0;
    r = psa_parse(l, b, n, clear);
    free(b);
    return r;
}

/* 1 = written; Open MODE_NEWFILE: a missing drawer is not made (openpubfile.c:57) */
static int psa_save(PsaList *l, const char *path)
{
    u32 n = 0;
    u8 *b = psa_build(l, &n);
    int ok;
    if (!b) return 0;
#ifndef AP_NO_GUI
    {
        BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
        ok = 0;
        if (fh) { ok = Write(fh, b, n) == (LONG)n; Close(fh); }
    }
#else
    ok = io_save(path, b, n);
#endif
    free(b);
    return ok;
}
int psa_save_file(PsaList *l, const char *path) { return psa_save(l, path); }
int psa_load_file(PsaList *l, const char *path, int clear) { return psa_load(l, path, clear); }

#ifdef AP_NO_GUI
/* host tests (tests/test_core.c): a file read (*ok = Load's result, *n entries) and written as Save writes it;
 * extra (1084 bytes or NULL) added at the bottom first, as New and Copy add */
u8 *psa_test_rw(const u8 *in, u32 len, const u8 *extra, int *ok, int *n, u32 *outlen)
{
    PsaList l = { NULL, 0, 0 };
    u8 *b;
    *ok = psa_parse(&l, in, len, 1);
    if (extra) psa_add(&l, extra, 0);
    *n = l.n;
    b = psa_build(&l, outlen);
    psa_clear(&l);
    return b;
}
#else
/* ---- the page: mainwindow_class.c, screenpanel_class.c, editwindow_class.c, editpanel_class.c ------------- */

static PsaList list;
static int dirty, editing = -1;
static struct Library *MSBase;              /* muiscreen.library: open/close the screens */
static Object *lv, *li, *b_new, *b_copy, *b_del, *b_edit, *b_open, *b_close, *b_jump;
static Object *ewin, *e_info, *e_name, *e_title, *e_font, *e_back, *e_flag[8], *e_modes, *e_oscan, *e_w, *e_h,
              *e_depth, *e_pal[8], *e_adj, *e_pen[9];
static ULONG *mode_ids;
static char **mode_names;
static int nmodes, pal_sel;
static ULONG pal_rgb[8][3];
static const int pen_slot[9] = { 2, 3, 4, 5, 6, 8, 9, 10, 11 };   /* TEXTPEN .. BARTRIMPEN (editpanel_class.c:535-543) */
static int pen_changed[9];

static LONG getv(Object *o, ULONG a) { LONG v = 0; get(o, a, &v); return v; }

/* muiscreen.library of ApolloOS (muiscreen.conf: version 1, OpenPubScreen -42, ClosePubScreen -48); another
 * muiscreen.library (MUI's) has other vectors: Open, Close and Delete then leave the screens alone */
static char *ms_open(u8 *d)
{
    register char *r __asm("d0");
    register struct Library *b __asm("a6") = MSBase;
    register u8 *a0 __asm("a0") = d;
    __asm volatile("jsr -42(a6)" : "=r"(r) : "r"(b), "r"(a0) : "d1", "a1", "memory");
    return r;
}
static LONG ms_close(const char *name)
{
    register LONG r __asm("d0");
    register struct Library *b __asm("a6") = MSBase;
    register const char *a0 __asm("a0") = name;
    __asm volatile("jsr -48(a6)" : "=r"(r) : "r"(b), "r"(a0) : "d1", "a1", "memory");
    return (WORD)r;
}

static int is_open(const char *name)        /* TestPubScreen, psi.c:273-290 */
{
    struct List *pl = LockPubScreenList();
    struct Node *n;
    int r = 0;
    for (n = pl->lh_Head; n->ln_Succ; n = n->ln_Succ)
        if (!psa_stricmp(n->ln_Name, name)) { r = 1; break; }
    UnlockPubScreenList();
    return r;
}

HOOK(disp_func)                             /* ScreenList_DisplayFunc, screenlist_class.c:94-141 */
{
    static char b1[PSA_NAMELEN + 4], b2[80];
    char **a = (char **)o;                    /* a2: the column texts, a1: the entry (its index + 1, 0 = title) */
    LONG i = (LONG)args;
    struct NameInfo ni;
    (void)h;
    if (!i) {
        static char t1[40], t2[40];
        snprintf(t1, sizeof t1, "\33b\33u%s", TR(32, "Name"));
        snprintf(t2, sizeof t2, "\33b\33u%s", TR(33, "Display Mode"));
        a[0] = ""; a[1] = t1; a[2] = t2;
        return 0;
    }
    {
        PsaDesc *e = &list.v[i - 1];
        snprintf(b1, sizeof b1, "%s%s", i - 1 == editing ? "\33b" : e->changed ? "\33u" : "", psa_name(e));
        if (!GetDisplayInfoData(NULL, (UBYTE *)&ni, sizeof ni, DTAG_NAME, psa_be32(e->d + PSA_ID)))
            snprintf((char *)ni.Name, sizeof ni.Name, "%s", TR(34, "(unknown)"));
        snprintf(b2, sizeof b2, "%s", (char *)ni.Name);
        a[0] = is_open(psa_name(e)) ? "\33b*" : " ";
        a[1] = b1; a[2] = b2;
    }
    return 0;
}
HOOKDEF(disp_hook, disp_func);

static void fill(int active)
{
    int i;
    set(li, MUIA_List_Quiet, TRUE);
    DoMethod(li, MUIM_List_Clear);
    for (i = 0; i < list.n; i++) DoMethod(li, MUIM_List_InsertSingle, (ULONG)(i + 1), MUIV_List_Insert_Bottom);
    set(li, MUIA_List_Quiet, FALSE);
    set(li, MUIA_List_Active, active < list.n ? active : MUIV_List_Active_Off);
}

static int active(void)
{
    LONG a = getv(li, MUIA_List_Active);
    return a >= 0 && a < list.n ? (int)a : -1;
}

static void states(void)                    /* ScreenPanel_SetStates, screenpanel_class.c:171-212 */
{
    int a = active(), op = a >= 0 && is_open(psa_name(&list.v[a]));
    set(b_copy, MUIA_Disabled, a < 0);
    set(b_del, MUIA_Disabled, a < 0);
    set(b_edit, MUIA_Disabled, a < 0);
    set(b_open, MUIA_Disabled, a < 0 || op || !MSBase);
    set(b_close, MUIA_Disabled, a < 0 || !op || !MSBase);
    set(b_jump, MUIA_Disabled, a < 0);
}

/* ---- the edit window ---- */

static void mode_info(void)                 /* EditPanel_Update text, editpanel_class.c:734-747 */
{
    LONG m = getv(e_modes, MUIA_List_Active);
    char t[120];
    if (m >= 0 && m < nmodes)
        snprintf(t, sizeof t, "%s (%ld x %ld x %ld)", mode_names[m], (long)getv(e_w, MUIA_String_Integer),
                 (long)getv(e_h, MUIA_String_Integer), (long)getv(e_depth, MUIA_Numeric_Value));
    else
        snprintf(t, sizeof t, "%s", TR(70, "Unknown Display Mode"));
    set(e_info, MUIA_Text_Contents, (ULONG)t);
}

static void mode_size(int level)            /* EditPanel_Update, editpanel_class.c:678-759 */
{
    LONG m = getv(e_modes, MUIA_List_Active);
    struct DimensionInfo di;
    if (m >= 0 && m < nmodes && GetDisplayInfoData(NULL, (UBYTE *)&di, sizeof di, DTAG_DIMS, mode_ids[m])) {
        if (level >= 1) set(e_depth, MUIA_Numeric_Max, di.MaxDepth);
        if (level >= 2) {
            struct Rectangle *r = &di.TxtOScan;
            switch (getv(e_oscan, MUIA_Cycle_Active)) {
            case 1: r = &di.StdOScan; break;
            case 2: r = &di.MaxOScan; break;
            case 3: r = &di.VideoOScan; break;
            }
            set(e_w, MUIA_String_Integer, r->MaxX - r->MinX + 1);
            set(e_h, MUIA_String_Integer, r->MaxY - r->MinY + 1);
        }
    }
    mode_info();
}

static void pal_show(int i)
{
    set(e_pal[i], MUIA_Colorfield_RGB, (ULONG)pal_rgb[i]);
}

HOOK(edit_func)
{
    int g = (int)args[0];
    (void)h; (void)o;
    if (g == 3) mode_size(3);
    else if (g == 2) mode_size(2);
    else if (g == 1) mode_info();
    else if (g >= 10 && g < 18) {             /* a colour chosen: the adjuster edits it */
        ULONG *rgb;
        pal_sel = g - 10;
        nnset(e_adj, MUIA_Coloradjust_RGB, (ULONG)pal_rgb[pal_sel]);
        (void)rgb;
    } else if (g == 20) {                     /* the adjuster moved */
        ULONG *rgb = NULL;
        get(e_adj, MUIA_Coloradjust_RGB, &rgb);
        if (rgb) { memcpy(pal_rgb[pal_sel], rgb, sizeof pal_rgb[0]); pal_show(pal_sel); }
    } else if (g >= 30 && g < 39) pen_changed[g - 30] = 1;
    return 0;
}
HOOKDEF(edit_hook, edit_func);

static void edit_load(const u8 *d)          /* EditPanel_SetScreen, editpanel_class.c:122-175 */
{
    int i;
    char t[16];
    u32 id = psa_be32(d + PSA_ID);
    set(e_name, MUIA_String_Contents, (ULONG)(d + PSA_NAME));
    set(e_title, MUIA_String_Contents, (ULONG)(d + PSA_TITLE));
    set(e_font, MUIA_String_Contents, (ULONG)(d + PSA_FONT));
    set(e_back, MUIA_String_Contents, (ULONG)(d + PSA_BACK));
    for (i = 0; i < 8; i++) set(e_flag[i], MUIA_Selected, d[PSA_FLAGS + i] != 0);
    /* MUIA_DispIDlist_CurrentID (displayidlist_class.c:135-179): the ID, else one of the same mode on any monitor */
    for (i = 0; i < nmodes && mode_ids[i] != id; i++) ;
    if (i == nmodes) for (i = 0; i < nmodes && (mode_ids[i] & ~MONITOR_ID_MASK) != (id & ~MONITOR_ID_MASK); i++) ;
    nnset(e_modes, MUIA_List_Active, i < nmodes ? i : MUIV_List_Active_Off);
    nnset(e_oscan, MUIA_Cycle_Active, d[PSA_OSCAN] <= 3 ? d[PSA_OSCAN] : 0);
    snprintf(t, sizeof t, "%u", (unsigned)(d[PSA_W] << 8 | d[PSA_W + 1])); nnset(e_w, MUIA_String_Contents, (ULONG)t);
    snprintf(t, sizeof t, "%u", (unsigned)(d[PSA_H] << 8 | d[PSA_H + 1])); nnset(e_h, MUIA_String_Contents, (ULONG)t);
    if (i < nmodes) mode_size(1);
    nnset(e_depth, MUIA_Numeric_Value, d[PSA_DEPTH]);
    for (i = 0; i < 8; i++) {
        int c;
        for (c = 0; c < 3; c++) pal_rgb[i][c] = psa_be32(d + PSA_PAL + 12 * i + 4 * c);
        pal_show(i);
    }
    pal_sel = 0;
    nnset(e_adj, MUIA_Coloradjust_RGB, (ULONG)pal_rgb[0]);
    for (i = 0; i < 9; i++) {
        signed char p = (signed char)d[PSA_PENS + pen_slot[i]];
        nnset(e_pen[i], MUIA_Cycle_Active, p >= 0 && p <= 3 ? p : p >= -4 && p <= -1 ? 8 + p : 0);
        pen_changed[i] = 0;
    }
    mode_info();
}

static void edit_store(u8 *d)               /* EditPanel_GetScreen, editpanel_class.c:179-231 */
{
    int i, c;
    LONG m = getv(e_modes, MUIA_List_Active);
    char *s;
    get(e_name, MUIA_String_Contents, &s); snprintf((char *)d + PSA_NAME, 32, "%s", s);
    get(e_title, MUIA_String_Contents, &s); snprintf((char *)d + PSA_TITLE, 128, "%s", s);
    get(e_font, MUIA_String_Contents, &s); snprintf((char *)d + PSA_FONT, 48, "%s", s);
    get(e_back, MUIA_String_Contents, &s); snprintf((char *)d + PSA_BACK, 256, "%s", s);
    for (i = 0; i < 8; i++) d[PSA_FLAGS + i] = getv(e_flag[i], MUIA_Selected) ? 1 : 0;
    if (m >= 0 && m < nmodes) psa_put32(d + PSA_ID, mode_ids[m]);
    i = (int)getv(e_w, MUIA_String_Integer); d[PSA_W] = (u8)(i >> 8); d[PSA_W + 1] = (u8)i;
    i = (int)getv(e_h, MUIA_String_Integer); d[PSA_H] = (u8)(i >> 8); d[PSA_H + 1] = (u8)i;
    d[PSA_DEPTH] = (u8)getv(e_depth, MUIA_Numeric_Value);
    d[PSA_OSCAN] = (u8)getv(e_oscan, MUIA_Cycle_Active);
    for (i = 0; i < 8; i++)
        for (c = 0; c < 3; c++) psa_put32(d + PSA_PAL + 12 * i + 4 * c, pal_rgb[i][c]);
    for (i = 0; i < 9; i++)                   /* bug 4: an untouched pen out of range is kept (the editor wrote 0) */
        if (pen_changed[i]) {
            LONG v = getv(e_pen[i], MUIA_Cycle_Active);
            d[PSA_PENS + pen_slot[i]] = (u8)(signed char)(v <= 3 ? v : v - 8);
        }
}

static Object *edit_window(void);

static void edit_close(int ok)              /* ScreenPanel_Finish, screenpanel_class.c:41-73 */
{
    if (editing < 0) return;
    if (ok) { edit_store(list.v[editing].d); list.v[editing].changed = 1; dirty = 1; }
    editing = -1;
    set(ewin, MUIA_Window_Open, FALSE);
    DoMethod(li, MUIM_List_Redraw, MUIV_List_Redraw_All);
    states();
}

HOOK(main_func)
{
    int a = active(), g = (int)args[0];
    u8 d[PSA_SIZE];
    (void)h; (void)o;
    switch (g) {
    case 0: {                                 /* New (screenpanel_class.c:137-144): the Workbench screen's values */
        struct Screen *wb = LockPubScreen(NULL);
        if (!wb) { DisplayBeep(NULL); break; }
        psa_default(d, GetVPModeID(&wb->ViewPort), (u16)wb->Width, (u16)wb->Height,
                    (u8)GetBitMapAttr(wb->RastPort.BitMap, BMA_DEPTH), (wb->Flags & AUTOSCROLL) != 0,
                    (u8)(GetBitMapAttr(wb->RastPort.BitMap, BMA_FLAGS) & BMF_INTERLEAVED), (wb->Flags & SCREENBEHIND) != 0);
        UnlockPubScreen(NULL, wb);
        psa_add(&list, d, 0); dirty = 1;
        fill(list.n - 1);
        break;
    }
    case 1:                                   /* Copy */
        if (a < 0) break;
        memcpy(d, list.v[a].d, PSA_SIZE);
        psa_copy_name(d);
        psa_add(&list, d, 0); dirty = 1;
        fill(list.n - 1);
        break;
    case 2:                                   /* Delete: the screen is closed too, not while it is edited */
        if (a < 0) break;
        if (a == editing) { DisplayBeep(NULL); break; }
        if (MSBase) ms_close(psa_name(&list.v[a]));
        memmove(&list.v[a], &list.v[a + 1], (list.n - a - 1) * sizeof list.v[0]);
        list.n--; dirty = 1;
        if (editing > a) editing--;
        fill(a);
        break;
    case 3:                                   /* Edit... (one edit window at a time here) */
        if (a < 0) break;
        if (editing >= 0 && editing != a) { DisplayBeep(NULL); break; }
        if (!ewin && !edit_window()) { DisplayBeep(NULL); break; }   /* made when first needed */
        if (editing < 0) {
            static char wt[PSA_NAMELEN + 40];
            editing = a;
            snprintf(wt, sizeof wt, "%s %s", TR(28, "Edit Screen:"), psa_name(&list.v[a]));
            set(ewin, MUIA_Window_Title, (ULONG)wt);
            edit_load(list.v[a].d);
            DoMethod(li, MUIM_List_Redraw, MUIV_List_Redraw_All);
        }
        set(ewin, MUIA_Window_Open, TRUE);
        break;
    case 4:                                   /* Open (screenpanel_class.c:229-247) */
        if (a < 0 || !MSBase || !ms_open(list.v[a].d)) DisplayBeep(NULL);
        DoMethod(li, MUIM_List_Redraw, MUIV_List_Redraw_All);
        break;
    case 5:                                   /* Close */
        if (a < 0 || !MSBase || !ms_close(psa_name(&list.v[a]))) DisplayBeep(NULL);
        DoMethod(li, MUIM_List_Redraw, MUIV_List_Redraw_All);
        break;
    case 6:                                   /* Jump (screenpanel_class.c:251-272): MUICFG_PublicScreen 0x24 */
        if (a < 0) { DisplayBeep(NULL); break; }
        DoMethod(app, MUIM_Application_SetConfigItem, 0x24, (ULONG)psa_name(&list.v[a]));
        break;
    case 8: edit_close(1); return 0;
    case 9: edit_close(0); return 0;
    }
    states();
    return 0;
}
HOOKDEF(main_hook, main_func);

static Object *btn(LONG id, const char *def, int g, LONG help, const char *hdef)
{
    Object *b = SimpleButton((STRPTR)TR(id, def));
    set(b, MUIA_ShortHelp, (ULONG)TR(help, hdef));
    DoMethod(b, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&main_hook, g);
    return b;
}

static void ewatch(Object *o, ULONG attr, int g)
{
    DoMethod(o, MUIM_Notify, attr, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&edit_hook, g);
}

static Object *estr(int max)
{
    return StringObject, StringFrame, MUIA_String_MaxLen, max, MUIA_String_AdvanceOnCR, TRUE, MUIA_CycleChain, 1, End;
}

static void modes_read(void)                /* DispIDlist (displayidlist_class.c:58-131): Workbench-able modes */
{
    ULONG id = INVALID_ID;
    int i, j;
    nmodes = 0;
    while ((id = NextDisplayInfo(id)) != INVALID_ID) {
        DisplayInfoHandle hd;
        struct NameInfo ni;
        struct DisplayInfo dsi;
        struct DimensionInfo di;
        if ((id & MONITOR_ID_MASK) == DEFAULT_MONITOR_ID || !(hd = FindDisplayInfo(id))) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&ni, sizeof ni, DTAG_NAME, 0)) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&dsi, sizeof dsi, DTAG_DISP, 0)) continue;
        if (!GetDisplayInfoData(hd, (UBYTE *)&di, sizeof di, DTAG_DIMS, 0)) continue;
        if (!(dsi.PropertyFlags & DIPF_IS_WB) || dsi.NotAvailable) continue;
        mode_ids = realloc(mode_ids, (nmodes + 1) * sizeof *mode_ids);
        mode_names = realloc(mode_names, (nmodes + 1) * sizeof *mode_names);
        if (!mode_ids || !mode_names) { nmodes = 0; return; }
        mode_ids[nmodes] = id;
        mode_names[nmodes++] = strdup((char *)ni.Name);
    }
    for (i = 0; i < nmodes - 1; i++)          /* sorted by name, case ignored */
        for (j = i + 1; j < nmodes; j++)
            if (psa_stricmp(mode_names[j], mode_names[i]) < 0) {
                ULONG t = mode_ids[i]; char *n = mode_names[i];
                mode_ids[i] = mode_ids[j]; mode_names[i] = mode_names[j]; mode_ids[j] = t; mode_names[j] = n;
            }
}

static Object *edit_window(void)
{
    static const char *pages[4], *oscan[5], *pens[9];
    static const LONG page_id[] = { 104, 105, 106, 0 }, oscan_id[] = { 100, 101, 102, 103, 0 };
    static const LONG flag_id[8] = { 42, 43, 44, 45, 47, 46, 48, 49 };   /* the file's order */
    static const char *const flag_en[8] = { "_Autoscroll", "No D_rag", "_Exclusive", "_Interleaved",
                                             "S_ystem Default", "Open Be_hind", "Auto Close", "Close Gadget" };
    static const LONG pen_id[9] = { 78, 79, 80, 81, 82, 84, 85, 86, 87 };
    static const char *const pen_en[9] = { "Text", "Shine", "Shadow", "Fill", "Filltext", "Highlight", "Bardetail",
                                            "Barblock", "Bartrim" };
    Object *ok, *cancel, *ml, *pens_g, *pal_g, *flags_g;
    int i;
    pages[0] = "Attributes"; pages[1] = "Display"; pages[2] = "Colors"; pages[3] = NULL;
    oscan[0] = "Text"; oscan[1] = "Graphics"; oscan[2] = "Extreme"; oscan[3] = "Maximum"; oscan[4] = NULL;
    TRL(pages, page_id); TRL(oscan, oscan_id);
    pens[0] = "0"; pens[1] = "1"; pens[2] = "2"; pens[3] = "3"; pens[4] = "-4"; pens[5] = "-3"; pens[6] = "-2";
    pens[7] = "-1"; pens[8] = NULL;
    modes_read();
    ml = ListObject, InputListFrame, MUIA_List_AdjustWidth, TRUE, End;
    for (i = 0; i < nmodes; i++) DoMethod(ml, MUIM_List_InsertSingle, (ULONG)mode_names[i], MUIV_List_Insert_Bottom);
    e_modes = ml;
    flags_g = ColGroup(4), End;
    for (i = 0; i < 8; i++) {
        e_flag[i] = MUI_MakeObject(MUIO_Checkmark, NULL);
        set(e_flag[i], MUIA_CycleChain, 1);
        DoMethod(flags_g, OM_ADDMEMBER, (ULONG)e_flag[i]);
        DoMethod(flags_g, OM_ADDMEMBER, (ULONG)LLabel1(TR(flag_id[i], flag_en[i])));
    }
    pal_g = HGroup, End;
    for (i = 0; i < 8; i++) {
        e_pal[i] = ColorfieldObject, TextFrame, MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_FixHeight, 16, End;
        DoMethod(e_pal[i], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&edit_hook,
                 10 + i);
        DoMethod(pal_g, OM_ADDMEMBER, (ULONG)e_pal[i]);
    }
    pens_g = ColGroup(6), GroupFrameT(TR(75, "System Pens")), End;
    for (i = 0; i < 9; i++) {
        e_pen[i] = MUI_MakeObject(MUIO_Cycle, NULL, pens);
        ewatch(e_pen[i], MUIA_Cycle_Active, 30 + i);
        DoMethod(pens_g, OM_ADDMEMBER, (ULONG)Label1(TR(pen_id[i], pen_en[i])));
        DoMethod(pens_g, OM_ADDMEMBER, (ULONG)e_pen[i]);
    }
    e_adj = ColoradjustObject, End;
    ewatch(e_adj, MUIA_Coloradjust_RGB, 20);
    e_oscan = MUI_MakeObject(MUIO_Cycle, NULL, oscan);
    e_w = estr(8); e_h = estr(8);
    set(e_w, MUIA_String_Accept, (ULONG)"0123456789"); set(e_h, MUIA_String_Accept, (ULONG)"0123456789");
    e_depth = SliderObject, MUIA_Numeric_Min, 1, MUIA_Numeric_Max, 24, MUIA_CycleChain, 1, End;
    ewatch(ml, MUIA_List_Active, 3);
    ewatch(e_oscan, MUIA_Cycle_Active, 2);
    ewatch(e_w, MUIA_String_Acknowledge, 1);
    ewatch(e_h, MUIA_String_Acknowledge, 1);
    ewatch(e_depth, MUIA_Numeric_Value, 1);
    ok = SimpleButton((STRPTR)TR(16, "_OK"));
    cancel = SimpleButton((STRPTR)TR(17, "Cancel"));
    set(ok, MUIA_ShortHelp, (ULONG)TR(131, "Exit and remember\nchanges for this screen."));
    set(cancel, MUIA_ShortHelp, (ULONG)TR(132, "Exit and \33bdiscard\33n\nchanges for this screen."));
    DoMethod(ok, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&main_hook, 8);
    DoMethod(cancel, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&main_hook, 9);
    ewin = WindowObject, MUIA_Window_ID, MAKE_ID('E', 'D', 'I', 'T'),
        WindowContents, VGroup,
            Child, e_info = TextObject, TextFrame, MUIA_Background, MUII_TextBack, MUIA_Text_PreParse, "\33c", End,
            Child, RegisterGroup(pages), MUIA_CycleChain, 1,
                Child, ColGroup(2),
                    Child, Label2(TR(36, "Public _Name:")), Child, e_name = estr(PSA_NAMELEN),
                    Child, Label2(TR(37, "Screen _Title:")), Child, e_title = estr(128),
                    Child, Label2(TR(39, "Default _Font:")),
                    Child, PopaslObject, MUIA_Popstring_String, e_font = estr(48), MUIA_Popstring_Button,
                        PopButton(MUII_PopUp), MUIA_Popasl_Type, ASL_FontRequest, End,
                    Child, Label2(TR(40, "_Background:")),
                    Child, PopaslObject, MUIA_Popstring_String, e_back = estr(256), MUIA_Popstring_Button,
                        PopButton(MUII_PopUp), MUIA_Popasl_Type, ASL_FileRequest, End,
                    Child, Label(TR(41, "Flags:")), Child, flags_g,
                    End,
                Child, HGroup,
                    Child, ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, ml, End,
                    Child, ColGroup(2),
                        Child, Label1(TR(50, "O_verscan:")), Child, e_oscan,
                        Child, Label2(TR(51, "_Size:")),
                        Child, HGroup, Child, e_w, Child, Label2(TR(52, "_x")), Child, e_h, End,
                        Child, Label2(TR(53, "_Depth:")), Child, e_depth,
                        End,
                    End,
                Child, VGroup,
                    Child, VGroup, GroupFrameT(TR(72, "Palette")),
                        Child, HGroup, Child, CLabel(TR(73, "First 4 colors")), Child, CLabel(TR(74, "Last 4 colors")), End,
                        Child, pal_g, Child, e_adj, End,
                    Child, pens_g,
                    End,
                End,
            Child, HGroup, MUIA_Group_SameSize, TRUE, Child, ok, Child, HSpace(0), Child, cancel, End,
            End,
        End;
    if (ewin) {
        DoMethod(app, OM_ADDMEMBER, (ULONG)ewin);
        DoMethod(ewin, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, MUIV_Notify_Self, 3, MUIM_CallHook,
                 (ULONG)&main_hook, 9);
    }
    return ewin;
}

/* ---- Project and Edit menus (mainwindow_class.c:164-202): the host's Open..., Save As..., Last Saved, Restore;
 * Append... is a menu entry of the page ---- */
static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    (void)p;
    switch ((int)(LONG)h->h_Data) {
    case 0: edit_close(0); if (psa_load(&list, path, 1)) dirty = 1; fill(0); break;          /* Open... */
    case 1: return psa_save(&list, path) ? (fill(0), 0) : 1;                              /* Save As... */
    case 3: edit_close(0); if (psa_load(&list, PSA_SAVE, 1)) dirty = 1; fill(0); break;     /* Last Saved */
    case 4: edit_close(0); if (psa_load(&list, PSA_USE, 1)) dirty = 0; fill(0); break;      /* Restore */
    }
    states();
    return 0;
}
static struct Hook fileop_hook[5];

static LONG append_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register ULONG *x __asm("a1"))
{
    struct FileRequester *fr;
    char path[512];
    (void)h; (void)p; (void)x;
    if (!(fr = MUI_AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG)TR(31, "Append PublicScreen File"),
                                       ASLFR_InitialDrawer, (ULONG)"envarc:Zune", ASLFR_InitialPattern, (ULONG)"#?.iff",
                                       ASLFR_DoPatterns, TRUE, ASLFR_RejectIcons, TRUE, TAG_DONE))) return 0;
    if (MUI_AslRequestTags(fr, TAG_DONE) && *fr->fr_File) {
        snprintf(path, sizeof path, "%s", fr->fr_Drawer);
        AddPart((STRPTR)path, fr->fr_File, sizeof path);
        if (psa_load(&list, path, 0)) dirty = 1;
        fill(0);
        states();
    }
    MUI_FreeAslRequest(fr);
    return 0;
}
static struct Hook append_hook = { { NULL, NULL }, (APTR)append_func, NULL, NULL };

static int pending(Page *p) { (void)p; return dirty; }

/* Save: env:, then envarc: (mainwindow_class.c:58-71); Use: env:. The edit window is closed without its
 * changes first, as when the editor quits (psi.c:474) */
static const char *write_psi(Page *p, int archive)
{
    static char msg[120];
    (void)p;
    edit_close(0);
    if (!psa_save(&list, PSA_USE)) { snprintf(msg, sizeof msg, "Cannot write %s", PSA_USE); return msg; }
    if (archive && !psa_save(&list, PSA_SAVE)) { snprintf(msg, sizeof msg, "Cannot write %s", PSA_SAVE); return msg; }
    dirty = 0;
    fill(active());
    return NULL;
}

static Object *page(Page *p)
{
    Object *lvo;
    int i;
    p->wintitle = "PSI - Public Screen Inspector";
    psa_clear(&list);
    psa_load(&list, PSA_USE, 1);              /* mainwindow_class.c:282 */
    dirty = 0; editing = -1;
    if (!MSBase) {
        MSBase = OpenLibrary((STRPTR)"muiscreen.library", 0);
        if (MSBase && MSBase->lib_Version != 1) { CloseLibrary(MSBase); MSBase = NULL; }
    }
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = i == 2 ? NULL : &fileop_hook[i];
    }
    p->menu[0].label = TR(2, "Append...");
    p->menu[0].key = "P";
    p->menu[0].hook = &append_hook;
    p->pending = pending;
    li = ListObject, InputListFrame, MUIA_List_Format, "DELTA=2,,", MUIA_List_Title, TRUE,
        MUIA_List_DisplayHook, (ULONG)&disp_hook, MUIA_List_AutoVisible, TRUE, End;
    lvo = lv = ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, li, End;
    set(lv, MUIA_ShortHelp, (ULONG)TR(133, "List of defined\npublic screens."));
    DoMethod(lv, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&main_hook, 3);
    DoMethod(li, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&main_hook, 7);
    return VGroup, MUIA_Group_VertSpacing, 0,
        Child, lvo,
        Child, ColGroup(4), GroupSpacing(0), MUIA_Group_SameSize, TRUE,
            Child, b_new = btn(20, "_New", 0, 134, "Create a new\npublic screen."),
            Child, b_copy = btn(21, "_Copy", 1, 135, "Create a copy\nof current screen."),
            Child, b_del = btn(22, "_Delete", 2, 136, "Delete current\npublic screen."),
            Child, b_edit = btn(23, "_Edit...", 3, 137, "Edit current\npublic screen."),
            Child, b_open = btn(24, "_Open", 4, 138, "Open current\npublic screen."),
            Child, b_close = btn(25, "_Close", 5, 139, "Close current\npublic screen."),
            Child, b_jump = btn(26, "_Jump", 6, 140, "Jump to current\npublic screen."),
            Child, HVSpace,
            End,
        End;
}

static void after(Page *p)
{
    (void)p;
    fill(0);
    states();
}

static void ex(void)
{
    int i;
    ewin = NULL;                              /* disposed with the application */
    psa_clear(&list);
    for (i = 0; i < nmodes; i++) free(mode_names[i]);
    free(mode_names); free(mode_ids);
    mode_names = NULL; mode_ids = NULL; nmodes = 0;
    if (MSBase) { CloseLibrary(MSBase); MSBase = NULL; }
}
#endif

static const Module mod = {
    .name = "PSI_Apollo", .title = "PSI", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/PSI",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "PSI - Public Screen Inspector", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_psi),
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS PSI 20.1",
           "The public screens of Zune (env:Zune/PublicScreens.iff): name, title, font, display mode, size, colours "
           "and pens of each; opens and closes them.", "ApolloOS")
AP_MODULE(mod, PSI_Apollo, "0.1 (25.11.2026)")

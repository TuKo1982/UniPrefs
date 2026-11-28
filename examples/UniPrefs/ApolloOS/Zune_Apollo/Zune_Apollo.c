/* Zune_Apollo - the ApolloOS Zune (MUI) preferences editor, global settings (SYS:Prefs/Zune, "Zune 0.2
 * (22.02.2006)", AROS workbench/prefs/Zune with the Configdata and Dataspace classes of
 * workbench/libs/muimaster, git 6230dc2a). Facts with file:line in docs/zune-apollo-spec-2026-11-25.md.
 *
 * The file ENV:zune/global.prefs / ENVARC:zune/global.prefs (zune.c:695-698, configdata.c:339-343):
 *   FORM PREF, PRHD 6 zero bytes (configdata.c:997-1012), one MUIC chunk (configdata.c:1048-1049) holding the
 *   records of a Dataspace in its list order: ID.l LEN.l DATA[LEN] (dataspace.c:242-273), no padding between
 *   records, the chunk padded to an even size by iffparse. A ULONG setting is 4 bytes big endian, a text its bytes
 *   and a NUL. A setting equal to its default has no record (configdata.c:797-991).
 * Save and Use build the file from the global file as it is now in ENV: (else ENVARC:) and put every gadget's
 * value into it in the order of the pages' GadgetsToConfig (zune.c:669-704): a record set again moves to the end
 * (dataspace.c:94-128), the records no gadget sets (window positions, the classes' own pages) stay in front.
 * MK_ACTION: the module reads and writes the file itself. No live effect: a Zune application reads the file when it
 * starts (configdata.c:290-345); Test writes ENV: as Use does (zune.c:606-614).
 */
#include "kit.h"

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Zune.catalog"   /* locale.c:12, catalogs/zune.cd numbers */
#else
#define TR(id, s) (s)
#endif

#define ZNA_ENV       "ENV:zune/global.prefs"
#define ZNA_ENVARC    "ENVARC:zune/global.prefs"
#define ZNA_STRMAX    79          /* a Zune string gadget's default buffer, 80 bytes (string.c:479) */

/* ---- the Dataspace (dataspace.c) ---------------------------------------------------------------- */

typedef struct { u32 id, len; u8 *d; } ZnaRec;
typedef struct { ZnaRec *r; int n, cap; } ZnaDs;

void zna_ds_free(ZnaDs *s)
{
    int i;
    for (i = 0; i < s->n; i++) free(s->r[i].d);
    free(s->r);
    s->r = NULL; s->n = s->cap = 0;
}

static int zna_find_i(const ZnaDs *s, u32 id)
{
    int i;
    for (i = 0; i < s->n; i++) if (s->r[i].id == id) return i;
    return -1;
}

int zna_ds_remove(ZnaDs *s, u32 id)
{
    int i = zna_find_i(s, id);
    if (i < 0) return 0;
    free(s->r[i].d);
    memmove(&s->r[i], &s->r[i + 1], (s->n - i - 1) * sizeof *s->r);
    s->n--;
    return 1;
}

/* MUIM_Dataspace_Add (dataspace.c:94-128): no data, a length below 1 or ID 0 is not added; a record of that ID
 * goes, the new one is put at the end */
int zna_ds_add(ZnaDs *s, u32 id, const u8 *d, u32 len)
{
    u8 *c;
    if (!d || len < 1 || id < 1) return 0;
    if (!(c = malloc(len))) return 0;
    memcpy(c, d, len);
    zna_ds_remove(s, id);
    if (s->n == s->cap) {
        int n = s->cap ? s->cap * 2 : 32;
        ZnaRec *r = realloc(s->r, n * sizeof *r);
        if (!r) { free(c); return 0; }
        s->r = r; s->cap = n;
    }
    s->r[s->n].id = id; s->r[s->n].len = len; s->r[s->n].d = c;
    s->n++;
    return 1;
}

const ZnaRec *zna_ds_find(const ZnaDs *s, u32 id)
{
    int i = zna_find_i(s, id);
    return i < 0 ? NULL : &s->r[i];
}

int zna_ds_copy(ZnaDs *to, const ZnaDs *from)
{
    int i;
    to->r = NULL; to->n = to->cap = 0;
    for (i = 0; i < from->n; i++)
        if (!zna_ds_add(to, from->r[i].id, from->r[i].d, from->r[i].len)) return 0;
    return 1;
}

static u32 zna_be32(const u8 *b) { return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3]; }
static void zna_put32(u8 *b, u32 v) { b[0] = (u8)(v >> 24); b[1] = (u8)(v >> 16); b[2] = (u8)(v >> 8); b[3] = (u8)v; }

/* MUIM_Configdata_Load (configdata.c:1077-1114) on a file's bytes: 0 = not loaded (AROS OpenIFF refuses a file
 * not beginning with FORM, CAT or LIST, iffparse openiff.c:79-137); else 1, each MUIC chunk of the FORM PREF read
 * record after record (dataspace.c:194-240). A record running past its chunk is left out (bug 3: the editor copies
 * the bytes after the chunk) */
int zna_parse(ZnaDs *s, const u8 *b, u32 len)
{
    u32 pos, end, sz;
    if (len < 12 || (memcmp(b, "FORM", 4) && memcmp(b, "CAT ", 4) && memcmp(b, "LIST", 4))) return 0;
    if (memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return 1;
    end = 8 + zna_be32(b + 4);
    if (end > len) end = len;
    for (pos = 12; pos + 8 <= end; pos += 8 + sz + (sz & 1)) {
        u32 p, e;
        sz = zna_be32(b + pos + 4);
        if (pos + 8 + sz > end) break;
        if (memcmp(b + pos, "MUIC", 4)) continue;
        for (p = pos + 8, e = pos + 8 + sz; p + 8 <= e; ) {
            u32 id = zna_be32(b + p), l = zna_be32(b + p + 4);
            p += 8;
            if (l > e - p) break;
            zna_ds_add(s, id, b + p, l);
            p += l;
        }
    }
    return 1;
}

/* MUIM_Configdata_Save (configdata.c:1017-1061): FORM PREF, PRHD, MUIC with every record */
u8 *zna_build(const ZnaDs *s, u32 *len)
{
    u32 m = 0, n, o;
    int i;
    u8 *b;
    for (i = 0; i < s->n; i++) m += 8 + s->r[i].len;
    n = 12 + 14 + 8 + m + (m & 1);
    if (!(b = malloc(n))) return NULL;
    memcpy(b, "FORM", 4); zna_put32(b + 4, n - 8); memcpy(b + 8, "PREFPRHD", 8);
    zna_put32(b + 16, 6); memset(b + 20, 0, 6);
    memcpy(b + 26, "MUIC", 4); zna_put32(b + 30, m);
    for (o = 34, i = 0; i < s->n; i++) {
        zna_put32(b + o, s->r[i].id); zna_put32(b + o + 4, s->r[i].len);
        memcpy(b + o + 8, s->r[i].d, s->r[i].len);
        o += 8 + s->r[i].len;
    }
    if (m & 1) b[o] = 0;
    *len = n;
    return b;
}

/* ---- Configdata's defaults (configdata.c:62-282) ------------------------------------------------- */

typedef struct { u16 id; u32 v; } ZnaDefU;
static const ZnaDefU zna_defu[] = {         /* DefULValues, configdata.c:180-225 */
    { 0x01, 4 }, { 0x02, 4 }, { 0x03, 3 }, { 0x50a, 0 }, { 0x04, 3 }, { 0x7a, 0 }, { 0x1d, 0 }, { 0x404, 1 },
    { 0x05, 4 }, { 0x06, 1 }, { 0x07, 6 }, { 0x08, 3 }, { 0x12, 0 }, { 0x11, 2 }, { 0x1a, 0 }, { 0x19, 0 },
    { 0x0b, 1 }, { 0x1b, 0 }, { 0x0c, 0 }, { 0x0a, 1 }, { 0x0d, 0 }, { 0x0f, 1 }, { 0x10, 1 }, { 0x83, 0 },
    { 0x09, 0 }, { 0x7b, 0 }, { 0x94, 1 }, { 0x8d, 1 }, { 0x8e, 3 }, { 0x89, 1 }, { 0x8a, 0 }, { 0x403, 0 },
    { 0x505, 0 }, { 0x506, 0xFFFFFFFF }, { 0x507, 0 }, { 0x508, 0 }, { 0x700, 1 }, { 0x702, 1 }, { 0x703, 0 },
    { 0x704, 0 }, { 0x705, 1 }, { 0x706, 30 }, { 0x707, 10 },
};
typedef struct { u16 id; const char *v; } ZnaDefS;
static const ZnaDefS zna_defs[] = {         /* DefStrValues, configdata.c:238-282 */
    { 0x1e, "" }, { 0x1f, "" }, { 0x20, "" }, { 0x21, "" }, { 0x22, "" }, { 0x23, "" }, { 0x80, "" }, { 0x88, "" },
    { 0x84, "2:m2" }, { 0x85, "m5" }, { 0x86, "2:m1" }, { 0x87, "m5" }, { 0x400, "m7" }, { 0x401, "m6" },
    { 0x402, "m0" }, { 0x8f, "m0" }, { 0x5f, "-upstroke return" }, { 0x60, "-repeat space" }, { 0x61, "-repeat up" },
    { 0x62, "-repeat down" }, { 0x63, "-repeat shift up" }, { 0x64, "-repeat shift down" }, { 0x65, "control up" },
    { 0x66, "control down" }, { 0x67, "-repeat left" }, { 0x68, "-repeat right" }, { 0x69, "-repeat control left" },
    { 0x6a, "-repeat control right" }, { 0x6b, "shift left" }, { 0x6c, "shift right" }, { 0x6d, "-repeat tab" },
    { 0x6e, "-repeat shift tab" }, { 0x6f, "control tab" }, { 0x70, "esc" }, { 0x71, "-repeat alt tab" },
    { 0x72, "-repeat alt shift tab" }, { 0x73, "help" }, { 0x74, "control p" }, { 0x8b, "control" }, { 0x8c, "" },
    { 0x24, "" }, { 0x701, "" },
};
static const ZnaDefS zna_defi[] = {         /* DefImspecValues, configdata.c:62-107 */
    { 0x37, "0:128" }, { 0x38, "0:137" }, { 0x39, "0:128" }, { 0x3a, "0:128" }, { 0x3b, "0:128" }, { 0x3c, "0:128" },
    { 0x3d, "0:128" }, { 0x3e, "0:131" }, { 0x3f, "0:131" }, { 0x40, "0:135" }, { 0x41, "0:138" }, { 0x42, "1:0" },
    { 0x43, "1:1" }, { 0x44, "1:2" }, { 0x45, "1:3" }, { 0x46, "1:4" }, { 0x47, "1:5" }, { 0x48, "1:6" },
    { 0x49, "1:7" }, { 0x4a, "1:8" }, { 0x4b, "1:9" }, { 0x4c, "0:129" }, { 0x4d, "1:10" }, { 0x4e, "1:11" },
    { 0x4f, "1:12" }, { 0x50, "1:13" }, { 0x51, "1:14" }, { 0x54, "0:128" }, { 0x52, "1:15" }, { 0x53, "1:16" },
    { 0x55, "1:17" }, { 0x56, "1:18" }, { 0x57, "1:19" }, { 0x58, "1:20" }, { 0x59, "1:21" }, { 0x5a, "0:128" },
    { 0x5b, "0:128" }, { 0x5c, "0:128" }, { 0x5d, "1:22" }, { 0x5e, "1:23" }, { 0x95, "0:128" }, { 0x96, "0:128" },
};
static const ZnaDefS zna_deff[] = {         /* DefFramespecValues, configdata.c:134-152 (MUICFG_Invalid left out) */
    { 0x2b, "202211" }, { 0x2c, "202211" }, { 0x2d, "212211" }, { 0x2e, "302211" }, { 0x2f, "212211" },
    { 0x30, "202211" }, { 0x31, "202211" }, { 0x32, "210000" }, { 0x33, "314444" }, { 0x34, "112211" },
    { 0x35, "212211" }, { 0x36, "400000" }, { 0x90, "202211" }, { 0x18, "300000" },
};

static const char *zna_def_in(const ZnaDefS *t, int n, u32 id)
{
    int i;
    for (i = 0; i < n; i++) if (t[i].id == id) return t[i].v;
    return NULL;
}
#define ZNA_DS(id) zna_def_in(zna_defs, SIZEOF(zna_defs), id)
#define ZNA_DI(id) zna_def_in(zna_defi, SIZEOF(zna_defi), id)
#define ZNA_DF(id) zna_def_in(zna_deff, SIZEOF(zna_deff), id)

/* MUIM_Configdata_GetULong (configdata.c:940-961): the record, else the default, else 0; a record shorter than 4
 * bytes is read as if padded with zeros (bug 4: the editor reads past it) */
u32 zna_get_ulong(const ZnaDs *s, u32 id)
{
    const ZnaRec *r = zna_ds_find(s, id);
    u8 b[4] = { 0, 0, 0, 0 };
    size_t i;
    if (r) { memcpy(b, r->d, r->len < 4 ? r->len : 4); return zna_be32(b); }
    for (i = 0; i < SIZEOF(zna_defu); i++) if (zna_defu[i].id == id) return zna_defu[i].v;
    return 0;
}

/* MUIM_Configdata_GetString (configdata.c:759-790) into buf: the record (up to its NUL or its end, bug 4), else
 * the string, image and frame defaults, else "" (the gadgets show NULL as empty) */
void zna_get_string(const ZnaDs *s, u32 id, char *buf, int len)
{
    const ZnaRec *r = zna_ds_find(s, id);
    const char *d;
    if (r) {
        u32 n = 0;
        while (n < r->len && r->d[n]) n++;
        if (n >= (u32)len) n = len - 1;
        memcpy(buf, r->d, n);
        buf[n] = 0;
        return;
    }
    d = ZNA_DS(id);
    if (!d) d = ZNA_DI(id);
    if (!d) d = ZNA_DF(id);
    snprintf(buf, len, "%s", d ? d : "");
}

enum { ZM_UL, ZM_STR, ZM_FONT, ZM_IMG, ZM_FRM, ZM_PEN };

static void zna_add_str(ZnaDs *s, u32 id, const char *v) { zna_ds_add(s, id, (const u8 *)v, (u32)strlen(v) + 1); }

/* the Configdata Set methods (configdata.c:797-991) */
void zna_set(ZnaDs *s, int method, u32 id, u32 uv, const char *sv)
{
    const char *d;
    u8 b[4];
    size_t i;
    switch (method) {
    case ZM_UL:                               /* SetULong: the default removes it, else 4 bytes */
        for (i = 0; i < SIZEOF(zna_defu); i++)
            if (zna_defu[i].id == id && zna_defu[i].v == uv) { zna_ds_remove(s, id); return; }
        zna_put32(b, uv);
        zna_ds_add(s, id, b, 4);
        return;
    case ZM_STR:                              /* SetString: the default removes it, else the text, even "" */
        if ((d = ZNA_DS(id)) && !strcmp(d, sv)) { zna_ds_remove(s, id); return; }
        zna_add_str(s, id, sv);
        return;
    case ZM_FONT:                             /* SetFont: "" removes it */
        if (!*sv) { zna_ds_remove(s, id); return; }
        zna_add_str(s, id, sv);
        return;
    case ZM_IMG:                              /* SetImspec: "" or "6..." changes nothing, a default removes it */
        if (!*sv || *sv == '6') return;
        if (((d = ZNA_DI(id)) && !strcmp(d, sv)) || ((d = ZNA_DS(id)) && !strcmp(d, sv))) {
            zna_ds_remove(s, id); return;
        }
        zna_add_str(s, id, sv);
        return;
    case ZM_FRM:                              /* SetFramespec: "" changes nothing, the default removes it */
        if (!*sv) return;
        if ((d = ZNA_DF(id)) && !strcmp(d, sv)) { zna_ds_remove(s, id); return; }
        zna_add_str(s, id, sv);
        return;
    case ZM_PEN:                              /* SetPenspec: "" changes nothing, the default removes it */
        if (!*sv) return;
        if ((d = ZNA_DS(id)) && !strcmp(d, sv)) { zna_ds_remove(s, id); return; }
        zna_add_str(s, id, sv);
        return;
    }
}

/* ---- the gadgets of the twelve pages ------------------------------------------------------------- */

enum { ZT_PAGE, ZT_GROUP, ZT_CHECK, ZT_CYCLE, ZT_SLIDER, ZT_STRING, ZT_FONT, ZT_FFONT, ZT_IMG, ZT_FRM, ZT_PEN,
       ZT_FILE, ZT_BUTTONS, ZT_RADIO3, ZT_SHOWCYCLE, ZT_PSI };

typedef struct {
    u8 type;
    u16 cfg;
    short msg;                    /* catalog number of the label (-1: en is literal) */
    const char *en;
    short min, max;               /* slider; cycle: index into zna_cyc */
} ZnaItem;

#ifndef AP_NO_GUI
typedef struct { const LONG *ids; const char *const *en; } ZnaCyc;
static const LONG zc0[] = { 155, 156, 157, 0 }, zc1[] = { 158, 159, 0 }, zc2[] = { 160, 161, 0 },
                  zc3[] = { 30, 31, 0 }, zc4[] = { 32, 33, 34, 35, 0 }, zc5[] = { 17, 18, 0 },
                  zc6[] = { 32, 105, 106, 0 }, zc7[] = { 46, 47, 0 }, zc8[] = { 48, 49, 0 },
                  zc9[] = { 65, 66, 67, 68, 0 }, zc10[] = { 69, 70, 0 };
static const char *const ze0[] = { "forget on exit", "remember on exit", "save on exit", NULL },
                         *const ze1[] = { "smart", "simple", NULL }, *const ze2[] = { "without clear", "with clear", NULL },
                         *const ze3[] = { "above", "centered", NULL }, *const ze4[] = { "standard", "hilite", "3d", "outline", NULL },
                         *const ze5[] = { "below", "on active", NULL }, *const ze6[] = { "standard", "newlook", "custom", NULL },
                         *const ze7[] = { "shifted", "always", NULL }, *const ze8[] = { "linear", "mixed", NULL },
                         *const ze9[] = { "always solid", "ghosted on box", "ghosted outside box", "always ghosted", NULL },
                         *const ze10[] = { "show frames", "show objects", NULL };
static const ZnaCyc zna_cyc[] = { { zc0, ze0 }, { zc1, ze1 }, { zc2, ze2 }, { zc3, ze3 }, { zc4, ze4 }, { zc5, ze5 },
                                  { zc6, ze6 }, { zc7, ze7 }, { zc8, ze8 }, { zc9, ze9 }, { zc10, ze10 } };
#endif

#define P(m, e)      { ZT_PAGE, 0, m, e, 0, 0 }
#define G(m, e)      { ZT_GROUP, 0, m, e, 0, 0 }
#define I(t, c, m, e) { t, c, m, e, 0, 0 }
#define S(c, m, e, a, b) { ZT_SLIDER, c, m, e, a, b }
#define C(c, m, e, k) { ZT_CYCLE, c, m, e, k, 0 }
static const ZnaItem zna_items[] = {
    P(191, "System"),                       /* systemp.c:225-307 */
    G(205, "Public Screen"), I(ZT_STRING, 0x24, 206, "Name:"), I(ZT_PSI, 0, 207, "Call Inspector"),
    I(ZT_CHECK, 0x700, 208, "Pop to front:"),
    G(209, "Iconification"), I(ZT_STRING, 0x701, 210, "Hotkey:"), I(ZT_CHECK, 0x702, 212, "Icon"),
    I(ZT_CHECK, 0x703, 213, "Menu"), I(ZT_CHECK, 0x704, 214, "On Startup:"),
    G(215, "Interfaces"), I(ZT_CHECK, 0x705, 216, "ARexx:"),
    G(217, "Bubble Help"), S(0x706, 218, "First Bubble:", 0, 50), S(0x707, 219, "Next Bubble:", 0, 50),
    P(192, "Windows"),                      /* windowp.c:63-168 */
    G(50, "Control"), C(0x7a, 162, "Positions:", 0), { ZT_SHOWCYCLE, 0x404, 52, "Refresh:", 1, 0 },
    C(0x1d, 163, "Redraw:", 2), I(ZT_BUTTONS, 0x50a, 172, "Buttons"),
    G(54, "Fonts"), I(ZT_FONT, 0x1e, 55, "Normal:"), I(ZT_FONT, 0x20, 164, "Tiny:"), I(ZT_FONT, 0x23, 165, "Big:"),
    G(28, "Background"), I(ZT_IMG, 0x37, 166, "Window"), I(ZT_IMG, 0x38, 167, "Requester"),
    G(16, "Spacing"), S(0x01, 168, "L", 0, 9), S(0x03, 169, "T", 0, 9), S(0x02, 170, "R", 0, 9),
    S(0x04, 171, "B", 0, 9),
    P(193, "Groups"),                       /* groupsp.c:48-151 */
    G(36, "Title"), C(0x0f, 22, "Position:", 3), C(0x10, 37, "Color:", 4), I(ZT_FONT, 0x22, 5, "Font:"),
    G(16, "Spacing"), S(0x07, 38, "Horizontal:", 0, 9), S(0x08, 39, "Vertical:", 0, 9),
    G(40, "Register"), I(ZT_CHECK, 0x403, 41, "Default size truncate titles"),
    G(26, "Frame"), I(ZT_FRM, 0x33, 42, "Normal"), I(ZT_FRM, 0x35, 43, "Virtual"),
    G(28, "Background"), I(ZT_IMG, 0x5a, 44, "Framed"), I(ZT_IMG, 0x95, 45, "Page"), I(ZT_IMG, 0x54, 40, "Register"),
    P(194, "Buttons"),                      /* buttonsp.c:40-155 */
    G(0, "General"), I(ZT_IMG, 0x39, 1, "Background:"), I(ZT_IMG, 0x3e, 2, "Background in\npressed state:"),
    G(3, "Text Buttons"), I(ZT_FRM, 0x2b, 4, "Frame:"), I(ZT_FONT, 0x80, 5, "Font:"),
    G(6, "Image Buttons"), I(ZT_FRM, 0x2c, 4, "Frame:"),
    G(8, "Checkmarks"), I(ZT_IMG, 0x46, 9, "Look:"),
    G(11, "Radio Buttons"), I(ZT_IMG, 0x47, 13, "Look"), S(0x05, 14, "H", 0, 9), S(0x06, 15, "V", 0, 9),
    P(195, "Cycles"),                       /* cyclesp.c:59-145 */
    G(19, "Cycle Gadget Design"), I(ZT_IMG, 0x48, 20, "Cycle"),
    G(21, "Popup Menu Control"), C(0x12, 22, "Position:", 5), S(0x11, 23, "Level:", 2, 20),
    S(0x1a, 24, "Speed:", 0, 50),
    G(25, "Popup Menu Design"), I(ZT_FRM, 0x34, 26, "Frame"), I(ZT_IMG, 0x3d, 28, "Background"),
    I(ZT_CHECK, 0x19, 29, "Recessed Entries:"),
    P(196, "Sliders"),                      /* slidersp.c:78-150 */
    G(121, "Container Design"), I(ZT_IMG, 0x5b, 28, "Background"), I(ZT_FRM, 0x36, 26, "Frame"),
    G(122, "Knob Design"), I(ZT_IMG, 0x5c, 28, "Background"), I(ZT_FRM, 0x90, 26, "Frame"),
    I(ZT_FONT, 0x88, 5, "Font:"),
    P(197, "Scrollbars"),                   /* scrollbarsp.c:86-205 */
    G(107, "Arrows"), I(ZT_IMG, 0x42, 108, "up"), I(ZT_IMG, 0x43, 111, "down"), I(ZT_IMG, 0x44, 112, "left"),
    I(ZT_IMG, 0x45, 115, "right"),
    G(116, "Bar"), C(0x83, 117, "Gadget Type:", 6), I(ZT_IMG, 0x4c, 119, "Knob"), I(ZT_IMG, 0x3c, 28, "Background"),
    G(26, "Frame"), I(ZT_FRM, 0x31, 26, "Frame"),
    G(120, "Arrangement"), I(ZT_RADIO3, 0x09, 120, "Arrangement"),
    P(198, "Listviews"),                    /* listviewsp.c:60-160 */
    G(50, "Control"), C(0x0d, 51, "Multi:", 7), C(0x0a, 52, "Refresh:", 8), I(ZT_CHECK, 0x1b, 53, "Smooth:"),
    S(0x0c, 53, "Smooth:", 0, 9),
    G(54, "Fonts"), I(ZT_FONT, 0x1f, 55, "Normal:"), I(ZT_FFONT, 0x21, 56, "Fixed:"), S(0x0b, 57, "Leading", 0, 9),
    G(58, "Design"), I(ZT_FRM, 0x30, 59, "Input \nLists:"), I(ZT_IMG, 0x3a, 59, "Input \nLists:"),
    I(ZT_FRM, 0x2f, 60, "Readonly \nLists:"), I(ZT_IMG, 0x96, 60, "Readonly \nLists:"),
    G(61, "Cursor"), I(ZT_IMG, 0x3f, 62, "Active:"), I(ZT_IMG, 0x41, 63, "Active &\nSelected:"),
    I(ZT_IMG, 0x40, 64, "Selected:"),
    P(199, "Strings"),                      /* stringsp.c:60-165 */
    G(143, "String Frame"), I(ZT_FRM, 0x2e, 26, "Frame"),
    G(144, "Special Popup Buttons"), I(ZT_IMG, 0x49, 146, "Default"), I(ZT_IMG, 0x4a, 147, "File"),
    I(ZT_IMG, 0x4b, 128, "Drawer"),
    G(150, "Inactive String Colors"), I(ZT_IMG, 0x84, 28, "Background"), I(ZT_PEN, 0x85, 151, "Text"),
    G(152, "Active String Colors"), I(ZT_IMG, 0x86, 28, "Background"), I(ZT_PEN, 0x87, 151, "Text"),
    G(61, "Cursor"), I(ZT_PEN, 0x400, 61, "Cursor"),
    G(153, "Marked String Colors"), I(ZT_PEN, 0x401, 28, "Background"), I(ZT_PEN, 0x402, 151, "Text"),
    P(200, "Navigation"),                   /* navigationp.c:76-224 */
    G(93, "Drag & Drop"), I(ZT_CHECK, 0x89, 94, "Left Button:"), I(ZT_STRING, 0x8b, 94, "Left Button:"),
    I(ZT_CHECK, 0x8a, 95, "Middle Button:"), I(ZT_STRING, 0x8c, 95, "Middle Button:"),
    I(ZT_CHECK, 0x8d, 96, "Autostart:"), S(0x8e, 96, "Autostart:", 1, 20), I(ZT_FRM, 0x18, 4, "Frame:"),
    C(0x94, 9, "Look:", 9),
    G(98, "Balancing Groups"), C(0x7b, 9, "Look:", 10),
    G(103, "Keyboard Control"), I(ZT_PEN, 0x8f, 104, "Color of active object:"),
    I(ZT_STRING, 0x5f, 71, "Press:"), I(ZT_STRING, 0x60, 72, "Toggle:"), I(ZT_STRING, 0x61, 73, "Up:"),
    I(ZT_STRING, 0x62, 74, "Down:"), I(ZT_STRING, 0x63, 75, "Page up:"), I(ZT_STRING, 0x64, 76, "Page down:"),
    I(ZT_STRING, 0x65, 77, "Top:"), I(ZT_STRING, 0x66, 78, "Bottom:"), I(ZT_STRING, 0x67, 79, "Left:"),
    I(ZT_STRING, 0x68, 80, "Right:"), I(ZT_STRING, 0x69, 81, "Word left:"), I(ZT_STRING, 0x6a, 82, "Word right:"),
    I(ZT_STRING, 0x6b, 83, "Line start:"), I(ZT_STRING, 0x6c, 84, "Line end:"),
    I(ZT_STRING, 0x6d, 85, "Next gadget:"), I(ZT_STRING, 0x6e, 86, "Prev. gadget:"),
    I(ZT_STRING, 0x6f, 87, "Gadget off:"), I(ZT_STRING, 0x70, 88, "Close window:"),
    I(ZT_STRING, 0x71, 89, "Next window:"), I(ZT_STRING, 0x72, 90, "Prev. window:"), I(ZT_STRING, 0x73, 91, "Help:"),
    I(ZT_STRING, 0x74, 92, "Popup:"),
    P(201, "Special"),                      /* specialp.c:72-155 */
    G(124, "Text fields"), I(ZT_FRM, 0x2d, 26, "Frame"), I(ZT_IMG, 0x3b, 28, "Background"),
    G(126, "Progress Indicator"), I(ZT_FRM, 0x32, 4, "Frame:"),
    G(127, "Device Images"), I(ZT_IMG, 0x4d, 128, "Drawer"), I(ZT_IMG, 0x4e, 129, "Harddisk"),
    I(ZT_IMG, 0x4f, 130, "Disk"), I(ZT_IMG, 0x50, 131, "RAM"), I(ZT_IMG, 0x51, 132, "Volume"),
    I(ZT_IMG, 0x52, 133, "Network"), I(ZT_IMG, 0x53, 134, "Assign"),
    G(135, "Tape Images"), I(ZT_IMG, 0x55, 136, "Tape play"), I(ZT_IMG, 0x56, 137, "Tape playback"),
    I(ZT_IMG, 0x57, 138, "Tape pause"), I(ZT_IMG, 0x58, 139, "Tape stop"), I(ZT_IMG, 0x59, 140, "Tape record"),
    I(ZT_IMG, 0x5d, 141, "Tape up"), I(ZT_IMG, 0x5e, 142, "Tape down"),
    P(202, "Frames"),                       /* framesp.c:33-93 */
    G(204, "Customframes"), I(ZT_FILE, 0x600, -1, "#1"), I(ZT_FILE, 0x601, -1, "#2"), I(ZT_FILE, 0x602, -1, "#3"),
    I(ZT_FILE, 0x603, -1, "#4"), I(ZT_FILE, 0x604, -1, "#5"), I(ZT_FILE, 0x605, -1, "#6"),
    I(ZT_FILE, 0x606, -1, "#7"), I(ZT_FILE, 0x607, -1, "#8"), I(ZT_FILE, 0x608, -1, "#9"),
    I(ZT_FILE, 0x609, -1, "#10"), I(ZT_FILE, 0x60a, -1, "#11"), I(ZT_FILE, 0x60b, -1, "#12"),
    I(ZT_FILE, 0x60c, -1, "#13"), I(ZT_FILE, 0x60d, -1, "#14"), I(ZT_FILE, 0x60e, -1, "#15"),
    I(ZT_FILE, 0x60f, -1, "#16"),
};
#undef P
#undef G
#undef I
#undef S
#undef C
#define ZNA_N ((int)SIZEOF(zna_items))

/* the order of the GadgetsToConfig of each page, pages in the order of zune.c:124-140 */
typedef struct { u16 cfg; u8 m; } ZnaSave;
#define U(c) { c, ZM_UL }
#define T(c) { c, ZM_STR }
#define F(c) { c, ZM_FONT }
#define M(c) { c, ZM_IMG }
#define R(c) { c, ZM_FRM }
#define N(c) { c, ZM_PEN }
static const ZnaSave zna_save[] = {
    T(0x24), U(0x700), T(0x701), U(0x702), U(0x703), U(0x704), U(0x705), U(0x706), U(0x707),   /* systemp.c:350-366 */
    F(0x1e), F(0x20), F(0x23), M(0x37), M(0x38), U(0x01), U(0x02), U(0x03), U(0x04), U(0x1d), U(0x7a),
    U(0x50a),                                                                                  /* windowp.c:224-275 */
    F(0x22), M(0x5a), M(0x54), M(0x95), R(0x33), R(0x35), U(0x07), U(0x08), U(0x403), U(0x0f), U(0x10), /* groupsp.c */
    F(0x80), M(0x39), M(0x3e), R(0x2b), R(0x2c), M(0x47), M(0x46), U(0x05), U(0x06),           /* buttonsp.c:204-247 */
    R(0x34), M(0x3d), M(0x48), U(0x11), U(0x1a), U(0x19), U(0x12),                             /* cyclesp.c:195-225 */
    F(0x88), M(0x5b), M(0x5c), R(0x36), R(0x90),                                               /* slidersp.c:191-218 */
    R(0x31), U(0x83), U(0x09), M(0x3c), M(0x4c), M(0x42), M(0x43), M(0x44), M(0x45),           /* scrollbarsp.c:262-309 */
    F(0x1f), F(0x21), R(0x30), R(0x2f), M(0x3a), M(0x96), M(0x3f), M(0x40), M(0x41), U(0x0c), U(0x0b), U(0x1b),
    U(0x0d), U(0x0a),                                                                          /* listviewsp.c:229-291 */
    R(0x2e), M(0x49), M(0x4a), M(0x4b), N(0x84), N(0x85), N(0x86), N(0x87), N(0x400), N(0x402),
    N(0x401),                                                                                  /* stringsp.c:223-273 */
    U(0x89), T(0x8b), U(0x8a), T(0x8c), U(0x8d), U(0x8e), R(0x18), U(0x94), U(0x7b), N(0x8f),
    T(0x5f), T(0x60), T(0x61), T(0x62), T(0x63), T(0x64), T(0x65), T(0x66), T(0x67), T(0x68), T(0x69), T(0x6a),
    T(0x6b), T(0x6c), T(0x6d), T(0x6e), T(0x6f), T(0x70), T(0x71), T(0x72), T(0x73), T(0x74), /* navigationp.c:259-285 */
    R(0x2d), R(0x32), M(0x3b), M(0x4d), M(0x4e), M(0x4f), M(0x50), M(0x51), M(0x52), M(0x53), M(0x55), M(0x56),
    M(0x57), M(0x58), M(0x59), M(0x5d), M(0x5e),                                               /* specialp.c:192-219 */
    T(0x600), T(0x601), T(0x602), T(0x603), T(0x604), T(0x605), T(0x606), T(0x607), T(0x608), T(0x609), T(0x60a),
    T(0x60b), T(0x60c), T(0x60d), T(0x60e), T(0x60f),                                          /* framesp.c:122-145 */
};
#undef U
#undef T
#undef F
#undef M
#undef R
#undef N

/* the values the gadgets hold: per item, a number or a text */
typedef struct { u32 u[ZNA_N]; char *s[ZNA_N]; } ZnaVals;

static int zna_is_num(int t) { return t == ZT_CHECK || t == ZT_CYCLE || t == ZT_SLIDER || t == ZT_BUTTONS
                                      || t == ZT_RADIO3 || t == ZT_SHOWCYCLE; }

int zna_item(u32 cfg)
{
    int i;
    for (i = 0; i < ZNA_N; i++)
        if (zna_items[i].cfg == cfg && zna_items[i].type > ZT_GROUP && zna_items[i].type != ZT_PSI) return i;
    return -1;
}

void zna_vals_free(ZnaVals *v)
{
    int i;
    for (i = 0; i < ZNA_N; i++) { free(v->s[i]); v->s[i] = NULL; }
}

/* the pages' ConfigToGadgets (zune.c:578-603): every gadget from the file or its default; a text gadget keeps
 * at most 79 characters; the Refresh cycle is never set (0, windowp.c:171-221); an arrangement out of 0..2 is 0
 * (scrollbarsp.c:251-253) */
void zna_vals_from(ZnaVals *v, const ZnaDs *s)
{
    int i;
    char t[1024];
    for (i = 0; i < ZNA_N; i++) {
        const ZnaItem *it = &zna_items[i];
        free(v->s[i]); v->s[i] = NULL; v->u[i] = 0;
        if (it->type <= ZT_GROUP || it->type == ZT_PSI) continue;
        if (zna_is_num(it->type)) {
            v->u[i] = it->type == ZT_SHOWCYCLE ? 0 : zna_get_ulong(s, it->cfg);
            if (it->type == ZT_CHECK && v->u[i]) v->u[i] = 1;          /* a checkmark gives back 0 or 1 */
            if (it->type == ZT_RADIO3 && v->u[i] > 2) v->u[i] = 0;
            if (it->type == ZT_SLIDER) {
                if ((s32)v->u[i] < it->min) v->u[i] = it->min;
                if ((s32)v->u[i] > it->max) v->u[i] = it->max;
            }
        } else {
            zna_get_string(s, it->cfg, t, sizeof t);
            if (it->type == ZT_STRING || it->type == ZT_FONT || it->type == ZT_FFONT || it->type == ZT_FILE)
                t[ZNA_STRMAX] = 0;
            v->s[i] = strdup(t);
        }
    }
}

/* every page's GadgetsToConfig into s, in the editor's order (zune.c:684-691) */
void zna_apply(ZnaDs *s, const ZnaVals *v)
{
    size_t k;
    for (k = 0; k < SIZEOF(zna_save); k++) {
        int i = zna_item(zna_save[k].cfg);
        if (i < 0) continue;
        zna_set(s, zna_save[k].m, zna_save[k].cfg, v->u[i], v->s[i] ? v->s[i] : "");
    }
}

/* Configdata OM_NEW for the global file (configdata.c:324-345): ENV:, else ENVARC:; app NULL: the application
 * file first (Save As uses "dummyfile", zune.c:719-721) */
void zna_base(ZnaDs *s, const char *appbase)
{
    char p[300];
    u8 *b = NULL;
    u32 n = 0;
    int ok = 0;
    s->r = NULL; s->n = s->cap = 0;
    if (appbase) {
        snprintf(p, sizeof p, "ENV:zune/%s.prefs", appbase);
        if (io_load(p, &b, &n)) { ok = zna_parse(s, b, n); free(b); b = NULL; }
        if (!ok) {
            snprintf(p, sizeof p, "ENVARC:zune/%s.prefs", appbase);
            if (io_load(p, &b, &n)) { ok = zna_parse(s, b, n); free(b); b = NULL; }
        }
    }
    if (!ok) {
        if (io_load(ZNA_ENV, &b, &n)) { ok = zna_parse(s, b, n); free(b); b = NULL; }
        if (!ok && io_load(ZNA_ENVARC, &b, &n)) { zna_parse(s, b, n); free(b); }
    }
}

/* MUIM_Configdata_Save's file: the drawer is made when the file cannot be opened (configdata.c:1023-1043) */
int zna_write(const ZnaDs *s, const char *path)
{
    u32 n = 0;
    u8 *b = zna_build(s, &n);
    int ok = 0;
    if (!b) return 0;
#ifndef AP_NO_GUI
    {
        BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
        if (!fh) {
            char d[300], *e;
            snprintf(d, sizeof d, "%s", path);
            e = (char *)PathPart((STRPTR)d);
            if (e != d) {
                BPTR l;
                *e = 0;
                if ((l = CreateDir((STRPTR)d))) { UnLock(l); fh = Open((STRPTR)path, MODE_NEWFILE); }
            }
        }
        if (fh) { ok = Write(fh, b, n) == (LONG)n; Close(fh); }
    }
#else
    ok = io_save(path, b, n);
#endif
    free(b);
    return ok;
}

/* Save (archive: ENVARC:, then ENV:) and Use (ENV:) of the values v, zune.c:669-704 */
int zna_save_vals(const ZnaVals *v, int archive)
{
    ZnaDs s;
    int ok = 1;
    zna_base(&s, NULL);
    zna_apply(&s, v);
    if (archive) ok = zna_write(&s, ZNA_ENVARC);
    ok = zna_write(&s, ZNA_ENV) && ok;
    zna_ds_free(&s);
    return ok;
}

#ifdef AP_NO_GUI
/* host tests (tests/test_core.c), on bytes: a file read (*ok = Load's result) then written; one Set on top; the
 * file of the defaults (no file: every gadget at its default, Use); Use from ENV: as the editor does it */
u8 *zna_test_rw(const u8 *in, u32 len, int *ok, u32 *outlen)
{
    ZnaDs s = { NULL, 0, 0 };
    u8 *b;
    *ok = zna_parse(&s, in, len);
    b = zna_build(&s, outlen);
    zna_ds_free(&s);
    return b;
}
u8 *zna_test_set(const u8 *in, u32 len, int method, u32 id, u32 uv, const char *sv, u32 *outlen)
{
    ZnaDs s = { NULL, 0, 0 };
    u8 *b;
    zna_parse(&s, in, len);
    zna_set(&s, method, id, uv, sv);
    b = zna_build(&s, outlen);
    zna_ds_free(&s);
    return b;
}
u8 *zna_test_defaults(u32 *outlen)
{
    ZnaDs s = { NULL, 0, 0 };
    ZnaVals v;
    u8 *b;
    memset(&v, 0, sizeof v);
    zna_vals_from(&v, &s);
    zna_apply(&s, &v);
    b = zna_build(&s, outlen);
    zna_vals_free(&v);
    zna_ds_free(&s);
    return b;
}
int zna_test_use(int archive)
{
    ZnaDs s;
    ZnaVals v;
    int ok;
    memset(&v, 0, sizeof v);
    zna_base(&s, NULL);
    zna_vals_from(&v, &s);
    zna_ds_free(&s);
    ok = zna_save_vals(&v, archive);
    zna_vals_free(&v);
    return ok;
}
/* a gadget's value as the page shows it after reading the file in (bytes) */
u32 zna_test_value(const u8 *in, u32 len, u32 cfg)
{
    ZnaDs s = { NULL, 0, 0 };
    ZnaVals v;
    u32 r;
    int i = zna_item(cfg);
    memset(&v, 0, sizeof v);
    zna_parse(&s, in, len);
    zna_vals_from(&v, &s);
    r = i < 0 ? 0xFFFFFFFF : v.u[i];
    zna_vals_free(&v);
    zna_ds_free(&s);
    return r;
}
int zna_test_range(u32 cfg, int *min, int *max)
{
    int i = zna_item(cfg);
    if (i < 0 || zna_items[i].type != ZT_SLIDER) return 0;
    *min = zna_items[i].min; *max = zna_items[i].max;
    return 1;
}
#else
/* ---- the page (zune.c:376-573 and the twelve page classes) ----------------------------------------- */

static ZnaVals vals, startv;
static ZnaDs last;                          /* LastSavedConfigdata, zune.c:590 */
static int tested;
static Object *gad[ZNA_N], *aux[ZNA_N][4], *plist, *pgroup;
static int quiet;

static LONG getv(Object *o, ULONG a) { LONG v = 0; get(o, a, &v); return v; }

static void ghost_dep(void)
{
    int i = zna_item(0x707), j = zna_item(0x706), k = zna_item(0x83);
    /* the second bubble delay ghosted when the first is off (systemp.c:317-320); the bar's knob and background
     * only for the custom type (scrollbarsp.c:179-187); bug 6: here from the start, not only after a change */
    set(gad[i], MUIA_Disabled, vals.u[j] == 0);
    set(gad[zna_item(0x4c)], MUIA_Disabled, vals.u[k] != 2);
    set(gad[zna_item(0x3c)], MUIA_Disabled, vals.u[k] != 2);
}

static void show(void)
{
    int i, b;
    quiet = 1;
    for (i = 0; i < ZNA_N; i++) {
        const ZnaItem *it = &zna_items[i];
        if (!gad[i]) continue;
        switch (it->type) {
        case ZT_CHECK: nnset(gad[i], MUIA_Selected, vals.u[i] != 0); break;
        case ZT_CYCLE: case ZT_SHOWCYCLE: nnset(gad[i], MUIA_Cycle_Active, vals.u[i]); break;
        case ZT_SLIDER: nnset(gad[i], MUIA_Numeric_Value, vals.u[i]); break;
        case ZT_BUTTONS:                       /* M, S, P, I (windowp.c:213-218) */
            for (b = 0; b < 4; b++) nnset(aux[i][b], MUIA_Selected, (vals.u[i] & (b == 0 ? 1 : b == 1 ? 2 : b == 2 ? 8 : 4)) != 0);
            break;
        case ZT_RADIO3:
            for (b = 0; b < 3; b++) nnset(aux[i][b], MUIA_Selected, vals.u[i] == (u32)b);
            break;
        default:
            nnset(gad[i], MUIA_String_Contents, (ULONG)(vals.s[i] ? vals.s[i] : ""));
            break;
        }
    }
    quiet = 0;
    ghost_dep();
}

HOOK(item_func)
{
    int i = (int)args[0] & 0xffff, b = (int)args[0] >> 16;
    const ZnaItem *it = &zna_items[i];
    (void)h;
    if (quiet) return 0;
    switch (it->type) {
    case ZT_CHECK: vals.u[i] = getv(o, MUIA_Selected) ? 1 : 0; break;
    case ZT_CYCLE: vals.u[i] = (u32)getv(o, MUIA_Cycle_Active); break;
    case ZT_SLIDER: vals.u[i] = (u32)getv(o, MUIA_Numeric_Value); break;
    case ZT_BUTTONS: {
        u32 bit = b == 0 ? 1 : b == 1 ? 2 : b == 2 ? 8 : 4;
        if (getv(o, MUIA_Selected)) vals.u[i] |= bit; else vals.u[i] &= ~bit;
        break;
    }
    case ZT_RADIO3: {                          /* one of three (scrollbarsp.c:189-201) */
        int k;
        if (!getv(o, MUIA_Selected)) break;
        vals.u[i] = (u32)b;
        quiet = 1;
        for (k = 0; k < 3; k++) if (k != b) nnset(aux[i][k], MUIA_Selected, FALSE);
        quiet = 0;
        break;
    }
    default: {
        char *s = NULL;
        get(o, MUIA_String_Contents, &s);
        free(vals.s[i]);
        vals.s[i] = strdup(s ? s : "");
        break;
    }
    }
    ghost_dep();
    return 0;
}
HOOKDEF(item_hook, item_func);

static void watch(Object *o, ULONG attr, int arg)
{
    DoMethod(o, MUIM_Notify, attr, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&item_hook, arg);
}

static const char *lab(const ZnaItem *it) { return it->msg < 0 ? it->en : TR(it->msg, it->en); }

static Object *str_gad(int max)
{
    return StringObject, StringFrame, MUIA_String_MaxLen, max + 1, MUIA_CycleChain, 1, End;
}

/* one gadget of an item; image, frame and pen specifications are shown as their text */
static Object *make(int i)
{
    const ZnaItem *it = &zna_items[i];
    Object *o = NULL, *s;
    int b;
    switch (it->type) {
    case ZT_CHECK:
        o = MUI_MakeObject(MUIO_Checkmark, NULL);
        set(o, MUIA_CycleChain, 1);
        watch(o, MUIA_Selected, i);
        return gad[i] = o;
    case ZT_CYCLE: case ZT_SHOWCYCLE: {
        static const char *lbl[11][5];
        const ZnaCyc *c = &zna_cyc[it->min];
        int k;
        for (k = 0; c->en[k]; k++) lbl[it->min][k] = c->en[k];
        lbl[it->min][k] = NULL;
        TRL(lbl[it->min], c->ids);
        o = MUI_MakeObject(MUIO_Cycle, NULL, lbl[it->min]);
        set(o, MUIA_CycleChain, 1);
        if (it->type == ZT_SHOWCYCLE) set(o, MUIA_Disabled, TRUE);   /* windowp.c:164 */
        else watch(o, MUIA_Cycle_Active, i);
        return gad[i] = o;
    }
    case ZT_SLIDER:
        o = SliderObject, MUIA_Numeric_Min, it->min, MUIA_Numeric_Max, it->max, MUIA_CycleChain, 1,
            it->cfg == 0x8e ? MUIA_Numeric_Format : TAG_IGNORE, (ULONG)TR(97, "%ld pixel"), End;
        watch(o, MUIA_Numeric_Value, i);
        return gad[i] = o;
    case ZT_BUTTONS: {                        /* the M S P I toggles, windowp.c:53-61, 95-109 */
        static const char *const ch[4] = { "M", "S", "P", "I" };
        o = HGroup, End;
        for (b = 0; b < 4; b++) {
            aux[i][b] = TextObject, ButtonFrame, MUIA_Font, MUIV_Font_Button, MUIA_Text_Contents, (ULONG)ch[b],
                MUIA_Text_PreParse, "\33c", MUIA_InputMode, MUIV_InputMode_Toggle, MUIA_Background, MUII_ButtonBack,
                End;
            watch(aux[i][b], MUIA_Selected, i | b << 16);
            DoMethod(o, OM_ADDMEMBER, (ULONG)aux[i][b]);
        }
        gad[i] = o;
        return o;
    }
    case ZT_RADIO3:                           /* three radios over three scrollbars, scrollbarsp.c:60-80, 160-170 */
        o = ColGroup(3), End;
        for (b = 0; b < 3; b++) {
            aux[i][b] = ImageObject, MUIA_Image_FontMatch, TRUE, MUIA_InputMode, MUIV_InputMode_Immediate,
                MUIA_ShowSelState, FALSE, MUIA_Image_Spec, MUII_RadioButton, MUIA_Frame, MUIV_Frame_None, End;
            watch(aux[i][b], MUIA_Selected, i | b << 16);
            DoMethod(o, OM_ADDMEMBER, (ULONG)aux[i][b]);
        }
        for (b = 0; b < 3; b++)
            DoMethod(o, OM_ADDMEMBER, (ULONG)(ScrollbarObject, MUIA_Scrollbar_Type, b == 0 ? MUIV_Scrollbar_Type_Top
                     : b == 1 ? MUIV_Scrollbar_Type_Sym : MUIV_Scrollbar_Type_Bottom, End));
        gad[i] = o;
        return o;
    case ZT_FONT: case ZT_FFONT:              /* MakePopfont, zunestuff.c:222-231 */
        s = str_gad(ZNA_STRMAX);
        o = PopaslObject, MUIA_Popasl_Type, ASL_FontRequest, ASLFO_MaxHeight, 100,
            ASLFO_FixedWidthOnly, it->type == ZT_FFONT, MUIA_Popstring_String, s,
            MUIA_Popstring_Button, PopButton(MUII_PopUp), End;
        watch(s, MUIA_String_Contents, i);
        gad[i] = s;
        return o;
    case ZT_FILE:                             /* MakePopfile(FALSE, "#?.config"), zunestuff.c:233-243 */
        s = str_gad(ZNA_STRMAX);
        o = PopaslObject, ASLFR_InitialPattern, "#?.config", ASLFR_RejectIcons, TRUE, MUIA_Popstring_String, s,
            MUIA_Popstring_Button, PopButton(MUII_PopFile), End;
        watch(s, MUIA_String_Contents, i);
        gad[i] = s;
        return o;
    case ZT_PSI:                              /* Call Inspector: sys:prefs/psi (systemp.c:206-223) */
        return run_button(lab(it), "SYS:Prefs/PSI");
    default:                                  /* text, or an image, frame or pen specification */
        o = str_gad(it->type == ZT_STRING ? ZNA_STRMAX : 255);
        watch(o, MUIA_String_Contents, i);
        return gad[i] = o;
    }
}

HOOK(page_func)
{
    (void)h; (void)args;
    set(pgroup, MUIA_Group_ActivePage, getv(o, MUIA_List_Active));
    return 0;
}
HOOKDEF(page_hook, page_func);

/* the Test button (zune.c:606-614): ENV: written now; Cancel then writes the file read at start-up back */
HOOK(test_func)
{
    (void)h; (void)o; (void)args;
    if (zna_save_vals(&vals, 0)) tested = 1;
    return 0;
}
HOOKDEF(test_hook, test_func);

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    ZnaDs s;
    u8 *b = NULL;
    u32 n = 0;
    (void)p;
    if ((int)(LONG)h->h_Data == 0) {         /* Open... (zune.c:629-664): the global file, the file on top, Test */
        zna_base(&s, "global");
        if (io_load(path, &b, &n)) { zna_parse(&s, b, n); free(b); }
        zna_vals_from(&vals, &s);
        zna_ds_free(&s);
        show();
        if (zna_save_vals(&vals, 0)) tested = 1;
        return 0;
    }
    {                                         /* Save As... (zune.c:711-748): ".prefs" added unless in the name */
        char f[300];
        int ok;
        snprintf(f, sizeof f, "%s%s", path, strstr(path, ".prefs") ? "" : ".prefs");
        zna_base(&s, "dummyfile");
        zna_apply(&s, &vals);
        ok = zna_write(&s, f);
        zna_ds_free(&s);
        return ok ? 0 : 1;
    }
}
static struct Hook fileop_hook[2];

static int pending(Page *p)
{
    int i;
    (void)p;
    if (tested) return 1;
    for (i = 0; i < ZNA_N; i++) {
        if (vals.u[i] != startv.u[i]) return 1;
        if ((vals.s[i] || startv.s[i]) && (!vals.s[i] || !startv.s[i] || strcmp(vals.s[i], startv.s[i]))) return 1;
    }
    return 0;
}

static void vals_copy(ZnaVals *to, const ZnaVals *from)
{
    int i;
    for (i = 0; i < ZNA_N; i++) {
        to->u[i] = from->u[i];
        free(to->s[i]);
        to->s[i] = from->s[i] ? strdup(from->s[i]) : NULL;
    }
}

/* Save and Use write every time (zune.c:192-205) */
static const char *write_zune(Page *p, int archive)
{
    static char msg[100];
    (void)p;
    if (!zna_save_vals(&vals, archive)) {
        snprintf(msg, sizeof msg, "Cannot write %s", archive ? ZNA_ENVARC : ZNA_ENV);
        return msg;
    }
    tested = 0;
    vals_copy(&startv, &vals);
    return NULL;
}

/* Cancel: restore_prefs (zune.c:616-622) writes the file read at start-up into ENV:; here only after a Test or
 * an Open (bug 5: the editor rewrites ENV: on every Cancel) */
static void closing(Page *p)
{
    (void)p;
    if (tested) zna_write(&last, ZNA_ENV);
    tested = 0;
}

static Object *page(Page *p)
{
    static const char *names[13];
    Object *col = NULL, *pg = NULL, *b_test;
    int i, np = 0;
    p->wintitle = TR(173, "Zune - Global Prefs");
    zna_ds_free(&last);
    zna_base(&last, NULL);                  /* load_prefs(NULL), zune.c:578-603 */
    zna_vals_from(&vals, &last);
    vals_copy(&startv, &vals);
    tested = 0;
    for (i = 0; i < 2; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;
    p->closing = closing;
    memset(gad, 0, sizeof gad);
    plist = ListObject, InputListFrame, MUIA_List_AdjustWidth, TRUE, End;
    pgroup = PageGroup, End;
    for (i = 0; i < ZNA_N; i++) {
        const ZnaItem *it = &zna_items[i];
        if (it->type == ZT_PAGE) {
            names[np] = TR(it->msg, it->en);
            DoMethod(plist, MUIM_List_InsertSingle, (ULONG)names[np++], MUIV_List_Insert_Bottom);
            pg = VGroup, End;
            DoMethod(pgroup, OM_ADDMEMBER, (ULONG)pg);
            col = NULL;
        } else if (it->type == ZT_GROUP) {
            Object *g = VGroup, GroupFrameT(lab(it)), Child, col = ColGroup(2), End, End;
            DoMethod(pg, OM_ADDMEMBER, (ULONG)g);
        } else if (col) {
            Object *o = make(i);
            DoMethod(col, OM_ADDMEMBER, (ULONG)Label2(lab(it)));
            DoMethod(col, OM_ADDMEMBER, (ULONG)o);
        }
    }
    DoMethod(plist, MUIM_Notify, MUIA_List_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
             (ULONG)&page_hook);
    set(plist, MUIA_List_Active, 0);
    b_test = SimpleButton((STRPTR)TR(187, "_Test"));
    DoMethod(b_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    return VGroup, MUIA_Group_VertSpacing, 10,
        Child, HGroup,
            Child, ListviewObject, MUIA_CycleChain, 1, MUIA_Listview_List, plist, End,
            Child, VGroup, TextFrame, InnerSpacing(6, 6), MUIA_Background, MUII_PageBack,
                Child, ScrollgroupObject, MUIA_Scrollgroup_FreeHoriz, FALSE,
                    MUIA_Scrollgroup_Contents, VirtgroupObject, Child, pgroup, End, End,
                End,
            End,
        Child, HGroup, Child, b_test, Child, HVSpace, End,
        End;
}

static void after(Page *p)
{
    (void)p;
    show();
}

static void ex(void)
{
    zna_vals_free(&vals);
    zna_vals_free(&startv);
    zna_ds_free(&last);
}
#endif

static const Module mod = {
    .name = "Zune_Apollo", .title = "Zune", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/Zune",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Zune - Global Prefs", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_zune),
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS Zune 0.2",
           "The global settings of Zune, the MUI of ApolloOS (ENV:zune/global.prefs): windows, groups, buttons, "
           "lists, strings, keys, images and frames.", "ApolloOS")
AP_MODULE(mod, Zune_Apollo, "0.1 (25.11.2026)")

/* Wanderer_Apollo - Wanderer's settings (ENV:SYS/Wanderer/global.prefs and the variable SYS/Wanderer/toolbar.prefs),
 * as the ApolloOS editor SYS:Prefs/Wanderer "Wanderer Prefs 1.4 (14.01.2012)" edits them (AROS sources,
 * git 6230dc2a, workbench/prefs/wanderer; docs/wanderer-apollo-spec-2026-11-25.md).
 *
 * global.prefs is a FORM PREF: PRHD (6 zero bytes), then pairs of WANR chunks: a 104-byte header (name, 100
 * bytes, then the data size as a little-endian ULONG) and the data (wpeditor.c:2302-2687):
 *   wanderer:global             tags (tag, data: little-endian ULONGs): navigation method, user files, TAG_DONE
 *   wanderer:screentitle        the screen title with its NUL
 *   wanderer:viewsettings.<v>   the background image spec with its NUL, zeros to a multiple of 4, then the view's
 *                               tags (little-endian, no TAG_DONE) - one pair per view (Workbench, Drawer, ...)
 * The header buffer is reused: a shorter name leaves the end of the previous one after its NUL (2387, 2523).
 * Use writes the variable (ENV:) and global.prefs to ENV:, Save the variable to ENV: and ENVARC: and global.prefs to
 * ENV: then ENVARC: (2779-2815, prefseditor.c:411-442); Test writes global.prefs to ENV:. Wanderer reloads
 * ENV:SYS/Wanderer/global.prefs at once (system/Wanderer/wandererprefs.c:92, 483-532).
 * Not copied (bugs, see the spec): chunk data over 1024 bytes read past the buffer, a spec of 252 bytes or more
 * given a wrong tag offset, a 0-byte data chunk taking the header's bytes, a short header's size taken from the
 * previous chunk, the advanced window's Use crashing on a view without background options.
 */
#include "kit.h"

#ifndef AP_NO_GUI
#ifndef MUIA_Imagedisplay_Spec
#define MUIA_Imagedisplay_Spec 0x8042a547       /* MUI's own IDs, as Zune's imagedisplay.h:16 / imageadjust.h:16 */
#endif
#ifndef MUIA_Imageadjust_Type
#define MUIA_Imageadjust_Type 0x80422f2b
#endif
#include <workbench/workbench.h>
#define __NOLIBBASE__
#include <proto/icon.h>
#define WD_IMAGEADJUST_BACKGROUND 2              /* MUIV_Imageadjust_Type_Background, imageadjust.h:26-31 */
#define CATALOG "System/Prefs/Wanderer.catalog" /* locale.c:15, numbers from catalogs/wanderer.cd */
#define T(id, s) TR(id, s)
#else
#define T(id, s) (s)
#endif

/* tags (system/Wanderer/iconwindow_attributes.h, Classes/iconlist_attributes.h; MUIB_ZUNE = 0x90420000) */
#define WT_NAV  0x90000005u   /* MUIA_IconWindow_WindowNavigationMethod */
#define WT_UF   0x9F400001u   /* MUIA_IconWindowExt_UserFiles_ShowFilesFolder */
#define WT_BGR  0x9F100001u   /* ..._ImageBackFill_BGRenderMode (1 Tiled, 2 Scaled) */
#define WT_BGT  0x9F100002u   /* ..._BGTileMode (1 Floating, 2 Fixed) */
#define WT_BGX  0x9F100003u
#define WT_BGY  0x9F100004u
#define WT_ILM  0x90462100u   /* MUIA_IconList_IconListMode */
#define WT_LTM  0x90462101u   /* LabelText_Mode */
#define WT_MLL  0x90462107u   /* LabelText_MaxLineLen */
#define WT_ML   0x90462108u   /* LabelText_MultiLine */
#define WT_MLF  0x90462109u   /* LabelText_MultiLineOnFocus */
#define WT_HS   0x90462110u
#define WT_VS   0x90462111u
#define WT_IS   0x90462112u
#define WT_HP   0x90462113u
#define WT_VP   0x90462114u
#define WT_BW   0x90462115u
#define WT_BH   0x90462116u
#define WT_DIT  0x90462117u   /* DragImageTransparent */
#define WT_SF   0x90462021u   /* SortFlags: 0x10 name, 0x20 date, 0x40 size, 0x10000 auto */
#define WT_DF   0x90462020u   /* DisplayFlags: 0x80 icons only */

#define WD_VIEWS 8
#define WD_TAGS  20            /* WP_MAX_BG_TAG_COUNT, wpeditor.c:13 */
#define WD_SPEC  1024

typedef struct { u32 tag, data; } Tag32;
typedef struct { char name[64]; char spec[WD_SPEC]; int adv, nopt; Tag32 opt[WD_TAGS]; } WdView;
typedef struct { int nav, uf, toolbar; char title[256]; int nviews; WdView v[WD_VIEWS]; } WdPrefs;

static WdPrefs wd;

/* the 15 icon list tags the editor keeps for a view (WandererPrefs_Hook_CheckImageFunc, wpeditor.c:806-824) */
static const u32 il_tag[15] = { WT_ILM, WT_LTM, WT_SF, WT_DIT, WT_DF, WT_MLL, WT_ML, WT_MLF, WT_HS, WT_VS, WT_IS,
                                WT_HP, WT_VP, WT_BW, WT_BH };
static const u32 il_def[15] = { 0, 0, 0x10010, 0, 0x80, 10, 1, 0, 5, 5, 1, 4, 4, 1, 1 };
/* their order when written, and the defaults of the writer (SAVEVIEWSETTINGSTAG, wpeditor.c:2591-2609) */
static const u32 sv_tag[15] = { WT_ILM, WT_LTM, WT_MLL, WT_ML, WT_MLF, WT_HS, WT_VS, WT_IS, WT_HP, WT_VP, WT_BW, WT_BH,
                                WT_SF, WT_DIT, WT_DF };
static const u32 sv_def[15] = { 0, 0, 10, 1, 0, 5, 5, 1, 4, 4, 1, 1, 0x10, 0, 0x80 };

static u32 le32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static void put_le32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static void put_be32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

/* GetTag32Data (wpeditor.c:209-259): the first such tag before TAG_DONE (TAG_IGNORE passed, TAG_SKIP skips) */
static int opt_find(const WdView *v, u32 tag, u32 *data)
{
    int i;
    for (i = 0; i < v->nopt; i++) {
        u32 t = v->opt[i].tag;
        if (t == 0) return 0;
        if (t == 1) continue;
        if (t == 3) { i += (int)v->opt[i].data; continue; }
        if (t == tag) { *data = v->opt[i].data; return 1; }
    }
    return 0;
}
static u32 opt_get(const WdView *v, u32 tag, u32 def) { u32 d; return opt_find(v, tag, &d) ? d : def; }
#ifndef AP_NO_GUI
static void opt_set(WdView *v, u32 tag, u32 data)      /* SetViewSettingTag32 (wpeditor.c:275-292): existing tags only */
{
    int i;
    for (i = 0; i < v->nopt && v->opt[i].tag; i++) if (v->opt[i].tag == tag) { v->opt[i].data = data; return; }
}
#endif

/* a view of a backfill kind (0 pattern, 5 picture) has the 4 background tags first */
static int bg_kind(const WdView *v) { return v->spec[0] == '0' || v->spec[0] == '5'; }

/* CheckImageFunc (wpeditor.c:670-927): each time the spec is set, a view with Advanced gets its tags rebuilt in this
 * order, from its tags or the defaults (nopt 0 = none yet: the defaults) */
static void normalise(WdView *v)
{
    Tag32 n[WD_TAGS];
    int c = 0, k;
    if (!v->adv) return;
    if (bg_kind(v)) {
        static const u32 bt[4] = { WT_BGR, WT_BGT, WT_BGX, WT_BGY }, bd[4] = { 1, 1, 0, 0 };
        for (k = 0; k < 4; k++) { n[c].tag = bt[k]; n[c++].data = opt_get(v, bt[k], bd[k]); }
    }
    for (k = 0; k < 15; k++) { n[c].tag = il_tag[k]; n[c++].data = opt_get(v, il_tag[k], il_def[k]); }
    memcpy(v->opt, n, c * sizeof(Tag32));
    v->nopt = c;
}

static WdView *view_find(const char *name)
{
    int i;
    for (i = 0; i < wd.nviews; i++) if (!strcmp(wd.v[i].name, name)) return &wd.v[i];
    return NULL;
}

/* WPEditor__NewViewSettingObjects (959-999): Workbench, Drawer and Screen have Advanced (1999-2004); the spec of a
 * new image display is "0:128" (muimaster/classes/imagedisplay.c:84-86) */
static WdView *view_new(const char *name)
{
    WdView *v;
    if (wd.nviews >= WD_VIEWS) return NULL;
    v = &wd.v[wd.nviews++];
    memset(v, 0, sizeof(*v));
    snprintf(v->name, sizeof(v->name), "%s", name);
    snprintf(v->spec, sizeof(v->spec), "0:128");
    v->adv = !strcmp(name, "Workbench") || !strcmp(name, "Drawer") || !strcmp(name, "Screen");
    return v;
}

/* the editor's state before any file: Classic, no user files, no title, Workbench and Drawer (1797-1800) */
void apwd_defaults(void)
{
    memset(&wd, 0, sizeof(wd));
    view_new("Workbench");
    view_new("Drawer");
}

/* ProccessViewSettingsChunk (1982-2129): the view's spec, and its tags when it has Advanced */
static void take_view(const char *name, const u8 *d, u32 n)
{
    WdView *v = view_find(name);
    u32 sl = 0, off;
    if (!v && !(v = view_new(name))) return;
    while (sl < n && d[sl]) sl++;
    if (sl >= n) return;                                     /* no NUL: not a spec */
    if (v->adv && n > sl + 1) {
        u32 k, cnt;
        off = (sl + 1 + 3) & ~3u;                            /* bug 2: no UBYTE wrap */
        cnt = off < n ? (n - off) / 8 : 0;
        if (cnt > WD_TAGS) cnt = WD_TAGS;
        for (k = 0; k < cnt; k++) { v->opt[k].tag = le32(d + off + 8 * k); v->opt[k].data = le32(d + off + 8 * k + 4); }
        v->nopt = (int)cnt;
    }
    if (sl >= WD_SPEC) sl = WD_SPEC - 1;
    memcpy(v->spec, d, sl);
    v->spec[sl] = 0;
    normalise(v);
}

/* ImportFH (2136-2290) on top of the current settings: from the first WANR chunk, header and data chunks taken by
 * position; a data chunk is read when it has the header's size (at most 1024 bytes, bug 1); 0 = not a FORM PREF */
int apwd_read(const u8 *b, u32 len)
{
    u32 pos, end, ids[256], offs[256], sz[256];
    int n = 0, i;
    if (len < 12 || memcmp(b, "FORM", 4) || memcmp(b + 8, "PREF", 4)) return 0;
    end = 8 + ((u32)b[4] << 24 | (u32)b[5] << 16 | (u32)b[6] << 8 | b[7]);
    if (end > len) end = len;
    for (pos = 12; pos + 8 <= end && n < 256; ) {
        u32 s = (u32)b[pos + 4] << 24 | (u32)b[pos + 5] << 16 | (u32)b[pos + 6] << 8 | b[pos + 7];
        if (pos + 8 + s > end) break;                          /* a cut chunk ends the read */
        ids[n] = (u32)b[pos] << 24 | (u32)b[pos + 1] << 16 | (u32)b[pos + 2] << 8 | b[pos + 3];
        offs[n] = pos + 8;
        sz[n++] = s;
        pos += 8 + s + (s & 1);
    }
    for (i = 0; i < n && ids[i] != PF_ID('W','A','N','R'); i++) ;
    while (i < n) {
        char name[101];
        u32 want, hs = sz[i];
        const u8 *h = b + offs[i];
        if (hs == 0) { i++; continue; }                      /* nothing read: the next chunk is a header again */
        i++;
        if (hs < 104 || !memchr(h, 0, 100)) { i++; continue; }   /* bug 4: a short header, its data skipped */
        memcpy(name, h, 100);
        name[100] = 0;
        want = le32(h + 100);
        if (i >= n) break;
        if (sz[i] >= want && want <= 1024) {
            const u8 *d = b + offs[i];
            if (!strcmp(name, "wanderer:global")) {
                u32 k;
                for (k = 0; k + 8 <= want; k += 8) {          /* ProccessGlobalChunk (1908-1950) */
                    u32 t = le32(d + k), v = le32(d + k + 4);
                    if (t == 0) break;
                    if (t == WT_NAV && v <= 1) wd.nav = (int)v;
                    else if (t == WT_UF) wd.uf = v != 0;
                }
            } else if (!strcmp(name, "wanderer:screentitle")) {
                u32 k = 0;
                while (k < want && k < 255 && d[k]) { wd.title[k] = (char)d[k]; k++; }   /* bug 3: 0 bytes = "" */
                wd.title[k] = 0;
            } else if (!strncmp(name, "wanderer:viewsettings.", 22) && name[22])
                take_view(name + 22, d, want);
        }
        i++;
    }
    return 1;
}

/* the toolbar variable (2273-2286): "True" in any case = on, anything else off */
void apwd_toolbar_var(const char *s)
{
    static const char tr[] = "true";
    int i;
    for (i = 0; i < 4 && (s[i] | 32) == tr[i]; i++) ;
    wd.toolbar = i == 4 && !s[4];
    if (!wd.toolbar) wd.nav = 0;              /* the notify of an unchecked toolbar: Classic (1703-1707) */
}

/* ExportFH (2302-2687) */
u8 *apwd_build(u32 *len)
{
    u32 cap = 64 + 2 * 120 + 260 + WD_VIEWS * (120 + WD_SPEC + 8 + 8 * WD_TAGS), o;
    u8 *b = malloc(cap), hdr[104];
    int i;
    if (!b) return NULL;
    memset(hdr, 0, sizeof(hdr));
    memcpy(b, "FORM\0\0\0\0PREFPRHD\0\0\0\6\0\0\0\0\0\0", 26);
    o = 26;
#define CHUNK(data, n) do { memcpy(b + o, "WANR", 4); put_be32(b + o + 4, (n)); memcpy(b + o + 8, (data), (n)); \
                            o += 8 + (n); if ((n) & 1) b[o++] = 0; } while (0)
#define HEADER(nm, n) do { size_t l_ = strlen(nm); memcpy(hdr, nm, l_ + 1); put_le32(hdr + 100, (n)); CHUNK(hdr, 104); } while (0)
    {
        u8 g[24];
        memset(g, 0, sizeof(g));
        put_le32(g, WT_NAV); put_le32(g + 4, (u32)wd.nav);
        put_le32(g + 8, WT_UF); put_le32(g + 12, (u32)wd.uf);
        HEADER("wanderer:global", 24);
        CHUNK(g, 24);
    }
    {
        u32 n = (u32)strlen(wd.title) + 1;
        HEADER("wanderer:screentitle", n);
        CHUNK(wd.title, n);
    }
    for (i = 0; i < wd.nviews; i++) {
        WdView *v = &wd.v[i];
        u8 d[WD_SPEC + 8 + 8 * WD_TAGS];
        Tag32 t[WD_TAGS];
        u32 sl = (u32)strlen(v->spec), off = (sl + 1 + 3) & ~3u, size;
        int c = 0, k;
        char nm[100];
        if (v->adv && v->nopt) {
            if (bg_kind(v)) {
                t[c].tag = WT_BGR; t[c++].data = opt_get(v, WT_BGR, 1);
                for (k = 0; k < v->nopt && v->opt[k].tag && c < WD_TAGS - 15; k++)
                    if (v->opt[k].tag == WT_BGT || v->opt[k].tag == WT_BGX || v->opt[k].tag == WT_BGY) t[c++] = v->opt[k];
            }
            for (k = 0; k < 15; k++) { t[c].tag = sv_tag[k]; t[c++].data = opt_get(v, sv_tag[k], sv_def[k]); }
        }
        size = off + 8 * (u32)c;
        memset(d, 0, off);
        memcpy(d, v->spec, sl);
        for (k = 0; k < c; k++) { put_le32(d + off + 8 * k, t[k].tag); put_le32(d + off + 8 * k + 4, t[k].data); }
        snprintf(nm, sizeof(nm), "wanderer:viewsettings.%s", v->name);
        HEADER(nm, size);
        CHUNK(d, size);
    }
#undef HEADER
#undef CHUNK
    put_be32(b + 4, o - 8);
    *len = o;
    return b;
}

/* host tests */
int apwd_get(const char *what)
{
    if (!strcmp(what, "nav")) return wd.nav;
    if (!strcmp(what, "uf")) return wd.uf;
    if (!strcmp(what, "toolbar")) return wd.toolbar;
    if (!strcmp(what, "views")) return wd.nviews;
    return -1;
}
const char *apwd_title(void) { return wd.title; }
const char *apwd_view(int i, int *nopt) { *nopt = wd.v[i].nopt; return wd.v[i].spec; }
u32 apwd_opt(int i, u32 tag) { return opt_get(&wd.v[i], tag, 0xffffffffu); }
void apwd_set(int nav, int uf, const char *title) { wd.nav = nav; wd.uf = uf; snprintf(wd.title, sizeof(wd.title), "%s", title); }

/* Wanderer has no arguments (main.c:28): every CLI use opens the window */
static int wd_cli(const char *from, int save, char *msg, int msglen)
{
    (void)from; (void)save; (void)msglen;
    msg[0] = 0;
    return -1;
}

#ifndef AP_NO_GUI

#define WD_FILE "SYS/Wanderer/global.prefs"          /* wpeditor.c:1094 */
#define WD_TBAR "SYS/Wanderer/toolbar.prefs"         /* wpeditor.c:201 */
#define PW_CAT  "System/Classes/Zune/PrefsWindow.catalog"

static WdPrefs startst, snap;
static int tested;
static Object *cy_nav, *ck_uf, *s_title, *ck_tb, *g_views, *b_test, *img[WD_VIEWS], *badv[WD_VIEWS];
static Object *aw, *a_reg, *a_lm, *a_hs, *a_vs, *a_is, *a_sortl, *a_sort, *a_auto, *a_dit, *a_viewl, *a_view, *a_tm,
              *a_mll, *a_ml, *a_mlf, *a_mln, *a_hp, *a_vp, *a_bw, *a_bh, *a_bg, *a_draw, *a_page, *a_tile, *a_x, *a_y,
              *a_use, *a_cancel, *a_lfont, *a_ifont;
static int a_cur = -1, a_scaled;
static const char *l_tabs[4], *l_nav[3], *l_lm[3], *l_tm[4], *l_sort[4], *l_view[3], *l_atabs[4], *l_draw[3], *l_tile[3];

static int read_file(const char *path)
{
    u8 *b = NULL;
    u32 l = 0;
    if (!io_load(path, &b, &l)) return 0;
    apwd_read(b, l);                 /* the editor's Import succeeds on any file it can open (2146, 2244-2249) */
    free(b);
    return 1;
}

static int put_file(const char *path, const void *data, LONG len)   /* prefseditor.c:337-367: drawers made */
{
    BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
    int ok;
    if (!fh && IoErr() == ERROR_OBJECT_NOT_FOUND) {
        char d[200], *s;
        snprintf(d, sizeof(d), "%s", path);
        for (s = d; *s; s++)
            if (*s == '/') {
                BPTR l;
                *s = 0;
                if ((l = Lock((STRPTR)d, SHARED_LOCK)) != 0) UnLock(l);
                else if ((l = CreateDir((STRPTR)d)) != 0) UnLock(l);
                *s = '/';
            }
        fh = Open((STRPTR)path, MODE_NEWFILE);
    }
    if (!fh) return 0;
    ok = Write(fh, (APTR)data, len) == len;
    if (!Close(fh)) ok = 0;
    return ok;
}

static int write_prefs(const char *path)
{
    u32 l = 0;
    u8 *b = apwd_build(&l);
    int ok = b && put_file(path, b, l);
    free(b);
    return ok;
}

/* the start (prefseditor.c:71-80): ENV:, else ENVARC:, then the toolbar variable as AROS GetVar reads it (ENV:,
 * else ENVARC:, rom/dos/getvar.c:185-196, first line) */
static void load_start(void)
{
    char v[64], *n;
    BPTR fh;
    apwd_defaults();
    if (!read_file("ENV:" WD_FILE)) read_file("ENVARC:" WD_FILE);
    if ((fh = Open((STRPTR)"ENV:" WD_TBAR, MODE_OLDFILE)) || (fh = Open((STRPTR)"ENVARC:" WD_TBAR, MODE_OLDFILE))) {
        v[0] = 0;
        FGets(fh, (STRPTR)v, sizeof(v));
        Close(fh);
        if ((n = strchr(v, '\n')) != NULL) *n = 0;
        apwd_toolbar_var(v);
    }
}

static void views_build(void);

static void show(void)
{
    int i;
    nnset(cy_nav, MUIA_Cycle_Active, wd.nav);
    nnset(ck_uf, MUIA_Selected, wd.uf);
    nnset(s_title, MUIA_String_Contents, (ULONG)wd.title);
    nnset(ck_tb, MUIA_Selected, wd.toolbar);
    set(cy_nav, MUIA_Disabled, !wd.toolbar);                     /* 1709-1713 */
    views_build();
    for (i = 0; i < wd.nviews; i++) if (img[i]) nnset(img[i], MUIA_Imagedisplay_Spec, (ULONG)wd.v[i].spec);
}

static void collect(void)
{
    LONG v = 0;
    char *s = NULL;
    int i;
    get(cy_nav, MUIA_Cycle_Active, &v); wd.nav = (int)v;
    v = 0; get(ck_uf, MUIA_Selected, &v); wd.uf = v != 0;
    v = 0; get(ck_tb, MUIA_Selected, &v); wd.toolbar = v != 0;
    get(s_title, MUIA_String_Contents, &s);
    snprintf(wd.title, sizeof(wd.title), "%s", s ? s : "");
    for (i = 0; i < wd.nviews; i++)
        if (img[i]) {
            s = NULL;
            get(img[i], MUIA_Imagedisplay_Spec, &s);
            if (s && strcmp(s, wd.v[i].spec)) { snprintf(wd.v[i].spec, WD_SPEC, "%s", s); normalise(&wd.v[i]); }
        }
}

HOOK(tb_func)                                    /* toolbar off: Classic and ghosted (1703-1713) */
{
    (void)h; (void)o; (void)args;
    collect();
    if (!wd.toolbar) { wd.nav = 0; nnset(cy_nav, MUIA_Cycle_Active, 0); }
    set(cy_nav, MUIA_Disabled, !wd.toolbar);
    return 0;
}
HOOKDEF(tb_hook, tb_func);

HOOK(img_func) { (void)h; (void)o; (void)args; collect(); return 0; }   /* CheckImage: the tags rebuilt */
HOOKDEF(img_hook, img_func);

/* ---- the advanced window (1315-1611, OpenAdvancedOptionsFunc 296-446, CloseAdvancedOptionsFunc 459-619) ---- */

static void a_enable_main(int on)
{
    int i;
    for (i = 0; i < wd.nviews; i++) {
        if (img[i]) set(img[i], MUIA_Disabled, !on);
        if (badv[i]) set(badv[i], MUIA_Disabled, !on);
    }
}

static void a_fill(WdView *v)
{
    u32 sf = opt_get(v, WT_SF, 0x10010), df = opt_get(v, WT_DF, 0x80), ml = opt_get(v, WT_ML, 1);
    int bg = bg_kind(v), wb = !strcmp(v->name, "Workbench");
    a_scaled = bg && v->spec[0] == '5' && wb;        /* Scaled only for a Workbench picture (723-733) */
    set(a_draw, MUIA_Disabled, !a_scaled);
    set(a_bg, MUIA_ShowMe, bg);
    if (bg) {
        int tiled = opt_get(v, WT_BGR, 1) == 1;
        set(a_draw, MUIA_Cycle_Active, tiled ? 0 : 1);
        set(a_page, MUIA_Group_ActivePage, tiled ? 1 : 0);
        set(a_tile, MUIA_Cycle_Active, opt_get(v, WT_BGT, 1) == 2 ? 1 : 0);
        set(a_x, MUIA_String_Integer, opt_get(v, WT_BGX, 0));
        set(a_y, MUIA_String_Integer, opt_get(v, WT_BGY, 0));
    }
    set(a_lm, MUIA_Cycle_Active, opt_get(v, WT_ILM, 0));
    set(a_tm, MUIA_Cycle_Active, opt_get(v, WT_LTM, 0));
    set(a_mll, MUIA_String_Integer, opt_get(v, WT_MLL, 10));
    set(a_mlf, MUIA_Selected, opt_get(v, WT_MLF, 0));
    if ((LONG)ml < 1) ml = 1;
    set(a_ml, MUIA_Selected, ml > 1);
    set(a_mln, MUIA_Disabled, ml <= 1);
    set(a_mln, MUIA_String_Integer, ml);
    set(a_hs, MUIA_String_Integer, opt_get(v, WT_HS, 5));
    set(a_vs, MUIA_String_Integer, opt_get(v, WT_VS, 5));
    set(a_is, MUIA_String_Integer, opt_get(v, WT_IS, 1));
    set(a_hp, MUIA_String_Integer, opt_get(v, WT_HP, 4));
    set(a_vp, MUIA_String_Integer, opt_get(v, WT_VP, 4));
    set(a_bw, MUIA_String_Integer, opt_get(v, WT_BW, 1));
    set(a_bh, MUIA_String_Integer, opt_get(v, WT_BH, 1));
    set(a_auto, MUIA_Selected, (sf & 0x10000) != 0);
    set(a_sort, MUIA_Cycle_Active, (sf & 0x40) ? 2 : (sf & 0x20) ? 1 : 0);
    set(a_dit, MUIA_Selected, opt_get(v, WT_DIT, 0));
    set(a_view, MUIA_Cycle_Active, (df & 0x80) ? 1 : 0);
    set(a_sortl, MUIA_ShowMe, !wb); set(a_sort, MUIA_ShowMe, !wb);       /* 904-917 */
    set(a_viewl, MUIA_ShowMe, !wb); set(a_view, MUIA_ShowMe, !wb);
}

static LONG xget(Object *o, ULONG a) { LONG v = 0; get(o, a, &v); return v; }

HOOK(aclose_func)
{
    WdView *v;
    (void)h; (void)o;
    set(aw, MUIA_Window_Open, FALSE);
    a_enable_main(1);
    if (!args[0] || a_cur < 0 || a_cur >= wd.nviews) return 0;
    v = &wd.v[a_cur];
    if (bg_kind(v)) {                                                     /* bug 5: only with its background tags */
        int tiled = !a_scaled || xget(a_draw, MUIA_Cycle_Active) == 0;
        opt_set(v, WT_BGR, tiled ? 1 : 2);
        if (tiled) {
            opt_set(v, WT_BGX, xget(a_x, MUIA_String_Integer));
            opt_set(v, WT_BGY, xget(a_y, MUIA_String_Integer));
            opt_set(v, WT_BGT, xget(a_tile, MUIA_Cycle_Active) ? 2 : 1);
        }
    }
    opt_set(v, WT_ILM, xget(a_lm, MUIA_Cycle_Active));
    opt_set(v, WT_LTM, xget(a_tm, MUIA_Cycle_Active));
    opt_set(v, WT_MLL, xget(a_mll, MUIA_String_Integer));
    opt_set(v, WT_MLF, xget(a_mlf, MUIA_Selected) != 0);
    opt_set(v, WT_ML, xget(a_mln, MUIA_String_Integer));
    opt_set(v, WT_HS, xget(a_hs, MUIA_String_Integer));
    opt_set(v, WT_VS, xget(a_vs, MUIA_String_Integer));
    opt_set(v, WT_IS, xget(a_is, MUIA_String_Integer));
    opt_set(v, WT_HP, xget(a_hp, MUIA_String_Integer));
    opt_set(v, WT_VP, xget(a_vp, MUIA_String_Integer));
    opt_set(v, WT_BW, xget(a_bw, MUIA_String_Integer));
    opt_set(v, WT_BH, xget(a_bh, MUIA_String_Integer));
    {
        static const u32 by[3] = { 0x10, 0x20, 0x40 };
        LONG s = xget(a_sort, MUIA_Cycle_Active);
        opt_set(v, WT_SF, (xget(a_auto, MUIA_Selected) ? 0x10000 : 0) | by[s >= 0 && s < 3 ? s : 0]);
    }
    opt_set(v, WT_DIT, xget(a_dit, MUIA_Selected) != 0);
    opt_set(v, WT_DF, xget(a_view, MUIA_Cycle_Active) == 1 ? 0x80 : 0);
    return 0;
}
HOOKDEF(aclose_hook, aclose_func);

HOOK(adraw_func)                                  /* DrawModeChangeFunc (622-661): the page of the draw mode */
{
    (void)h; (void)o; (void)args;
    set(a_page, MUIA_Group_ActivePage, (!a_scaled || xget(a_draw, MUIA_Cycle_Active) == 0) ? 1 : 0);
    return 0;
}
HOOKDEF(adraw_hook, adraw_func);

HOOK(aml_func)                                    /* 1752-1768: multi-line on = 2 lines, off = 1 */
{
    LONG on = xget(a_ml, MUIA_Selected);
    (void)h; (void)o; (void)args;
    set(a_mln, MUIA_Disabled, !on);
    set(a_mln, MUIA_String_Integer, on ? 2 : 1);
    return 0;
}
HOOKDEF(aml_hook, aml_func);

static Object *nstr(int maxlen)
{
    return StringObject, StringFrame, MUIA_CycleChain, 1, MUIA_String_MaxLen, maxlen, MUIA_String_Format,
        MUIV_String_Format_Right, MUIA_String_Accept, (ULONG)"0123456789", End;
}

static int aw_make(void)
{
    if (aw) return 1;
    l_atabs[0] = T(63, "Icons"); l_atabs[1] = T(64, "Labels"); l_atabs[2] = T(62, "Background"); l_atabs[3] = NULL;
    l_lm[0] = T(20, "List icons by grid"); l_lm[1] = T(19, "List icons plainly"); l_lm[2] = NULL;
    l_tm[0] = T(22, "Outline"); l_tm[1] = T(23, "Plain"); l_tm[2] = T(24, "Drop shadow"); l_tm[3] = NULL;
    l_sort[0] = T(65, "By name"); l_sort[1] = T(66, "By date"); l_sort[2] = T(67, "By size"); l_sort[3] = NULL;
    l_view[0] = T(72, "All files"); l_view[1] = T(73, "Icons only"); l_view[2] = NULL;
    l_tile[0] = T(43, "Floating"); l_tile[1] = T(44, "Fixed"); l_tile[2] = NULL;
    l_draw[0] = T(41, "Tiled"); l_draw[1] = T(42, "Scaled"); l_draw[2] = NULL;
    aw = WindowObject, MUIA_Window_Title, (ULONG)T(51, "Advanced Options..."), MUIA_Window_CloseGadget, FALSE,
        WindowContents, VGroup,
            Child, a_reg = RegisterGroup(l_atabs),
                Child, ColGroup(2), GroupFrameT(T(17, "Icons look and feel")),
                    Child, Label1(T(18, "Icon listmode")), Child, a_lm = CycleObject, MUIA_Cycle_Entries, (ULONG)l_lm, End,
                    Child, Label1(T(34, "Horizontal spacing between icons")), Child, a_hs = nstr(3),
                    Child, Label1(T(35, "Vertical spacing between icons")), Child, a_vs = nstr(3),
                    Child, Label1(T(36, "Padding between Icon Image and Label")), Child, a_is = nstr(3),
                    Child, a_sortl = Label1(T(68, "Default sort order")),
                    Child, a_sort = CycleObject, MUIA_Cycle_Entries, (ULONG)l_sort, End,
                    Child, Label1(T(69, "Autosorting enabled")), Child, a_auto = MUI_MakeObject(MUIO_Checkmark, NULL),
                    Child, Label1(T(70, "Use transparency when draging icons")),
                    Child, a_dit = MUI_MakeObject(MUIO_Checkmark, NULL),
                    Child, a_viewl = Label1(T(71, "Default view mode")),
                    Child, a_view = CycleObject, MUIA_Cycle_Entries, (ULONG)l_view, End,
                    Child, HVSpace, Child, HVSpace,
                    End,
                Child, ColGroup(2), GroupFrameT(T(61, "Labels look and feel")),
                    Child, Label1(T(21, "Icons text drawmode")), Child, a_tm = CycleObject, MUIA_Cycle_Entries, (ULONG)l_tm, End,
                    Child, Label1(T(32, "Icon Label Font...")), Child, a_lfont = nstr(3),
                    Child, Label1(T(33, "Icon Info Font...")), Child, a_ifont = nstr(3),
                    Child, Label1(T(45, "Max. Label line length...")), Child, a_mll = nstr(3),
                    Child, Label1(T(46, "Use MultiLine Labels")), Child, a_ml = MUI_MakeObject(MUIO_Checkmark, NULL),
                    Child, Label1(T(47, "Only show for Focus(ed) Icon")), Child, a_mlf = MUI_MakeObject(MUIO_Checkmark, NULL),
                    Child, Label1(T(48, "No. of lines to display...")), Child, a_mln = nstr(2),
                    Child, Label1(T(37, "Horizontal Padding between Label Frame and Text")), Child, a_hp = nstr(3),
                    Child, Label1(T(38, "Vertical Padding between Label Frame and Text")), Child, a_vp = nstr(3),
                    Child, Label1(T(39, "Label Frame Width")), Child, a_bw = nstr(3),
                    Child, Label1(T(40, "Label Frame Height")), Child, a_bh = nstr(3),
                    Child, HVSpace, Child, HVSpace,
                    End,
                Child, a_bg = VGroup, GroupFrameT(T(52, "Background Options...")),
                    Child, HGroup, Child, Label1(T(53, "Draw mode :")),
                        Child, a_draw = CycleObject, MUIA_Cycle_Entries, (ULONG)l_draw, End, End,
                    Child, a_page = VGroup, MUIA_Group_PageMode, TRUE,
                        Child, VGroup, GroupFrameT(T(50, "Scale Mode Options...")), Child, HVSpace, End,
                        Child, ColGroup(2), GroupFrameT(T(49, "Tile Mode Options...")),
                            Child, Label1(T(29, "Tile mode :")),
                            Child, a_tile = CycleObject, MUIA_Cycle_Entries, (ULONG)l_tile, End,
                            Child, Label1(T(30, "X Offset :")), Child, a_x = nstr(3),
                            Child, Label1(T(31, "Y Offset :")), Child, a_y = nstr(3),
                            End,
                        End,
                    Child, HVSpace,
                    End,
                End,
            Child, HGroup,
                Child, a_use = SimpleButton(T(59, "_Use")),
                Child, a_cancel = SimpleButton(T(60, "C_ancel")),
                End,
            End,
        End;
    if (!aw) return 0;
    set(a_lfont, MUIA_Disabled, TRUE);                 /* 1568-1571 */
    set(a_ifont, MUIA_Disabled, TRUE);
    DoMethod(app, OM_ADDMEMBER, (ULONG)aw);
    DoMethod(a_use, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&aclose_hook, TRUE);
    DoMethod(a_cancel, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&aclose_hook, FALSE);
    DoMethod(a_ml, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&aml_hook);
    DoMethod(a_draw, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&adraw_hook);
    return 1;
}

HOOK(aopen_func)
{
    int i = (int)args[0];
    (void)h; (void)o;
    if (i < 0 || i >= wd.nviews || !aw_make()) return 0;
    collect();
    a_cur = i;
    normalise(&wd.v[i]);                               /* the spec set again (321-322) */
    a_fill(&wd.v[i]);
    a_enable_main(0);
    set(aw, MUIA_Window_Open, TRUE);
    return 0;
}
HOOKDEF(aopen_hook, aopen_func);

/* the view list (1799-1890, 2006-2072): name, image, Advanced; rebuilt when a file adds views */
static int built;
static void views_build(void)
{
    int i;
    if (built == wd.nviews) return;
    if (!DoMethod(g_views, MUIM_Group_InitChange)) return;
    for (i = built; i < wd.nviews; i++) {
        Object *row;
        img[i] = MUI_NewObject(MUIC_Popimage, MUIA_FixWidth, 50, MUIA_FixHeight, 50,
                               MUIA_Window_Title, (ULONG)T(5, "Select Workbench Background"),
                               MUIA_Imageadjust_Type, WD_IMAGEADJUST_BACKGROUND, MUIA_CycleChain, 1,
                               MUIA_Imagedisplay_Spec, (ULONG)wd.v[i].spec, TAG_DONE);
        badv[i] = wd.v[i].adv ? SimpleButton(T(58, "Advanced")) : NULL;
        row = ColGroup(2), Child, HVSpace, Child, HVSpace, Child, Label1(wd.v[i].name), Child, img[i],
            Child, HVSpace, Child, badv[i] ? badv[i] : HVSpace, End;
        if (!row) continue;
        DoMethod(g_views, OM_ADDMEMBER, (ULONG)row);
        DoMethod(img[i], MUIM_Notify, MUIA_Imagedisplay_Spec, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook,
                 (ULONG)&img_hook);
        if (badv[i])
            DoMethod(badv[i], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&aopen_hook, i);
    }
    DoMethod(g_views, MUIM_Group_ExitChange);
    built = wd.nviews;
}

static void env_save(int arc)                 /* SetVar, with GVF_SAVE_VAR for Save (2779-2815) */
{
    const char *t = wd.toolbar ? "True" : "False";
    put_file("ENV:" WD_TBAR, t, strlen(t));
    if (arc) put_file("ENVARC:" WD_TBAR, t, strlen(t));
}

HOOK(test_func)                                  /* Test (prefseditor.c:369-383): global.prefs to ENV: */
{
    (void)h; (void)o; (void)args;
    collect();
    if (write_prefs("ENV:" WD_FILE)) tested = 1;
    return 0;
}
HOOKDEF(test_hook, test_func);

static int pending(Page *p) { (void)p; if (!cy_nav) return 0; collect(); return tested || memcmp(&wd, &snap, sizeof(wd)); }

static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"),
                        register char *path __asm("a1"))
{
    collect();
    switch ((int)(LONG)h->h_Data) {
    case 0:                                     /* Import...: on top of the settings, as ImportFH reads */
        if (!read_file(path)) return 1;
        break;
    case 1:                                     /* Export... (and its icon, systemprefswindow.c:498-513) */
        if (!write_prefs(path)) return 1;
        if (p->icons) {
            struct Library *IconBase = OpenLibrary((STRPTR)"icon.library", 36);
            struct DiskObject *dob;
            if (IconBase && (dob = GetDiskObject((STRPTR)"ENVARC:sys/def_Pref")) != NULL) {
                STRPTR ot = dob->do_DefaultTool, *otypes = dob->do_ToolTypes;
                static STRPTR types[] = { (STRPTR)"ACTION=USE", NULL };
                dob->do_DefaultTool = NULL;          /* no MUIA_PrefsEditor_IconTool given (wpeditor.c:1090-1096) */
                dob->do_ToolTypes = types;
                PutDiskObject((STRPTR)path, dob);
                dob->do_DefaultTool = ot;
                dob->do_ToolTypes = otypes;
                FreeDiskObject(dob);
            }
            if (IconBase) CloseLibrary(IconBase);
            return 2;
        }
        return 0;
    case 4:                                     /* Revert / Cancel: the start, ENV: put back after a Test */
        wd = startst;
        if (tested) { write_prefs("ENV:" WD_FILE); tested = 0; }
        break;
    default:
        return 1;
    }
    show();
    return 0;
}
static struct Hook fileop_hook[5];

static Object *page(Page *p)
{
    Object *g;
    int i;
    p->wintitle = T(0, "Wanderer Prefs");
    p->pending = pending;
    for (i = 0; i < 5; i++) {
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        if (i == 0 || i == 1 || i == 4) p->fileop[i] = &fileop_hook[i];   /* no SetDefaults (bug 6), no Last Saved */
    }
    l_tabs[0] = T(7, "General"); l_tabs[1] = T(8, "Appearance"); l_tabs[2] = T(9, "Toolbar"); l_tabs[3] = NULL;
    l_nav[0] = T(10, "Classic"); l_nav[1] = T(11, "Enhanced"); l_nav[2] = NULL;
    built = 0;
    memset(img, 0, sizeof(img));
    memset(badv, 0, sizeof(badv));
    /* 1100-1308 */
    g = VGroup,
        Child, RegisterGroup(l_tabs),
            Child, VGroup,
                Child, HGroup, GroupFrameT(T(12, "Navigation")), MUIA_Group_SameSize, TRUE,
                    Child, HGroup, Child, Label1(T(13, "Method")),
                        Child, cy_nav = CycleObject, MUIA_Cycle_Entries, (ULONG)l_nav, End, Child, HVSpace, End,
                    Child, ColGroup(2), Child, HVSpace, Child, HVSpace,
                        Child, Label1(T(54, "User Files Folder on Workbench")),
                        Child, ck_uf = MUI_MakeObject(MUIO_Checkmark, NULL),
                        Child, HVSpace, Child, HVSpace, End,
                    End,
                Child, HGroup, GroupFrameT(T(57, "Wanderer ScreenTitle")),
                    Child, s_title = StringObject, StringFrame, MUIA_String_MaxLen, 256, MUIA_CycleChain, 1,
                        MUIA_ShortHelp, (ULONG)T(28, "%pc = Chip Ram free\n%pf = Fast Ram free\n%pt = Total Ram free\n"
                            "%PC = Chip Ram\n%PF = Fast Ram\n%PT = Total Ram\n%os = AROS version\n%wb = Wanderer version\n"
                            "%ov = Exact AROS version\n%wv = Exact workbench.library version"), End,
                    End,
                End,
            Child, ScrollgroupObject, MUIA_Scrollgroup_FreeHoriz, FALSE,
                MUIA_Scrollgroup_Contents, VirtgroupObject, MUIA_Frame, MUIV_Frame_ReadList,
                    MUIA_FrameTitle, (ULONG)T(56, "View Settings"),
                    Child, g_views = VGroup, Child, HVSpace, End,
                    End,
                End,
            Child, VGroup,
                Child, ColGroup(2), GroupFrameT(T(14, "Objects")),
                    Child, HGroup, Child, Label1(T(16, "Toolbar Enabled")),
                        Child, ck_tb = MUI_MakeObject(MUIO_Checkmark, NULL), Child, HVSpace, End,
                    Child, HVSpace,
                    End,
                Child, HVSpace,
                End,
            End,
        Child, HGroup, Child, b_test = SimpleButton(cat_str(PW_CAT, 0, "_Test")), Child, HVSpace, End,
        End;
    if (!g) return NULL;
    DoMethod(ck_tb, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&tb_hook);
    DoMethod(b_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    return g;
}

static void after(Page *p)
{
    (void)p;
    if (!cy_nav) return;
    load_start();
    startst = snap = wd;
    show();
}

/* Use: the variable to ENV:, global.prefs to ENV:; Save: the variable to ENV: and ENVARC:, global.prefs to ENV:
 * then ENVARC: (wpeditor.c:2779-2815, prefseditor.c:411-442) */
static const char *write_wd(Page *p, int archive)
{
    static char err[120];
    if (!cy_nav) return NULL;
    collect();
    if (!p->shown && !pending(p)) return NULL;
    env_save(archive);
    if (!write_prefs("ENV:" WD_FILE) || (archive && !write_prefs("ENVARC:" WD_FILE))) {
        snprintf(err, sizeof(err), "Cannot write %s%s", archive ? "ENVARC:" : "ENV:", WD_FILE);
        return err;
    }
    startst = snap = wd;
    tested = 0;
    return NULL;
}

static void ex(void)
{
    aw = NULL;                                  /* disposed with the application */
    cy_nav = ck_uf = s_title = ck_tb = g_views = b_test = NULL;
    a_cur = -1;
    built = 0;
    tested = 0;
}

#endif

static const Module mod = {
    .name = "Wanderer_Apollo", .title = "Wanderer", .version = "0.1", .kind = MK_ACTION,
    .editor = "SYS:Prefs/Wanderer", .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Wanderer Prefs", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_wd),
    .mflags = MF_EXT, .cli = wd_cli,
};

AP_INFO_OS("Renaud Schweingruber", "ApolloOS Wanderer Prefs 1.4",
           "Wanderer's navigation, screen title, toolbar and the background and icon layout of each view (ENV:SYS/Wanderer).",
           "ApolloOS")
AP_MODULE(mod, Wanderer_Apollo, "0.1 (25.11.2026)")

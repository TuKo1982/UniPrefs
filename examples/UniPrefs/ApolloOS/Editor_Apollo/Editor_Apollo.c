/* Editor_Apollo - the settings of JanoEditor, the ApolloOS text editor (SYS:Tools/Editor), as its preferences
 * editor SYS:Prefs/Editor (workbench/prefs/Editor, ApolloOS git 6230dc2a) edits them.
 * Spec: docs/editor-apollo-spec-2026-11-25.md (every fact with its file:line).
 *
 * The file is JanoEditor.prefs: first in the current drawer, else ENVARC: (Prefs.c:148-161); Save writes it back
 * where it was found (Prefs.c:265-312), Use writes nothing (JanoPrefs.c:464-465, 359-360: Use only sends the
 * settings to a running JanoEditor). It is an IFF FORM PREF with one JANO chunk of records
 *   num.b size.b data[size]        num 0..11 (Prefs.c:62-72, 295-304; size 0 in the table = a NUL-terminated text)
 * no PRHD. MK_ACTION: the module reads and writes the file itself.
 *
 * Original bugs not copied (spec section 7): 1 a record longer than its field overflows the struct (cut here);
 * 2 a truncated last record is read past the chunk (ignored here); 3 a text record without its NUL keeps the tail
 * of the previous text (NUL added here); 4 Default values keep the separators of the last file read (the
 * original default here); 5 a failed Open... silently resets the settings to the defaults without showing them
 * (nothing changes here, the error is shown); 6 Save errors are not reported (reported here); 7 Save As stores
 * the preferences window's own position and size as the editor's window (the Save values here); 8 Cancel in a
 * font or screen mode requester leaves the cycle on another entry (the previous entry here); 9 Tabulation over
 * 127 wraps in its char (127 at most here).
 * Not reproduced: the settings of a running JanoEditor (its port JANO, PrefsPort.c:108-141) are not edited;
 * the sample editor drawing (SampleEd.c) is left out.
 */
#include "kit.h"
#include "edap.h"

#ifndef AP_NO_GUI
#include <graphics/gfxbase.h>
#include <graphics/text.h>
#include <intuition/intuitionbase.h>
#include <intuition/screens.h>
#include <libraries/asl.h>
#include <diskfont/diskfont.h>
#define __NOLIBBASE__
#include <proto/diskfont.h>
static struct Library *DiskfontBase;
#define CATALOG "System/Prefs/EditorPrefs.catalog"   /* Prefs_Strings.c:81, catalogs/mmakefile.src:10 */
#define JCAT    "System/Tools/Editor.catalog"        /* Prefs_Strings.c:82: menus and errors shared with JanoEditor */
#define JTR(id, s) cat_str(JCAT, (id), (s))
#endif

/* ---- the file (pure C) ------------------------------------------------------------------------- */

/* DefaultPens (Prefs.c:47-50): BACKGROUNDPEN TEXTPEN FILLPEN HIGHLIGHTTEXTPEN SHINEPEN TEXTPEN SHINEPEN SHADOWPEN
 * BACKGROUNDPEN TEXTPEN -4 BACKGROUNDPEN, the numbers of intuition/screens.h:313-319 */
static const short ed_defpens[12] = { 7, 2, 5, 8, 3, 2, 3, 4, 7, 2, -4, 7 };
static const char ed_defsep[] = "!-/:-?[-]^`{-\277\327\367";          /* WordsSep (Prefs.c:42) */

int edap_get16(const u8 *p) { return (short)((p[0] << 8) | p[1]); }
void edap_put16(u8 *p, int v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static u32 ed_be32(const u8 *p) { return ((u32)p[0] << 24) | ((u32)p[1] << 16) | ((u32)p[2] << 8) | p[3]; }
static void ed_put32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }

/* record num: where it goes and how big its field is; text = NUL-terminated (sizefields 0, Prefs.c:68-72) */
static u8 *ed_field(EdApPrefs *e, int num, int *size, int *text)
{
    *text = 0;
    switch (num) {
    case 0: *size = EF_N; return (u8 *)e->f;
    case 1: *size = EDAP_SEPLEN; *text = 1; return (u8 *)e->sep;
    case 2: *size = EDAP_NAMELEN; *text = 1; return (u8 *)e->tname;
    case 3: *size = 4; return e->tattr;
    case 4: *size = EDAP_NAMELEN; *text = 1; return (u8 *)e->sname;
    case 5: *size = 4; return e->sattr;
    case 6: *size = 8; return e->geo;
    case 7: *size = 2; return e->scrw;
    case 8: *size = 2; return e->scrd;
    case 9: *size = 4; return e->modeid;
    case 10: *size = 4; return e->vmd;
    default: *size = 24; return e->pens;
    }
}

/* load_prefs (Prefs.c:190-232): StopChunk(PREF, JANO) and ParseIFF(SCAN) find the first JANO chunk of the FORM
 * PREF; AllocVec(cn_Size) and ReadChunkBytes must give all of it; then the records, num < 12 taken. 1 = read. */
int edap_parse(EdApPrefs *e, const u8 *f, u32 len)
{
    u32 end, pos, size = 0, i;
    const u8 *d = NULL;
    if (len < 12 || memcmp(f, "FORM", 4) || memcmp(f + 8, "PREF", 4) || ed_be32(f + 4) < 4) return 0;
    end = ed_be32(f + 4) > 0xFFFFFFF0u - 8 ? 0xFFFFFFF0u : 8 + ed_be32(f + 4);
    for (pos = 12; pos + 8 <= end; pos += 8 + size + (size & 1)) {
        if (pos + 8 > len) return 0;                          /* the file ends: IFFERR_EOF */
        size = ed_be32(f + pos + 4);
        if (size > end - pos - 8) return 0;                   /* a chunk past its FORM */
        if (!memcmp(f + pos, "JANO", 4)) {
            if (!size || size > len - pos - 8) return 0;      /* AllocVec(0) is NULL; a short ReadChunkBytes */
            d = f + pos + 8;
            break;
        }
    }
    if (!d) return 0;
    memset(e, 0, sizeof *e);                                  /* memset(prefs, 0) (Prefs.c:212) */
    strcpy(e->sep, ed_defsep);
    for (i = 0; i + 2 <= size; ) {
        u32 num = d[i], n = d[i + 1];
        int fs, text;
        u8 *dst;
        if (n > size - i - 2) break;                          /* bug 2: the original reads past the chunk */
        if (num < 12) {                                       /* src[0] < MAX_NUMFIELD (Prefs.c:220) */
            dst = ed_field(e, (int)num, &fs, &text);
            if (text) {                                       /* bugs 1 and 3: cut, NUL-terminated */
                u32 c = n < (u32)fs - 1 ? n : (u32)fs - 1;
                memcpy(dst, d + i + 2, c);
                dst[c] = 0;
            } else memcpy(dst, d + i + 2, n < (u32)fs ? n : (u32)fs);   /* bug 1: cut to the field */
        }
        i += 2 + n;
    }
    return 1;
}

/* save_prefs (Prefs.c:271-311): FORM PREF, one JANO chunk, records 0..11 in order, iffparse's pad byte */
u8 *edap_build(const EdApPrefs *e0, u32 *len)
{
    EdApPrefs e = *e0;
    u32 n = 0, k, num;
    u8 *o;
    for (num = 0; num < 12; num++) {
        int fs, text;
        u8 *src = ed_field(&e, (int)num, &fs, &text);
        n += 2 + (text ? (u32)strlen((char *)src) + 1 : (u32)fs);
    }
    *len = 20 + n + (n & 1);
    if (!(o = malloc(*len))) return NULL;
    memcpy(o, "FORM", 4); ed_put32(o + 4, *len - 8); memcpy(o + 8, "PREFJANO", 8); ed_put32(o + 16, n);
    for (k = 20, num = 0; num < 12; num++) {
        int fs, text;
        u8 *src = ed_field(&e, (int)num, &fs, &text);
        u32 s = text ? (u32)strlen((char *)src) + 1 : (u32)fs;
        o[k++] = (u8)num;
        o[k++] = (u8)s;
        memcpy(o + k, src, s);
        k += s;
    }
    if (n & 1) o[k] = 0;
    return o;
}

static void ed_attr(char *name, u8 *attr, const char *fname, int ysize, int flags)   /* text_to_attr (Prefs.c:77-83) */
{
    snprintf(name, EDAP_NAMELEN, "%s", fname ? fname : "");
    edap_put16(attr, ysize);
    attr[2] = 0;                                              /* FS_NORMAL */
    attr[3] = (u8)flags;
}

void edap_screen(EdApPrefs *e, const EdApEnv *v)             /* info_screen (Prefs.c:86-93) */
{
    edap_put16(e->scrw, v->scrw);
    edap_put16(e->scrd, v->scrd);
    ed_put32(e->vmd, v->vmd);
}

void edap_geometry(EdApPrefs *e, const EdApEnv *v)           /* Prefs.c:284-291, the text font's width */
{
    int top = v->bar + 1;
    edap_put16(e->geo, 0);
    edap_put16(e->geo + 2, top);
    edap_put16(e->geo + 4, v->dxsize * 80);
    edap_put16(e->geo + 6, v->scrh - top);
}

void edap_defaults(EdApPrefs *e, const EdApEnv *v)           /* set_default_prefs (Prefs.c:116-136) */
{
    int i;
    memset(e, 0, sizeof *e);
    for (i = 0; i < 12; i++) edap_put16(e->pens + 2 * i, ed_defpens[i]);
    e->f[EF_AUTOIND] = 1;
    e->f[EF_TAB] = 8;
    ed_put32(e->modeid, 0x00029000);                          /* PAL_MONITOR_ID | HIRES_KEY (modeid.h:20, 46) */
    strcpy(e->sep, ed_defsep);                                /* bug 4: the default, not the last file's */
    ed_attr(e->sname, e->sattr, v->sfont, v->sysize, v->sflags);
    ed_attr(e->tname, e->tattr, v->dfont, v->dysize, v->dflags);
    edap_geometry(e, v);
    edap_screen(e, v);
}

/* ---- the CLI ------------------------------------------------------------------------------------ */

/* "Editor [file]" (JanoPrefs.c:624-626): the first argument is the file to edit, read or the program ends with
 * ERR_LOADFILE and RC 20 (RETURN_FAIL); there is no FROM, USE or SAVE: a word USE or SAVE is taken as the name of the
 * file. Read: the window opens on it (UniPrefs opens the page on that file). */
static char ed_cli_file[256];

static int ed_cli(const char *from, int save, char *msg, int msglen)
{
    const char *f = from ? from : save == 1 ? "SAVE" : save == 0 ? "USE" : NULL;
    EdApPrefs e;
    u8 *b = NULL;
    u32 l = 0;
    int ok;
    msg[0] = 0;
    if (!f) return -1;
    ok = io_load(f, &b, &l) && edap_parse(&e, b, l);
    free(b);
    if (!ok) {
#ifndef AP_NO_GUI
        snprintf(msg, msglen, "%s", cat_str("System/Tools/Editor.catalog", 61, "Unable to load requested file"));
#else
        snprintf(msg, msglen, "%s", "Unable to load requested file");   /* JanoEditor.cd:210, number 61 */
#endif
        return 20;
    }
    snprintf(ed_cli_file, sizeof ed_cli_file, "%s", f);
    return -1;
}

#ifndef AP_NO_GUI

/* ---- the settings in use ------------------------------------------------------------------------ */

static EdApPrefs ed, ed_snap;
static char ed_path[256];                    /* Path (Prefs.c:39): where Save writes */
static char ed_start[256];                   /* save_config's copy of Path (Utils.c:293-301): Last saved values */
static char wtitle[256];
static struct TextFont *tfont, *sfont;       /* prefs.txtfont, prefs.scrfont */
static int tfont_own, sfont_own;             /* opened here: closed when replaced */
static int ext[3];                           /* `extended' (JanoPrefs.c:101): the cycles show their info entry */
static int colidx;                           /* ColorIndex (JanoPrefs.c:103) */
static Page *pg;

static ULONG xget(Object *o, ULONG attr) { ULONG v = 0; if (o) get(o, attr, &v); return v; }

static struct Screen *active_screen(void)    /* IntuitionBase->ActiveScreen under LockIBase (Prefs.c:236-238) */
{
    ULONG lock = LockIBase(0);
    struct Screen *s = IntuitionBase->ActiveScreen;
    UnlockIBase(lock);
    return s;
}

static void env_of(EdApEnv *v, struct Screen *s)
{
    struct TextFont *df = GfxBase->DefaultFont, *sf = s ? s->RastPort.Font : df;
    memset(v, 0, sizeof *v);
    v->dfont = (const char *)df->tf_Message.mn_Node.ln_Name; v->dysize = df->tf_YSize; v->dxsize = df->tf_XSize;
    v->dflags = df->tf_Flags;
    v->sfont = (const char *)sf->tf_Message.mn_Node.ln_Name; v->sysize = sf->tf_YSize; v->sflags = sf->tf_Flags;
    if (s) {
        v->scrw = s->Width; v->scrh = s->Height; v->scrd = s->RastPort.BitMap->Depth; v->bar = s->BarHeight;
        v->vmd = GetVPModeID(&s->ViewPort);
    }
}

static void font_set(int scr, struct TextFont *f, int own)
{
    struct TextFont **cur = scr ? &sfont : &tfont;
    int *o = scr ? &sfont_own : &tfont_own;
    if (*cur && *o && *cur != f) CloseFont(*cur);
    *cur = f;
    *o = own;
    ed_attr(scr ? ed.sname : ed.tname, scr ? ed.sattr : ed.tattr, (const char *)f->tf_Message.mn_Node.ln_Name,
            f->tf_YSize, f->tf_Flags);
}

static struct TextFont *font_open(const char *name, int ysize, int style, int flags)
{
    struct TextAttr ta;
    if (!DiskfontBase) return NULL;
    ta.ta_Name = (STRPTR)name; ta.ta_YSize = ysize; ta.ta_Style = style; ta.ta_Flags = flags;
    return OpenDiskFont(&ta);
}

static void use_defaults(void)               /* set_default_prefs on the active screen (Prefs.c:257-259) */
{
    EdApEnv v;
    struct Screen *s = active_screen();
    env_of(&v, s);
    edap_defaults(&ed, &v);
    font_set(1, s->RastPort.Font, 0);
    font_set(0, GfxBase->DefaultFont, 0);
}

/* load_prefs (Prefs.c:190-262): read, the screen of the moment, the fonts opened; 1 = read. Not read: defaults
 * when `fallback' (start, Last saved values), else nothing changes (bug 5) */
static int ed_load(const char *path, int fallback, LONG *err)
{
    EdApPrefs e;
    u8 *b = NULL;
    u32 l = 0;
    int ok = io_load(path, &b, &l);
    struct Screen *s;
    struct TextFont *f;
    EdApEnv v;
    *err = ok ? 0 : IoErr();
    ok = ok && edap_parse(&e, b, l);
    free(b);
    if (!ok) {
        if (fallback) use_defaults();
        return 0;
    }
    ed = e;
    s = active_screen();
    env_of(&v, s);
    edap_screen(&ed, &v);
    f = ed.f[EF_USESCR] ? font_open(ed.sname, edap_get16(ed.sattr), ed.sattr[2], ed.sattr[3]) : NULL;
    font_set(1, f ? f : s->RastPort.Font, f != NULL);
    f = ed.f[EF_USETXT] ? font_open(ed.tname, edap_get16(ed.tattr), ed.tattr[2], ed.tattr[3]) : NULL;
    font_set(0, f ? f : GfxBase->DefaultFont, f != NULL);
    return 1;
}

/* ---- the page ----------------------------------------------------------------------------------- */

static Object *str_tab, *str_sep, *cyc_grp[3], *cyc_obj[3], *ck[4], *cyc_col, *pal[32];
static int npal;
static char info[3][40];                     /* StrInfo (JanoPrefs.c:104): "name/size", "WxHxD" */
static const char *lab_font[2][4], *lab_mode[5], *lab_col[13];

static void title_set(void)
{
    snprintf(wtitle, sizeof wtitle, "%s", ed_path);
    if (win) set(win, MUIA_Window_Title, (ULONG)wtitle);
}

static void report(const char *t)
{
    MUI_Request(app, win, 0, (STRPTR)"Editor", (STRPTR)"_OK", (STRPTR)"%s", (ULONG)t);
}

static void report_dos(const char *path, LONG code)
{
    char buf[300];
    if (!code || !Fault(code, (STRPTR)path, (STRPTR)buf, sizeof buf)) snprintf(buf, sizeof buf, "%s: %s", path,
        JTR(69, "Bad preference file format."));
    report(buf);
}

static void font_info(char *buf, struct TextFont *f)           /* Utils.c:67-77: name without ".font", '/', size */
{
    const char *n = (const char *)f->tf_Message.mn_Node.ln_Name;
    int l = (int)strlen(n) - 5;
    if (l < 0) l = 0;
    snprintf(buf, 40, "%.*s/%d", l, n, f->tf_YSize);
}

static Object *cyc_make(const char **lab, int active, int which);
HOOK(rebuild_func);
HOOKDEF(rebuild_hook, rebuild_func);

/* the cycle `which' (0 text font, 1 screen font, 2 screen mode) with the labels of the moment
 * (JanoPrefs.c:208-226, Utils.c:158-184); active = -1: as the settings say */
static void cyc_show(int which, int active)
{
    const char **lab;
    Object *o;
    if (which < 2) {
        int use = ed.f[which ? EF_USESCR : EF_USETXT];
        lab = ext[which] ? lab_font[which] : lab_font[which] + 1;
        if (active < 0) active = use || !ext[which] ? 0 : 1;
    } else {
        int up = ed.f[EF_USEPUB];
        lab = ext[2] ? lab_mode : lab_mode + 1;
        if (active < 0) active = up == 1 ? 0 : ext[2] + (up == 2 ? 0 : 1);
    }
    o = cyc_make(lab, active, which);
    if (!o) return;
    DoMethod(cyc_grp[which], MUIM_Group_InitChange);
    if (cyc_obj[which]) {
        DoMethod(cyc_grp[which], OM_REMMEMBER, (ULONG)cyc_obj[which]);
        MUI_DisposeObject(cyc_obj[which]);
    }
    DoMethod(cyc_grp[which], OM_ADDMEMBER, (ULONG)o);
    DoMethod(cyc_grp[which], MUIM_Group_ExitChange);
    cyc_obj[which] = o;
}

/* a cycle is rebuilt later, never inside its own notification */
static int rb_active[3];
HOOK(rebuild_func)
{
    int w = (int)args[0];
    (void)h; (void)o;
    cyc_show(w, rb_active[w]);
    return 0;
}

static void rebuild(int which, int active)
{
    rb_active[which] = active;
    DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 3, MUIM_CallHook, (ULONG)&rebuild_hook, which);
}

static void backdrop_ghost(void)             /* JanoPrefs.c:286-287, 449-454 */
{
    set(ck[0], MUIA_Disabled, ed.f[EF_USEPUB] == 0);
}

/* the gadgets show the settings (show_changes, Utils.c:141-198) */
static void show_all(void)
{
    char t[16];
    int i;
    snprintf(t, sizeof t, "%d", ed.f[EF_TAB]);
    nnset(str_tab, MUIA_String_Contents, (ULONG)t);
    nnset(str_sep, MUIA_String_Contents, (ULONG)ed.sep);
    ext[0] = ed.f[EF_USETXT] != 0;
    ext[1] = ed.f[EF_USESCR] != 0;
    ext[2] = ed.f[EF_USEPUB] == 1;
    if (ext[0]) font_info(info[0], tfont);
    if (ext[1]) font_info(info[1], sfont);
    if (ext[2]) {                            /* scr_info of the window's screen (JanoPrefs.c:221) */
        struct Screen *s = (struct Screen *)xget(win, MUIA_Window_Screen);
        if (!s) s = active_screen();
        snprintf(info[2], 40, "%dx%dx%d", s->Width, s->Height, s->RastPort.BitMap->Depth);
    }
    for (i = 0; i < 3; i++) cyc_show(i, -1);
    for (i = 0; i < 4; i++) nnset(ck[i], MUIA_Selected, ed.f[EF_BACKDROP + i] != 0);
    backdrop_ghost();
}

/* the text of the two strings into the settings (close_prefwnd, JanoPrefs.c:349-353) */
static void collect(void)
{
    long t = atol((char *)xget(str_tab, MUIA_String_Contents));
    ed.f[EF_TAB] = (signed char)(t > 127 ? 127 : t);         /* bug 9 */
    snprintf(ed.sep, sizeof ed.sep, "%s", (char *)xget(str_sep, MUIA_String_Contents));
}

static int ed_changed(void)
{
    collect();
    return memcmp(&ed, &ed_snap, sizeof ed) != 0;
}

/* a font chosen with the ASL requester (change_fonts, Prefs.c:315-346): fixed width only for the text font */
static struct TextFont *ask_font(int scr)
{
    struct FontRequester *fr;
    struct TextFont *nf = NULL;
    if (!(fr = MUI_AllocAslRequestTags(ASL_FontRequest, ASLFO_FixedWidthOnly, !scr,
                                       ASLFO_InitialName, (ULONG)(scr ? ed.sname : ed.tname),
                                       ASLFO_InitialSize, edap_get16(scr ? ed.sattr : ed.tattr), TAG_DONE)))
        return NULL;
    set(app, MUIA_Application_Sleep, TRUE);
    if (MUI_AslRequestTags(fr, ASLFO_Window, (ULONG)_window(cyc_grp[0]), TAG_DONE)) {
        nf = DiskfontBase ? OpenDiskFont(&fr->fo_Attr) : NULL;
        if (!nf) report(JTR(67, "Can't open desired font!"));
    }
    set(app, MUIA_Application_Sleep, FALSE);
    MUI_FreeAslRequest(fr);
    return nf;
}

/* handle_pref_gadget cases 2, 3, 4 (JanoPrefs.c:375-455) */
HOOK(cyc_func)
{
    int w = (int)args[0], code = (int)args[1] - ext[w], prev;
    struct TextFont *nf;
    (void)h; (void)o;
    if (w < 2) {
        signed char *u = &ed.f[w ? EF_USESCR : EF_USETXT];
        prev = *u ? 0 : ext[w];
        if (code <= 0) {
            if (code == -1) {                /* the font of the info entry again (get_old_font, Utils.c:89-105) */
                char name[60];
                const char *sl = strchr(info[w], '/');
                if (sl) snprintf(name, sizeof name, "%.*s.font", (int)(sl - info[w]), info[w]);
                nf = sl ? font_open(name, atoi(sl + 1), FS_NORMAL, FPF_DISKFONT) : NULL;
                if (!nf) { report(JTR(67, "Can't open desired font!")); rebuild(w, prev); return 0; }
                *u = 1;
                font_set(w, nf, 1);
            } else {                         /* Use Default: the system font, the parent screen's font */
                *u = 0;
                font_set(w, w ? active_screen()->RastPort.Font : GfxBase->DefaultFont, 0);
            }
            return 0;
        }
        if ((nf = ask_font(w)) != NULL) {   /* Choose one... */
            font_set(w, nf, 1);
            font_info(info[w], nf);
            ext[w] = 1;
            *u = 1;
            rebuild(w, 0);
        } else rebuild(w, prev);             /* bug 8: back to the entry of before */
        return 0;
    }
    {
        static const signed char useit[4] = { 1, 2, 0, 1 };   /* JanoPrefs.c:367 */
        int up = ed.f[EF_USEPUB];
        prev = up == 1 ? 0 : ext[2] + (up == 2 ? 0 : 1);
        if (code <= 1) ed.f[EF_USEPUB] = useit[code + 1];
        else {                               /* change_screen_mode (Prefs.c:353-384) */
            struct ScreenModeRequester *sm = MUI_AllocAslRequestTags(ASL_ScreenModeRequest,
                ASLSM_DoWidth, FALSE, ASLSM_DoHeight, FALSE, ASLSM_DoAutoScroll, FALSE, ASLSM_DoOverscanType, FALSE,
                ASLSM_DoDepth, TRUE, ASLSM_InitialDisplayID, ed_be32(ed.modeid), TAG_DONE);
            int ok = 0;
            if (sm) {
                set(app, MUIA_Application_Sleep, TRUE);
                if (MUI_AslRequestTags(sm, ASLSM_Window, (ULONG)_window(cyc_grp[2]), TAG_DONE)) {
                    ed.f[EF_DEPTH] = (signed char)sm->sm_DisplayDepth;
                    ed_put32(ed.modeid, sm->sm_DisplayID);
                    snprintf(info[2], 40, "%ldx%ldx%ld", (long)sm->sm_DisplayWidth, (long)sm->sm_DisplayHeight,
                             (long)sm->sm_DisplayDepth);
                    ed.f[EF_USEPUB] = 1;
                    ext[2] = 1;
                    ok = 1;
                }
                set(app, MUIA_Application_Sleep, FALSE);
                MUI_FreeAslRequest(sm);
            }
            rebuild(2, ok ? 0 : prev);       /* bug 8 */
        }
        backdrop_ghost();
    }
    return 0;
}
HOOKDEF(cyc_hook, cyc_func);

static Object *cyc_make(const char **lab, int active, int which)
{
    Object *o = CycleObject, MUIA_Cycle_Entries, (ULONG)lab, MUIA_Cycle_Active, active, MUIA_CycleChain, 1, End;
    if (o) DoMethod(o, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
                    (ULONG)&cyc_hook, which, MUIV_TriggerValue);
    return o;
}

HOOK(ck_func)                                /* the check boxes (JanoPrefs.c:456-459) */
{
    (void)h; (void)o;
    ed.f[EF_BACKDROP + (int)args[0]] = args[1] != 0;
    return 0;
}
HOOKDEF(ck_hook, ck_func);

HOOK(col_func)                               /* the colour cycle (JanoPrefs.c:468-469) */
{
    (void)h; (void)o;
    colidx = (int)args[0];
    return 0;
}
HOOKDEF(col_hook, col_func);

/* the palette (JanoPrefs.c:470-477): a pen other than the one in use is stored as -pen - 1; the one in use is
 * the stored value resolved as SampleEd.c:114-115 does (<= 0: -v - 1, else the screen's DrawInfo pen) */
HOOK(pal_func)
{
    int i = (int)args[0], k, v = edap_get16(ed.pens + 2 * colidx), cur = v <= 0 ? -v - 1 : -1;
    (void)h; (void)o;
    if (!args[1]) return 0;
    for (k = 0; k < npal; k++) if (k != i) nnset(pal[k], MUIA_Selected, FALSE);
    if (v > 0) {
        struct Screen *s = (struct Screen *)xget(win, MUIA_Window_Screen);
        struct DrawInfo *dri = s ? GetScreenDrawInfo(s) : NULL;
        if (dri) { if (v < dri->dri_NumPens) cur = dri->dri_Pens[v]; FreeScreenDrawInfo(s, dri); }
    }
    if (cur != i) edap_put16(ed.pens + 2 * colidx, -i - 1);
    return 0;
}
HOOKDEF(pal_hook, pal_func);

static Object *page(Page *p)
{
    static const LONG fid[4] = { 0, 15, 16, 0 }, mid[3] = { 17, 15, 16 };
    static const char *const fdef[3] = { "Use Default", "Choose one...", NULL };
    static const char *const cdef[12] = { "Background", "Standard text", "Selected fill text", "Selected text",
        "Margin background", "Margin text", "Panel shine", "Panel shade", "Panel back", "Panel text", "Panel glyph",
        "Active panel" };
    static const char *const ckdef[4] = { "Backdrop", "Left margin", "Auto indent", "Extended numeric pad" };
    Object *left, *right, *palg;
    struct Screen *s;
    int i, depth = 2;
    pg = p;
    p->wintitle = wtitle;
    if (!DiskfontBase) DiskfontBase = OpenLibrary((STRPTR)"diskfont.library", 0);   /* JanoPrefs.c:611 */
    /* the cycles' texts (Prefs_Strings.c:21-31): [info] Use Default, Choose one... / [info] Clone parent, Use
     * Default, Choose one... */
    for (i = 0; i < 2; i++) {
        lab_font[i][0] = info[i];
        lab_font[i][1] = TR(fid[1], fdef[0]);
        lab_font[i][2] = TR(fid[2], fdef[1]);
        lab_font[i][3] = NULL;
    }
    lab_mode[0] = info[2];
    for (i = 0; i < 3; i++) lab_mode[i + 1] = TR(mid[i], i ? fdef[i - 1] : "Clone parent");
    lab_mode[4] = NULL;
    for (i = 0; i < 12; i++) lab_col[i] = TR(18 + i, cdef[i]);
    lab_col[12] = NULL;
    str_tab = StringObject, StringFrame, MUIA_String_Accept, (ULONG)"0123456789", MUIA_String_MaxLen, 11,
        MUIA_CycleChain, 1, End;
    str_sep = StringObject, StringFrame, MUIA_String_MaxLen, EDAP_SEPLEN, MUIA_CycleChain, 1, End;
    for (i = 0; i < 3; i++) { cyc_grp[i] = HGroup, End; cyc_obj[i] = NULL; }
    left = ColGroup(2),
        Child, Label2(TR(3, "Tabulation:")), Child, str_tab,
        Child, Label2(TR(4, "Separators:")), Child, str_sep,
        Child, Label1(TR(5, "Text font:")), Child, cyc_grp[0],
        Child, Label1(TR(6, "Screen font:")), Child, cyc_grp[1],
        Child, Label1(TR(7, "Screen mode:")), Child, cyc_grp[2],
        End;
    right = ColGroup(2), End;
    for (i = 0; i < 4; i++) {
        ck[i] = MUI_MakeObject(MUIO_Checkmark, NULL);
        DoMethod(right, OM_ADDMEMBER, (ULONG)ck[i]);
        DoMethod(right, OM_ADDMEMBER, (ULONG)HGroup, Child, LLabel1(TR(8 + i, ckdef[i])), Child, HSpace(0), End);
        DoMethod(ck[i], MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
                 (ULONG)&ck_hook, i, MUIV_TriggerValue);
    }
    /* the palette: as many pens as the screen has planes, 5 at most (JanoPrefs.c:318-322) */
    if ((s = LockPubScreen(NULL)) != NULL) { depth = s->RastPort.BitMap->Depth; UnlockPubScreen(NULL, s); }
    npal = 1 << (depth > 5 ? 5 : depth < 1 ? 1 : depth);
    palg = HGroup, MUIA_Group_Spacing, 0, End;
    for (i = 0; i < npal; i++) {
        static char spec[32][8];
        snprintf(spec[i], sizeof spec[i], "2:m%d", i);
        pal[i] = TextObject, ButtonFrame, MUIA_Background, (ULONG)spec[i], MUIA_InputMode, MUIV_InputMode_Toggle,
            MUIA_Selected, i == 1, MUIA_FixHeightTxt, (ULONG)"M", End;      /* GTPA_Color defaults to 1 */
        if (!pal[i]) continue;
        DoMethod(palg, OM_ADDMEMBER, (ULONG)pal[i]);
        DoMethod(pal[i], MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 4, MUIM_CallHook,
                 (ULONG)&pal_hook, i, MUIV_TriggerValue);
    }
    cyc_col = CycleObject, MUIA_Cycle_Entries, (ULONG)lab_col, MUIA_CycleChain, 1, End;
    if (cyc_col) DoMethod(cyc_col, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3,
                          MUIM_CallHook, (ULONG)&col_hook, MUIV_TriggerValue);
    colidx = 0;
    return VGroup,
        Child, HGroup, Child, left, Child, right, End,
        Child, HGroup, Child, cyc_col, Child, palg, End,
        End;
}

static void snap(void) { collect(); ed_snap = ed; }

/* start-up (JanoPrefs.c:624-631): the file of the command line, else JanoEditor.prefs found (Prefs.c:148-161) */
static void after(Page *p)
{
    LONG e;
    (void)p;
    if (!str_tab) return;
    if (ed_cli_file[0]) {
        snprintf(ed_path, sizeof ed_path, "%s", ed_cli_file);
        ed_cli_file[0] = 0;
    } else snprintf(ed_path, sizeof ed_path, "%s", io_exists(EDAP_FILE) ? EDAP_FILE : EDAP_ARC);
    ed_load(ed_path, 1, &e);
    snprintf(ed_start, sizeof ed_start, "%s", ed_path);
    show_all();
    snap();
    title_set();
}

/* save_prefs without a window (Prefs.c:283-291): left 0, top under the bar, 80 characters of the text font */
static int ed_write(const char *path)
{
    EdApEnv v;
    u8 *b;
    u32 l;
    BPTR fh;
    int ok;
    struct Screen *s = active_screen();
    collect();
    env_of(&v, s);
    v.dxsize = tfont ? tfont->tf_XSize : v.dxsize;
    edap_geometry(&ed, &v);
    if (!(b = edap_build(&ed, &l))) return 0;
    if (!(fh = Open((STRPTR)path, MODE_NEWFILE))) { free(b); return 0; }
    ok = Write(fh, b, l) == (LONG)l;
    if (!Close(fh)) ok = 0;
    free(b);
    return ok;
}

/* Save writes the file (JanoPrefs.c:460-463); Use writes nothing (464-465) */
static const char *write_ed(Page *p, int archive)
{
    if (!str_tab || !archive || (!p->shown && !ed_changed())) return NULL;
    if (!ed_write(ed_path)) {
        report_dos(ed_path, IoErr());        /* bug 6 */
        return "";
    }
    snap();
    return NULL;
}

static int pending(Page *p) { (void)p; return str_tab && ed_changed(); }

/* Project: Open..., Save as...; Edit: Default values, Last saved values (Prefs_Strings.c:48-62, JanoPrefs.c:510-521) */
static LONG fileop_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"), register char *path __asm("a1"))
{
    LONG e;
    (void)p;
    switch ((int)(LONG)h->h_Data) {
    case 0:                                  /* load_pref (Utils.c:228-258) */
        collect();
        if (!ed_load(path, 0, &e)) { report_dos(path, e); return 1; }
        snprintf(ed_path, sizeof ed_path, "%s", path);
        break;
    case 1:                                  /* save_pref_as (Utils.c:261-277); bug 7: the Save geometry */
        snprintf(ed_path, sizeof ed_path, "%s", path);
        if (!ed_write(ed_path)) { report_dos(ed_path, IoErr()); return 1; }
        title_set();
        return 0;
    case 2:                                  /* default_prefs (Utils.c:280-287) */
        use_defaults();
        break;
    case 3:                                  /* restore_config (Utils.c:304-322) */
        if (ed_load(ed_start, 1, &e)) snprintf(ed_path, sizeof ed_path, "%s", ed_start);
        break;
    default:
        return 1;
    }
    show_all();
    title_set();
    return 0;
}
static struct Hook fileop_hook[4];

static void ex(void)
{
    if (tfont && tfont_own) CloseFont(tfont);
    if (sfont && sfont_own) CloseFont(sfont);
    tfont = sfont = NULL;
    tfont_own = sfont_own = 0;
    if (DiskfontBase) { CloseLibrary(DiskfontBase); DiskfontBase = NULL; }
    str_tab = str_sep = cyc_col = NULL;
    memset(cyc_grp, 0, sizeof cyc_grp);
    memset(cyc_obj, 0, sizeof cyc_obj);
    pg = NULL;
}

static Object *page_fo(Page *p)
{
    Object *o = page(p);
    int i;
    for (i = 0; i < 4; i++) {                /* set here: the host ghosts its menus by them when the page shows */
        fileop_hook[i].h_Entry = (APTR)fileop_func;
        fileop_hook[i].h_Data = (APTR)(LONG)i;
        p->fileop[i] = &fileop_hook[i];
    }
    p->pending = pending;
    return o;
}

#endif

static const Module mod = {
    .name = "Editor_Apollo", .title = "Editor", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/Editor",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page_fo), .wintitle = "Editor", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_ed),
    .mflags = MF_EXT | MF_NOICON, .cli = ed_cli,
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Editor (no $VER; JanoEditor 1.1 file format)",
        "The settings of JanoEditor, the ApolloOS text editor: tabs, separators, fonts, screen, colours "
        "(JanoEditor.prefs, ENVARC: or the current drawer).",
        "ApolloOS")
AP_MODULE(mod, Editor_Apollo, "0.1 (25.11.2026)")

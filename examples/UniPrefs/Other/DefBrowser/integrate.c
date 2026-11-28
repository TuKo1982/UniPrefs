/* integrate.c - writes the chosen browser into the system configuration.
 *
 * OpenURL (the browser itself): the chosen entry goes first and is the only
 * enabled one, so OpenURL neither launches nor talks to another browser.
 * DefIcons (ENV[ARC]:Sys/def_HTML.info) and MIME.prefs (text/html) are
 * pointed once at the launcher C:OpenBrowser, which asks OpenURL: later
 * changes only touch OpenURL. Menus of the distribution (ToolsDaemon in S:)
 * are not ours to rewrite: they call C:OpenBrowser by hand.
 *
 * Before its first change of a file, DefBrowser copies it to
 * ENVARC:DefBrowser/Backup/<n> and lists it in ENVARC:DefBrowser/Backup/Index;
 * integ_restore() puts them back and removes the backup.
 */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/var.h>
#include <workbench/workbench.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/icon.h>
#include <proto/openurl.h>
#include <string.h>
#include <stdio.h>
#include "integrate.h"
#include "textfix.h"
#include "debug.h"

#define BACKUP_DIR   "ENVARC:DefBrowser/Backup"
#define BACKUP_INDEX "ENVARC:DefBrowser/Backup/Index"
#define MIME_CMD     LAUNCHER " %f PUBSCREEN %p"
#define LINE_MAX     1024
#define MAX_FILE     (256 * 1024)

struct Library *IconBase;

/* ---- small file helpers ---------------------------------------------- */

static char *read_file(const char *path, LONG *len)
{
    BPTR fh = Open((STRPTR)path, MODE_OLDFILE);
    char *buf = NULL;
    *len = 0;
    if (!fh) return NULL;
    if (Seek(fh, 0, OFFSET_END) >= 0) {
        LONG size = Seek(fh, 0, OFFSET_BEGINNING);
        if (size >= 0 && size <= MAX_FILE && (buf = AllocVec(size + 1, MEMF_ANY))) {
            if (Read(fh, buf, size) == size) {
                buf[size] = 0;
                *len = size;
            } else {
                FreeVec(buf);
                buf = NULL;
            }
        }
    }
    Close(fh);
    return buf;
}

static BOOL write_file(const char *path, const char *buf, LONG len)
{
    BPTR fh = Open((STRPTR)path, MODE_NEWFILE);
    BOOL ok;
    if (!fh) return FALSE;
    ok = Write(fh, (APTR)buf, len) == len;
    if (!Close(fh)) ok = FALSE;
    return ok;
}

static BOOL copy_file(const char *from, const char *to)
{
    LONG len;
    char *buf = read_file(from, &len);
    BOOL ok;
    if (!buf) return FALSE;
    ok = write_file(to, buf, len);
    FreeVec(buf);
    return ok;
}

static void make_dir(const char *path)
{
    BPTR l = CreateDir((STRPTR)path);
    if (l) UnLock(l);
}

/* ---- backup ------------------------------------------------------------ */

static BOOL backup(const char *path)
{
    LONG len = 0;
    char *idx, *p;
    int n = 0;
    char name[64], line[300];
    BOOL ok;

    DS("backup", path);
    if (!file_exists(path)) return TRUE;          /* nothing to keep */
    make_dir("ENVARC:DefBrowser");
    make_dir(BACKUP_DIR);
    idx = read_file(BACKUP_INDEX, &len);
    if (idx) {
        for (p = idx; *p; ) {
            char *e = strchr(p, '\n');
            char *tab = strchr(p, '\t');
            if (!e) e = p + strlen(p);
            n++;
            if (tab && tab < e && (int)(e - tab - 1) == (int)strlen(path) &&
                tf_strnicmp(tab + 1, path, (int)strlen(path)) == 0) {
                FreeVec(idx);
                return TRUE;                      /* original already kept */
            }
            p = *e ? e + 1 : e;
        }
    }
    snprintf(name, sizeof name, BACKUP_DIR "/%d", n);
    DS("backup copy to", name);
    ok = copy_file(path, name);
    D("backup copied");
    if (ok) {
        int ll = snprintf(line, sizeof line, "%d\t%s\n", n, path);
        if (ll < 0 || ll >= (int)sizeof line) return FALSE;   /* path too long */
        char *nidx = AllocVec(len + ll + 1, MEMF_ANY);
        ok = FALSE;
        if (nidx) {
            if (idx) memcpy(nidx, idx, len);
            memcpy(nidx + len, line, ll);
            ok = write_file(BACKUP_INDEX, nidx, len + ll);
            D("backup index written");
            FreeVec(nidx);
        }
    }
    if (idx) FreeVec(idx);
    return ok;
}

/* copy with a few retries: Workbench or DefIcons may hold a file for a moment */
static BOOL copy_retry(const char *from, const char *to)
{
    int i;
    for (i = 0; i < 5; i++) {
        if (copy_file(from, to)) return TRUE;
        Delay(10);
    }
    return FALSE;
}

static void reload_openurl(ULONG mode)
{
    struct TagItem t[2];
    struct URL_Prefs *up;
    t[0].ti_Tag = URL_GetPrefs_Mode; t[0].ti_Data = mode;
    t[1].ti_Tag = TAG_DONE;
    if ((up = URL_GetPrefsA(t))) {
        t[0].ti_Tag = URL_SetPrefs_Save; t[0].ti_Data = FALSE;
        URL_SetPrefsA(up, t);
        URL_FreePrefsA(up, NULL);
    }
}

int integ_restore(int *failed)
{
    LONG len, klen = 0;
    char *idx = read_file(BACKUP_INDEX, &len), *p, *keep;
    int restored = 0, openurl_env = 0, openurl_arc = 0;
    *failed = 0;
    if (!idx) return -1;
    keep = AllocVec(len + 1, MEMF_ANY);       /* entries that could not be restored */
    if (!keep) { FreeVec(idx); return -1; }
    for (p = idx; *p; ) {
        char *e = strchr(p, '\n'), *tab = strchr(p, '\t');
        char from[64], to[260];
        BOOL ok = FALSE;
        if (!e) e = p + strlen(p);
        if (tab && tab < e && e - tab - 1 < (LONG)sizeof to - 8 && tab - p < 16) {
            int bl = (int)strlen(BACKUP_DIR "/");
            memcpy(from, BACKUP_DIR "/", bl);
            memcpy(from + bl, p, tab - p);          /* backup number */
            from[bl + (tab - p)] = 0;
            DS("restore from", from);
            memcpy(to, tab + 1, e - tab - 1);
            to[e - tab - 1] = 0;
            if (copy_retry(from, to)) {
                ok = TRUE;
                restored++;
                if (tf_strnicmp(to, "ENVARC:", 7) == 0) {
                    char env[260];
                    snprintf(env, sizeof env, "ENV:%s", to + 7);
                    copy_retry(from, env);
                    if (tf_strnicmp(to + 7, "OpenURL.prefs", -1) == 0) openurl_arc = 1;
                } else if (tf_strnicmp(to, "ENV:OpenURL.prefs", -1) == 0) {
                    openurl_env = 1;
                }
                DeleteFile((STRPTR)from);
            }
        }
        if (!ok && e > p) {
            memcpy(keep + klen, p, e - p);
            klen += e - p;
            keep[klen++] = '\n';
            (*failed)++;
        }
        p = *e ? e + 1 : e;
    }
    FreeVec(idx);
    if (klen) {
        write_file(BACKUP_INDEX, keep, klen);
    } else {
        DeleteFile((STRPTR)BACKUP_INDEX);
        DeleteFile((STRPTR)BACKUP_DIR);
        DeleteFile((STRPTR)"ENVARC:DefBrowser");   /* only goes if empty */
        DeleteVar((STRPTR)"DefBrowser/FileURL", GVF_GLOBAL_ONLY | GVF_SAVE_VAR);
    }
    FreeVec(keep);
    /* make the library use the restored prefs now */
    if (openurl_arc) reload_openurl(URL_GetPrefs_Mode_Envarc);
    else if (openurl_env) reload_openurl(URL_GetPrefs_Mode_Env);
    return restored;
}

/* ---- DefIcons ------------------------------------------------------------ */

static BOOL open_icon(void)
{
    if (!IconBase) IconBase = OpenLibrary((STRPTR)"icon.library", 37);
    return IconBase != NULL;
}

int integ_icon_status(char *what, int size)
{
    struct DiskObject *dob;
    int st = -1;
    what[0] = 0;
    if (!open_icon()) return -1;
    if ((dob = GetDiskObject((STRPTR)"ENV:Sys/def_HTML"))) {
        const char *t = dob->do_DefaultTool ? (const char *)dob->do_DefaultTool : "";
        strncpy(what, tf_filepart(t), size - 1);
        what[size - 1] = 0;
        st = tf_strnicmp(t, LAUNCHER, -1) == 0 ? 1 : 0;
        FreeDiskObject(dob);
    }
    return st;
}

static BOOL set_icon_tool(const char *name, char *failed, int size)
{
    struct DiskObject *dob;
    char info[128];
    BOOL ok = FALSE;
    snprintf(info, sizeof info, "%s.info", name);
    if (!file_exists(info)) return TRUE;
    if (!backup(info)) { strncpy(failed, BACKUP_DIR, size - 1); return FALSE; }
    DS("icon get", name);
    if ((dob = GetDiskObject((STRPTR)name))) {
        STRPTR old = dob->do_DefaultTool;
        if (old && tf_strnicmp((const char *)old, LAUNCHER, -1) == 0) {
            ok = TRUE;
        } else {
            dob->do_DefaultTool = (STRPTR)LAUNCHER;
            D("icon put");
            ok = PutDiskObject((STRPTR)name, dob);
            D("icon put done");
            dob->do_DefaultTool = old;
        }
        FreeDiskObject(dob);
    }
    if (!ok) strncpy(failed, info, size - 1);
    return ok;
}

BOOL integ_icon_apply(BOOL save, char *failed, int size)
{
    if (!open_icon()) return FALSE;
    if (save && !set_icon_tool("ENVARC:Sys/def_HTML", failed, size)) return FALSE;
    return set_icon_tool("ENV:Sys/def_HTML", failed, size);
}

/* ---- line-by-line text files (MIME.prefs) ------------------------------ */

typedef int (*linefix_fn)(const char *line, char *out, int outsz, const void *ctx);

/* Runs fix on every line. Returns lines changed (or that would change when
 * write is FALSE), -1 on error, -2 if the file is missing. */
static int fix_file(const char *path, linefix_fn fix, const void *ctx, BOOL write, LONG *already)
{
    LONG len;
    char *buf = read_file(path, &len), *out, *p, *o;
    static char line[LINE_MAX], fixed[LINE_MAX];
    int changed = 0;
    if (!buf) return -2;
    out = AllocVec(len * 2 + 4096, MEMF_ANY);
    if (!out) { FreeVec(buf); return -1; }
    o = out;
    for (p = buf; p < buf + len; ) {
        char *e = memchr(p, '\n', buf + len - p);
        int ll = e ? (int)(e - p) : (int)(buf + len - p);
        int rc = FIX_NONE;
        if (ll < LINE_MAX) {
            memcpy(line, p, ll);
            line[ll] = 0;
            rc = fix(line, fixed, LINE_MAX, ctx);
        }
        if (rc == FIX_CHANGED) {
            int fl = (int)strlen(fixed);
            memcpy(o, fixed, fl);
            o += fl;
            changed++;
        } else {
            if (rc == FIX_ALREADY && already) (*already)++;
            memcpy(o, p, ll);
            o += ll;
        }
        if (e) *o++ = '\n';
        p += ll + (e ? 1 : 0);
    }
    if (write && changed) {
        DS("fix_file write", path);
        if (!backup(path) || !write_file(path, out, o - out)) changed = -1;
    }
    FreeVec(out);
    FreeVec(buf);
    return changed;
}

static int mime_fix(const char *line, char *out, int outsz, const void *ctx)
{
    (void)ctx;
    return mime_fix_line(line, MIME_CMD, out, outsz);
}

/* Command field of the text/html line, for the status. */
static int mime_peek(const char *line, char *out, int outsz, const void *ctx)
{
    char *what = (char *)ctx;
    int rc = mime_fix_line(line, MIME_CMD, out, outsz);
    if (rc == FIX_CHANGED) {                    /* report the program in use */
        const char *f = line;
        int i, n = 0;
        for (i = 0; i < 3 && f; i++) { f = strchr(f, ','); if (f) f++; }
        if (f) {
            char prog[128];
            while (f[n] && f[n] != ' ' && f[n] != ',' && n < 127) { prog[n] = f[n]; n++; }
            prog[n] = 0;
            strncpy(what, tf_filepart(prog), 63);
        }
    }
    return rc;
}

int integ_mime_status(char *what, int size)
{
    char w[64];
    LONG already = 0;
    int n;
    w[0] = 0;
    n = fix_file("ENV:MIME.prefs", mime_peek, w, FALSE, &already);
    strncpy(what, w, size - 1);
    what[size - 1] = 0;
    if (n == -2) return -1;
    if (n > 0) return 0;
    return already ? 1 : -1;     /* no text/html line at all = missing */
}

BOOL integ_mime_apply(BOOL save, char *failed, int size)
{
    if (save && fix_file("ENVARC:MIME.prefs", mime_fix, NULL, TRUE, NULL) == -1) {
        strncpy(failed, "ENVARC:MIME.prefs", size - 1);
        return FALSE;
    }
    if (fix_file("ENV:MIME.prefs", mime_fix, NULL, TRUE, NULL) == -1) {
        strncpy(failed, "ENV:MIME.prefs", size - 1);
        return FALSE;
    }
    return TRUE;
}

/* ---- OpenURL -------------------------------------------------------------- */

static void set_str(char *dst, int size, const char *src)
{
    strncpy(dst, src, size - 1);
    dst[size - 1] = 0;
}

static void make_path(char *dst, const char *exe, const char *args)
{
    char tmp[PATH_LEN + 8];
    if (strchr(exe, ' ')) snprintf(tmp, sizeof tmp, "\"%s\" %s", exe, args);
    else snprintf(tmp, sizeof tmp, "%s %s", exe, args);
    set_str(dst, PATH_LEN, tmp);
}

/* arguments after the program in an OpenURL path, default "%u" quoted */
static const char *path_args(const char *p)
{
    while (*p == ' ') p++;
    if (*p == '"') { p++; while (*p && *p != '"') p++; if (*p) p++; }
    else while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
    return *p ? p : "\"%u\"";
}

BOOL integ_openurl_apply(struct Model *m, int r, BOOL save)
{
    struct URL_Prefs *p = m->prefs;
    struct Row *row = &m->rows[r];
    struct URL_BrowserNode *bn, *mine = NULL;
    struct TagItem t[2];
    char exe[EXE_LEN], args[PATH_LEN];
    BOOL ok;
    int i;

    if (!p) return FALSE;
    if (!backup(save ? "ENVARC:OpenURL.prefs" : "ENV:OpenURL.prefs")) return FALSE;

    /* repair the program path of every entry found elsewhere on disk */
    for (i = 0; i < m->nrows; i++) {
        struct Row *w = &m->rows[i];
        if (!w->node) continue;
        node_exe(w->node->ubn_Path, exe, sizeof exe);
        if (tf_strnicmp(exe, w->exe, -1) != 0) {
            set_str(args, sizeof args, path_args(w->node->ubn_Path));
            make_path(w->node->ubn_Path, w->exe, args);
        }
    }

    bn = row->node;
    if (!bn) {
        bn = mine = AllocVec(sizeof *bn, MEMF_CLEAR);
        if (!bn) return FALSE;
        set_str(bn->ubn_Name, NAME_LEN, row->name);
        make_path(bn->ubn_Path, row->exe, row->def >= 0 ? m->defs[row->def].args : "\"%u\"");
        AddTail((struct List *)&p->up_BrowserList, (struct Node *)bn);
    }
    if (row->def >= 0) {          /* measured values from the database */
        const struct BrowserDef *d = &m->defs[row->def];
        set_str(bn->ubn_Port, PORT_LEN, d->port);
        set_str(bn->ubn_ShowCmd, SHOWCMD_LEN, d->show);
        set_str(bn->ubn_ToFrontCmd, TOFRONTCMD_LEN, d->tofront);
        set_str(bn->ubn_OpenURLCmd, OPENURLCMD_LEN, d->open);
        set_str(bn->ubn_OpenURLWCmd, OPENURLWCMD_LEN, d->opennew);
    }
    Remove((struct Node *)bn);
    AddHead((struct List *)&p->up_BrowserList, (struct Node *)bn);

    {
        struct URL_BrowserNode *n;
        for (n = (struct URL_BrowserNode *)p->up_BrowserList.mlh_Head; n->ubn_Node.mln_Succ;
             n = (struct URL_BrowserNode *)n->ubn_Node.mln_Succ) {
            if (n == bn) n->ubn_Flags &= ~UNF_DISABLED;
            else n->ubn_Flags |= UNF_DISABLED;
        }
    }

    t[0].ti_Tag = URL_SetPrefs_Save; t[0].ti_Data = save;
    t[1].ti_Tag = TAG_DONE;
    D("openurl setprefs");
    ok = URL_SetPrefsA(p, t) != 0;
    D("openurl setprefs done");

    if (mine) {
        Remove((struct Node *)mine);
        FreeVec(mine);
    }
    return ok;
}

BOOL integ_fileurl_apply(int style, BOOL save)
{
    const char *v = style == FILEURL_LOCALHOST ? "localhost" : style == FILEURL_PATH ? "path" : "triple";
    make_dir("ENV:DefBrowser");
    if (save) make_dir("ENVARC:DefBrowser");
    return SetVar((STRPTR)"DefBrowser/FileURL", (STRPTR)v, -1,
                  GVF_GLOBAL_ONLY | (save ? GVF_SAVE_VAR : 0)) != 0;
}

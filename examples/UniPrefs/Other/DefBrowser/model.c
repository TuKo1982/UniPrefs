/* model.c - finds the installed browsers and reads OpenURL's prefs. */
#include <exec/types.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/openurl.h>
#include <stdio.h>
#include <string.h>
#include "model.h"
#include "textfix.h"

#define ROOT_MAX 64
#define ROOT_LEN 32

BOOL file_exists(const char *path)
{
    struct Process *pr = (struct Process *)FindTask(NULL);
    APTR oldwin = pr->pr_WindowPtr;
    BOOL ok = FALSE;
    BPTR lock;
    pr->pr_WindowPtr = (APTR)-1;           /* no "insert volume" requesters */
    lock = Lock((STRPTR)path, SHARED_LOCK);
    if (lock) {
        struct FileInfoBlock *fib = AllocDosObject(DOS_FIB, NULL);
        if (fib) {
            if (Examine(lock, fib) && fib->fib_DirEntryType < 0) ok = TRUE;
            FreeDosObject(DOS_FIB, fib);
        }
        UnLock(lock);
    }
    pr->pr_WindowPtr = oldwin;
    return ok;
}

void node_exe(const char *p, char *exe, int size)
{
    int n = 0;
    while (*p == ' ') p++;
    if (*p == '"') {
        p++;
        while (*p && *p != '"' && n < size - 1) exe[n++] = *p++;
    } else {
        while (*p && *p != ' ' && *p != '\t' && n < size - 1) exe[n++] = *p++;
    }
    exe[n] = 0;
}

/* "DH1:" style names of the devices that have a disk in them. Volumes with
 * a handler are mounted; the device with the same handler port gives the
 * name used in installed paths (DH1: rather than Programs:). */
static int find_roots(char roots[][ROOT_LEN])
{
    struct DosList *dl;
    struct MsgPort *ports[ROOT_MAX];
    int n = 0, i;

    dl = LockDosList(LDF_VOLUMES | LDF_READ);
    for (dl = NextDosEntry(dl, LDF_VOLUMES); dl && n < ROOT_MAX; dl = NextDosEntry(dl, LDF_VOLUMES)) {
        if (!dl->dol_Task) continue;
        ports[n] = dl->dol_Task;
        {
            UBYTE *b = (UBYTE *)BADDR(dl->dol_Name);
            int l = b[0] < ROOT_LEN - 2 ? b[0] : ROOT_LEN - 2;
            memcpy(roots[n], b + 1, l);
            roots[n][l] = ':';
            roots[n][l + 1] = 0;
        }
        n++;
    }
    UnLockDosList(LDF_VOLUMES | LDF_READ);

    dl = LockDosList(LDF_DEVICES | LDF_READ);
    for (dl = NextDosEntry(dl, LDF_DEVICES); dl; dl = NextDosEntry(dl, LDF_DEVICES)) {
        if (!dl->dol_Task) continue;
        for (i = 0; i < n; i++) {
            if (ports[i] == dl->dol_Task) {
                UBYTE *b = (UBYTE *)BADDR(dl->dol_Name);
                int l = b[0] < ROOT_LEN - 2 ? b[0] : ROOT_LEN - 2;
                memcpy(roots[i], b + 1, l);
                roots[i][l] = ':';
                roots[i][l + 1] = 0;
                ports[i] = NULL;           /* one device per volume */
            }
        }
    }
    UnLockDosList(LDF_DEVICES | LDF_READ);

    /* then the assigns (Stuff:, Programs:...): a program kept under an
     * assign is found there once the copies on the devices are removed */
    dl = LockDosList(LDF_ASSIGNS | LDF_READ);
    for (dl = NextDosEntry(dl, LDF_ASSIGNS); dl && n < ROOT_MAX; dl = NextDosEntry(dl, LDF_ASSIGNS)) {
        UBYTE *b = (UBYTE *)BADDR(dl->dol_Name);
        int l = b[0] < ROOT_LEN - 2 ? b[0] : ROOT_LEN - 2;
        memcpy(roots[n], b + 1, l);
        roots[n][l] = ':';
        roots[n][l + 1] = 0;
        for (i = 0; i < n; i++)
            if (tf_strnicmp(roots[i], roots[n], -1) == 0) break;
        if (i == n) n++;
    }
    UnLockDosList(LDF_ASSIGNS | LDF_READ);
    return n;
}

static BOOL in_list(char lst[][EXE_LEN], int n, const char *exe)
{
    int i;
    for (i = 0; i < n; i++)
        if (tf_strnicmp(lst[i], exe, -1) == 0) return TRUE;
    return FALSE;
}

static void list_drop(char lst[][EXE_LEN], int *n, const char *exe)
{
    int i;
    for (i = 0; i < *n; i++)
        if (tf_strnicmp(lst[i], exe, -1) == 0) {
            memmove(lst[i], lst[i + 1], (size_t)(*n - i - 1) * EXE_LEN);
            (*n)--;
            i--;
        }
}

static void list_add(char lst[][EXE_LEN], int *n, const char *exe)
{
    if (*n < LST_MAX && !in_list(lst, *n, exe) && strlen(exe) < EXE_LEN) strcpy(lst[(*n)++], exe);
}

/* ENV:DefBrowser/Browsers: one program per line, "+" added, "-" removed */
void model_load_list(struct Model *m)
{
    static char buf[LST_MAX * 2 * (EXE_LEN + 2)];
    char *p;
    LONG len;
    m->nplus = m->nminus = 0;
    len = GetVar((STRPTR)LIST_VAR, (STRPTR)buf, sizeof buf, GVF_GLOBAL_ONLY | GVF_BINARY_VAR);
    if (len <= 0) return;
    buf[len < (LONG)sizeof buf ? len : (LONG)sizeof buf - 1] = 0;
    for (p = buf; *p; ) {
        char *e = strchr(p, '\n');
        if (e) *e = 0;
        if (p[0] == '+' && p[1]) list_add(m->plus, &m->nplus, p + 1);
        else if (p[0] == '-' && p[1]) list_add(m->minus, &m->nminus, p + 1);
        if (!e) break;
        p = e + 1;
    }
}

BOOL model_save_list(const struct Model *m, BOOL save)
{
    static char buf[LST_MAX * 2 * (EXE_LEN + 2)];
    int i, n = 0;
    ULONG fl = GVF_GLOBAL_ONLY | (save ? GVF_SAVE_VAR : 0);
    for (i = 0; i < m->nplus; i++) n += snprintf(buf + n, sizeof buf - n, "+%s\n", m->plus[i]);
    for (i = 0; i < m->nminus; i++) n += snprintf(buf + n, sizeof buf - n, "-%s\n", m->minus[i]);
    if (n == 0) {
        DeleteVar((STRPTR)LIST_VAR, fl);
        return TRUE;
    }
    return SetVar((STRPTR)LIST_VAR, (STRPTR)buf, n, fl | GVF_BINARY_VAR) != 0;
}

void model_load_db(struct Model *m, const char *path)
{
    BPTR fh = Open((STRPTR)(path ? path : "PROGDIR:DefBrowser.db"), MODE_OLDFILE);
    m->ndefs = 0;
    if (fh) {
        LONG size = 32768, got;
        char *buf = AllocVec(size + 1, MEMF_ANY);
        if (buf) {
            got = Read(fh, buf, size);
            if (got > 0) {
                buf[got] = 0;
                m->ndefs = db_parse(buf, m->defs, BR_MAX);
            }
            FreeVec(buf);
        }
        Close(fh);
    }
    if (m->ndefs == 0)
        m->ndefs = db_parse(db_builtin, m->defs, BR_MAX);
}

/* Does exe's file part match one of the Find paths of def d? */
static BOOL def_matches_exe(const struct BrowserDef *d, const char *exe)
{
    const char *fp = tf_filepart(exe), *p = d->find;
    int fl = (int)strlen(fp);
    while (*p) {
        const char *e = strchr(p, '|');
        int len = e ? (int)(e - p) : (int)strlen(p);
        const char *q = p + len, *cfp = p;
        const char *t;
        for (t = p; t < q; t++)
            if (*t == ':' || *t == '/') cfp = t + 1;
        if ((int)(q - cfp) == fl && fl > 0 && tf_strnicmp(cfp, fp, fl) == 0) return TRUE;
        if (!e) break;
        p = e + 1;
    }
    return FALSE;
}

static BOOL search_def(const struct Model *m, const struct BrowserDef *d,
                       char roots[][ROOT_LEN], int nroots, char *out, int size)
{
    int r;
    for (r = 0; r < nroots; r++) {
        const char *p = d->find;
        while (*p) {
            const char *e = strchr(p, '|');
            int len = e ? (int)(e - p) : (int)strlen(p);
            int rl = (int)strlen(roots[r]);
            if (rl + len < size) {
                memcpy(out, roots[r], rl);
                memcpy(out + rl, p, len);
                out[rl + len] = 0;
                if (!in_list((char (*)[EXE_LEN])m->minus, m->nminus, out) && file_exists(out))
                    return TRUE;
            }
            if (!e) break;
            p = e + 1;
        }
    }
    out[0] = 0;
    return FALSE;
}

/* is exe already the program of a row? */
static BOOL used_exe(const struct Model *m, const char *exe)
{
    int i;
    for (i = 0; i < m->nrows; i++)
        if (tf_strnicmp(m->rows[i].exe, exe, -1) == 0) return TRUE;
    return FALSE;
}

void model_free(struct Model *m)
{
    if (m->prefs) URL_FreePrefsA(m->prefs, NULL);
    m->prefs = NULL;
    m->nrows = 0;
}

BOOL model_scan(struct Model *m)
{
    static char roots[ROOT_MAX][ROOT_LEN];
    struct TagItem tags[2];
    struct URL_BrowserNode *bn;
    int nroots, i;
    char exe[EXE_LEN];

    model_free(m);
    if (OpenURLBase) {
        tags[0].ti_Tag = URL_GetPrefs_Mode; tags[0].ti_Data = URL_GetPrefs_Mode_InUse;
        tags[1].ti_Tag = TAG_DONE;
        m->prefs = URL_GetPrefsA(tags);
        if (m->prefs && m->prefs->up_Version != PREFS_VERSION) {
            URL_FreePrefsA(m->prefs, NULL);
            m->prefs = NULL;
        }
    }

    nroots = find_roots(roots);

    /* known browsers: an existing OpenURL entry wins, else search the disks */
    for (i = 0; i < m->ndefs && m->nrows < ROW_MAX; i++) {
        const struct BrowserDef *d = &m->defs[i];
        struct Row *row = &m->rows[m->nrows];
        memset(row, 0, sizeof *row);
        row->def = i;
        strcpy(row->name, d->name);
        {                                   /* added by hand: wins */
            int k;
            for (k = 0; k < m->nplus && !row->exe[0]; k++)
                if (def_matches_exe(d, m->plus[k]) && !used_exe(m, m->plus[k]) && file_exists(m->plus[k]))
                    strcpy(row->exe, m->plus[k]);
        }
        if (m->prefs)
        for (bn = (struct URL_BrowserNode *)m->prefs->up_BrowserList.mlh_Head;
             bn->ubn_Node.mln_Succ; bn = (struct URL_BrowserNode *)bn->ubn_Node.mln_Succ) {
            node_exe(bn->ubn_Path, exe, sizeof exe);
            if (tf_strnicmp(bn->ubn_Name, d->name, -1) == 0 || def_matches_exe(d, exe)) {
                if (!row->node) row->node = bn;
                if (!row->exe[0] && !in_list(m->minus, m->nminus, exe) && file_exists(exe)) {
                    strcpy(row->exe, exe);
                    row->node = bn;
                }
            }
        }
        if (!row->exe[0]) search_def(m, d, roots, nroots, row->exe, EXE_LEN);
        if (row->exe[0]) m->nrows++;
    }

    /* programs added by hand that are not in the database */
    for (i = 0; i < m->nplus && m->nrows < ROW_MAX; i++) {
        struct Row *row;
        if (used_exe(m, m->plus[i]) || !file_exists(m->plus[i])) continue;
        row = &m->rows[m->nrows++];
        memset(row, 0, sizeof *row);
        row->def = -1;
        strncpy(row->name, tf_filepart(m->plus[i]), BR_NAME_LEN - 1);
        strcpy(row->exe, m->plus[i]);
        if (m->prefs)
            for (bn = (struct URL_BrowserNode *)m->prefs->up_BrowserList.mlh_Head;
                 bn->ubn_Node.mln_Succ; bn = (struct URL_BrowserNode *)bn->ubn_Node.mln_Succ) {
                node_exe(bn->ubn_Path, exe, sizeof exe);
                if (tf_strnicmp(exe, row->exe, -1) == 0) { row->node = bn; break; }
            }
    }

    if (!m->prefs) return FALSE;

    /* OpenURL entries we do not know but whose program exists */
    for (bn = (struct URL_BrowserNode *)m->prefs->up_BrowserList.mlh_Head;
         bn->ubn_Node.mln_Succ && m->nrows < ROW_MAX;
         bn = (struct URL_BrowserNode *)bn->ubn_Node.mln_Succ) {
        BOOL used = FALSE;
        for (i = 0; i < m->nrows; i++)
            if (m->rows[i].node == bn) used = TRUE;
        if (used) continue;
        node_exe(bn->ubn_Path, exe, sizeof exe);
        if (in_list(m->minus, m->nminus, exe) || !file_exists(exe)) continue;
        {
            struct Row *row = &m->rows[m->nrows++];
            memset(row, 0, sizeof *row);
            row->def = -1;
            row->node = bn;
            strncpy(row->name, bn->ubn_Name, BR_NAME_LEN - 1);
            strcpy(row->exe, exe);
        }
    }

    /* OpenURL uses the first enabled entry */
    for (bn = (struct URL_BrowserNode *)m->prefs->up_BrowserList.mlh_Head;
         bn->ubn_Node.mln_Succ; bn = (struct URL_BrowserNode *)bn->ubn_Node.mln_Succ) {
        if (bn->ubn_Flags & UNF_DISABLED) continue;
        for (i = 0; i < m->nrows; i++)
            if (m->rows[i].node == bn) m->rows[i].isdefault = TRUE;
        break;
    }
    return TRUE;
}

int model_add_manual(struct Model *m, const char *exe)
{
    int i;
    struct Row *row;
    int def = -1;
    if (strlen(exe) >= EXE_LEN) return -1;
    list_drop(m->minus, &m->nminus, exe);
    list_add(m->plus, &m->nplus, exe);
    for (i = 0; i < m->nrows; i++)
        if (tf_strnicmp(m->rows[i].exe, exe, -1) == 0) return i;
    for (i = 0; i < m->ndefs; i++)
        if (def_matches_exe(&m->defs[i], exe)) { def = i; break; }
    /* the same browser found elsewhere: this program replaces it */
    if (def >= 0)
        for (i = 0; i < m->nrows; i++)
            if (m->rows[i].def == def) {
                strcpy(m->rows[i].exe, exe);
                return i;
            }
    if (m->nrows >= ROW_MAX) return -1;
    row = &m->rows[m->nrows];
    memset(row, 0, sizeof *row);
    row->def = def;
    strncpy(row->name, def >= 0 ? m->defs[def].name : tf_filepart(exe), BR_NAME_LEN - 1);
    strcpy(row->exe, exe);
    return m->nrows++;
}

void model_remove_row(struct Model *m, int r)
{
    if (r < 0 || r >= m->nrows) return;
    list_drop(m->plus, &m->nplus, m->rows[r].exe);
    list_add(m->minus, &m->nminus, m->rows[r].exe);
}

int model_default_row(const struct Model *m)
{
    int i;
    for (i = 0; i < m->nrows; i++)
        if (m->rows[i].isdefault) return i;
    return -1;
}

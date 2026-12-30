/* DefBrowser - the default web browser: the page of DefBrowser 1.4, its own
 * sources underneath (modules/DefBrowser: the browser list, OpenURL,
 * DefIcons, MIME, the backups) and its catalog DefBrowser.catalog. Cleaning is
 * done by C:OpenBrowser 1.1's CLEAN (1.3 for the settings), as DefBrowser 1.6 does it
 * by its numbers (locale.c). Save/Use make the chosen browser the default,
 * as DefBrowser does, when something was changed on the page (MK_ACTION).
 */
/* DefBrowser itself: in SYS:Prefs/Network with the other network editors (user 05.12.2026), or in SYS:Prefs
 * where it was installed before; db_where() picks the one that exists when the module is loaded */
#define DB_EDITOR      "SYS:Prefs/Network/DefBrowser"
#define DB_EDITOR_OLD  "SYS:Prefs/DefBrowser"
static void db_where(void) __attribute__((unused));   /* called by AP_MODULE only in the Amiga build */
#define AP_START() db_where()
#include "kit.h"

#ifndef AP_NO_GUI
#include <dos/dostags.h>
#include "model.h"
#include "integrate.h"
#include "locale.h"

/* modules/DefBrowser/bases.c (its names are macros here) */
int db_bases(void *intui, void *util, void *gfx, void *mui);
void db_bases_close(void);

#define TEST_URL "http://aminet.net/"
#define CLEAN_OUT  "T:DefBrowser.clean"
#define OB_VER     "$VER: OpenBrowser "

static struct Model model;
static Object *list, *c_icons, *c_mime, *t_icons, *t_mime;
static char st_icons[96], st_mime[96];
static int loaded, have_openurl, start_row = -2, touched;
static char start_exe[EXE_LEN];         /* the browser chosen at the start (rows can move on Rescan) */

/* ---- the list ------------------------------------------------------------ */

static LONG disp_func(register struct Hook *h __asm("a0"), register char **array __asm("a2"),
                      register struct Row *r __asm("a1"))
{
    (void)h;
    if (!r) {
        array[0] = (char *)S(MSG_COL_BROWSER);
        array[1] = (char *)S(MSG_COL_PROGRAM);
        array[2] = (char *)S(MSG_COL_STATE);
    } else {
        array[0] = r->name;
        array[1] = r->exe;
        array[2] = (char *)(r->isdefault ? S(MSG_DEFAULT) : "");
    }
    return 0;
}
static struct Hook disp_hook = { { NULL, NULL }, (APTR)disp_func, NULL, NULL };

static void fill_list(int active)
{
    int i;
    set(list, MUIA_List_Quiet, TRUE);
    DoMethod(list, MUIM_List_Clear);
    for (i = 0; i < model.nrows; i++)
        DoMethod(list, MUIM_List_InsertSingle, (ULONG)&model.rows[i], MUIV_List_Insert_Bottom);
    set(list, MUIA_List_Quiet, FALSE);
    nnset(list, MUIA_List_Active, active >= 0 ? active : MUIV_List_Active_Off);
}

static void status_line(Object *cm, Object *txt, char *buf, int st, const char *what)
{
    if (st == 1) strcpy(buf, S(MSG_ST_OK));
    else if (st == 0) snprintf(buf, 96, S(MSG_ST_OPENS_WITH), what);
    else strcpy(buf, S(MSG_ST_MISSING));
    set(txt, MUIA_Text_Contents, (ULONG)buf);
    set(cm, MUIA_Disabled, st != 0);
}

static void refresh_status(void)
{
    char what[64];
    status_line(c_icons, t_icons, st_icons, integ_icon_status(what, sizeof what), what);
    status_line(c_mime, t_mime, st_mime, integ_mime_status(what, sizeof what), what);
}

static void rescan(void)
{
    model_scan(&model);
    fill_list(model_default_row(&model));
    refresh_status();
}

/* ---- requesters, in DefBrowser's words ----------------------------------- */

static LONG request(const char *gadgets, const char *fmt, ...)
{
    return MUI_RequestA(app, win, 0, (STRPTR)S(MSG_WINDOW_TITLE), (STRPTR)gadgets, (STRPTR)fmt, (APTR)(&fmt + 1));
}

static LONG active_row(int quiet)
{
    LONG a = MUIV_List_Active_Off;
    get(list, MUIA_List_Active, &a);
    if (a < 0 || a >= model.nrows) {
        if (!quiet) request(S(MSG_OK), "%s", S(MSG_ERR_NOSELECT));
        return -1;
    }
    return a;
}

/* ---- the buttons ----------------------------------------------------------- */

HOOK(add_func)                           /* Add...: a program chosen by hand */
{
    struct FileRequester *fr;
    (void)h; (void)o; (void)args;
    fr = MUI_AllocAslRequestTags(ASL_FileRequest, ASLFR_TitleText, (ULONG)S(MSG_ADD_TITLE),
                                 ASLFR_InitialDrawer, (ULONG)"SYS:", TAG_DONE);
    if (!fr) return 0;
    set(app, MUIA_Application_Sleep, TRUE);
    if (MUI_AslRequestTags(fr, ASLFR_Window, (ULONG)_window(win), TAG_DONE) && fr->fr_File[0]) {
        char path[EXE_LEN];
        snprintf(path, sizeof path, "%s", (char *)fr->fr_Drawer);
        if (AddPart((STRPTR)path, fr->fr_File, sizeof path)) {
            int r = model_add_manual(&model, path);
            if (r >= 0) {
                fill_list(r);
                refresh_status();
                touched = 1;
            }
        }
    }
    set(app, MUIA_Application_Sleep, FALSE);
    MUI_FreeAslRequest(fr);
    return 0;
}
HOOKDEF(add_hook, add_func);

HOOK(remove_func)                        /* Remove (1.3): the program off the list; the scan finds the next copy */
{
    LONG a = active_row(1);
    (void)h; (void)o; (void)args;
    if (a < 0) return 0;
    model_remove_row(&model, a);
    model_scan(&model);
    fill_list(a < model.nrows ? a : model.nrows - 1);
    refresh_status();
    touched = 1;
    return 0;
}
HOOKDEF(remove_hook, remove_func);

HOOK(test_func)                          /* Test: the selected program with a test page */
{
    LONG a = active_row(0);
    const struct Row *r;
    char cmd[EXE_LEN + 128], targs[96];
    const char *tpl, *q;
    int n = 0;
    BPTR in, out;
    (void)h; (void)o; (void)args;
    if (a < 0) return 0;
    r = &model.rows[a];
    tpl = r->def >= 0 ? model.defs[r->def].args : "\"%u\"";
    for (q = tpl; *q && n < (int)sizeof targs - 24; q++) {
        if (q[0] == '%' && q[1] == 'u') {
            strcpy(targs + n, TEST_URL);
            n += (int)strlen(TEST_URL);
            q++;
        } else
            targs[n++] = *q;
    }
    targs[n] = 0;
    snprintf(cmd, sizeof cmd, "\"%s\" %s", r->exe, targs);
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    out = Open((STRPTR)"NIL:", MODE_NEWFILE);
    if (SystemTags((STRPTR)cmd, SYS_Input, in, SYS_Output, out, SYS_Asynch, TRUE, NP_StackSize, 65536, TAG_DONE) == -1) {
        Close(in);
        Close(out);
    }
    return 0;
}
HOOKDEF(test_hook, test_func);

HOOK(rescan_func)
{
    (void)h; (void)o; (void)args;
    rescan();
    return 0;
}
HOOKDEF(rescan_hook, rescan_func);

HOOK(touch_func)                         /* a checkmark changed: Save/Use apply */
{
    (void)h; (void)o; (void)args;
    touched = 1;
    return 0;
}
HOOKDEF(touch_hook, touch_func);

/* ---- cleaning: C:OpenBrowser CLEAN, as DefBrowser 1.4 (its protocol: NUMBERS output, DRY) ----------- */

static char cl_cmd[3 * EXE_LEN + 160];
static char cl_out[4096];

static ULONG kbytes(ULONG b) { return (b + 1023) / 1024; }

static const struct BrowserDef *row_def(const struct Row *r)
{
    const struct BrowserDef *d = r->def >= 0 ? &model.defs[r->def] : NULL;
    int k;
    if (d)
        for (k = 0; k < CLEAN_DELETABLE; k++)
            if (d->clean[k][0]) return d;
    return NULL;
}

/* is C:OpenBrowser 1.1 or newer (it knows CLEAN)? An older one would take CLEAN for a page to show */
static int ob_ok(void)
{
    static char buf[65536 + 1];
    BPTR fh = Open((STRPTR)LAUNCHER, MODE_OLDFILE);
    LONG len, i, vl = (LONG)strlen(OB_VER);
    int ok = 0;
    if (!fh) return 0;
    len = Read(fh, buf, sizeof buf - 1);
    Close(fh);
    for (i = 0; i + vl + 3 < len && !ok; i++)
        if (buf[i] == '$' && !memcmp(buf + i, OB_VER, vl)) {
            const char *q = buf + i + vl;
            long maj = 0, min = 0;
            while (*q >= '0' && *q <= '9') maj = maj * 10 + (*q++ - '0');
            if (*q == '.') for (q++; *q >= '0' && *q <= '9'; q++) min = min * 10 + (*q - '0');
            ok = maj > 1 || (maj == 1 && min >= 1);
        }
    return ok;
}

static void add_word(const char *w)
{
    int n = (int)strlen(cl_cmd);
    snprintf(cl_cmd + n, sizeof cl_cmd - n, " %s", w);
}

/* " KEY "value"" with the AmigaDOS escapes *" and ** */
static void add_arg(const char *key, const char *val)
{
    int n;
    const char *q;
    add_word(key);
    n = (int)strlen(cl_cmd);
    if (n + 3 >= (int)sizeof cl_cmd) return;
    cl_cmd[n++] = ' ';
    cl_cmd[n++] = '"';
    for (q = val; *q && n < (int)sizeof cl_cmd - 4; q++) {
        if (*q == '\n') continue;
        if (*q == '"' || *q == '*') cl_cmd[n++] = '*';
        cl_cmd[n++] = *q;
    }
    cl_cmd[n++] = '"';
    cl_cmd[n] = 0;
}

/* the DefBrowser.db the user keeps beside the program, as DefBrowser 1.4 reads PROGDIR:DefBrowser.db: here
 * beside SYS:Prefs/Network/DefBrowser first (DefBrowser's drawer; SYS:Prefs before 05.12.2026), else beside UniPrefs;
 * its full name, NULL = none
 * (the built-in list) */
static const char *db_file(void)
{
    static char db[EXE_LEN];
    static const char *const at[] = { "SYS:Prefs/Network/DefBrowser.db", "SYS:Prefs/DefBrowser.db", "PROGDIR:DefBrowser.db" };
    int i;
    for (i = 0; i < 3; i++) {
        BPTR l = Lock((STRPTR)at[i], SHARED_LOCK);
        if (l) {
            int ok = NameFromLock(l, (STRPTR)db, sizeof db) != 0;
            UnLock(l);
            if (ok) return db;
        }
    }
    return NULL;
}

/* cl_cmd = "C:OpenBrowser CLEAN", with DB when there is such a DefBrowser.db (as DefBrowser does) */
static void clean_cmd_start(void)
{
    const char *db = db_file();
    strcpy(cl_cmd, LAUNCHER " CLEAN");
    if (db) add_arg("DB", db);
}

/* runs cl_cmd, its output into cl_out; its return code, -1 = OpenBrowser missing, too old or not started */
static LONG clean_exec(void)
{
    BPTR in, out, fh;
    LONG rc = -1, len;
    cl_out[0] = 0;
    if (!ob_ok()) return -1;
    in = Open((STRPTR)"NIL:", MODE_OLDFILE);
    out = Open((STRPTR)CLEAN_OUT, MODE_NEWFILE);
    if (in && out)
        rc = SystemTags((STRPTR)cl_cmd, SYS_Input, in, SYS_Output, out, NP_StackSize, 16384, TAG_DONE);
    if (in) Close(in);
    if (out) Close(out);
    if ((fh = Open((STRPTR)CLEAN_OUT, MODE_OLDFILE))) {
        len = Read(fh, cl_out, sizeof cl_out - 1);
        cl_out[len > 0 ? len : 0] = 0;
        Close(fh);
    }
    DeleteFile((STRPTR)CLEAN_OUT);
    return rc;
}

/* the NUMBERS line starting with word, NULL = none; what follows it */
static const char *out_line(const char *word)
{
    const char *q = cl_out;
    int wl = (int)strlen(word);
    while (*q) {
        if (!strncmp(q, word, wl) && (q[wl] == ' ' || q[wl] == '\n' || !q[wl])) return q + wl;
        if (!(q = strchr(q, '\n'))) break;
        q++;
    }
    return NULL;
}

static unsigned long num(const char **q)
{
    unsigned long v = 0;
    while (**q == ' ') (*q)++;
    while (**q >= '0' && **q <= '9') v = v * 10 + (unsigned long)(*(*q)++ - '0');
    return v;
}

/* Clean all (DefBrowser's CLEARALL): OpenBrowser CLEAN without a browser cleans them all; its own report */
static void clean_all(char *out, int size)
{
    LONG rc;
    clean_cmd_start();
    rc = clean_exec();
    snprintf(out, size, "%s", rc < 0 ? S(MSG_ERR_OPENBROWSER) : cl_out);
}

/* the Clean window of the selected browser, as DefBrowser's */
static const char *const kwords[CLEAN_DELETABLE] = { "CACHE", "COOKIES", "HISTORY", "PASSWORDS",
                                                     "DOWNLOADS", "LOGS", "OLDVERSIONS", "SETTINGS" };
static Object *cw, *cw_cm[CLEAN_DELETABLE];
static unsigned long cw_files[CLEAN_DELETABLE];
static int cw_row;

static void clean_close(void)
{
    if (!cw) return;
    set(cw, MUIA_Window_Open, FALSE);
    DoMethod(app, OM_REMMEMBER, (ULONG)cw);
    MUI_DisposeObject(cw);
    cw = NULL;
    set(app, MUIA_Application_Sleep, FALSE);
}

/* closes the Clean window, from the main loop */
HOOK(cleanclose_func)
{
    (void)h; (void)o; (void)args;
    clean_close();
    return 0;
}
HOOKDEF(cleanclose_hook, cleanclose_func);

HOOK(cleando_func)                       /* 1: Clean, 0: Cancel or the close gadget */
{
    ULONG mask = 0;
    int k, go = (int)args[0];
    const struct Row *r = &model.rows[cw_row];
    const struct BrowserDef *d = row_def(r);
    const char *q;
    LONG rc;
    (void)h; (void)o;
    for (k = 0; k < CLEAN_DELETABLE; k++) {
        LONG sel = 0;
        get(cw_cm[k], MUIA_Selected, &sel);
        if (sel && cw_files[k]) mask |= 1UL << k;
    }
    /* the window goes from the main loop: not from inside its own notification */
    DoMethod(app, MUIM_Application_PushMethod, (ULONG)app, 2, MUIM_CallHook, (ULONG)&cleanclose_hook);
    if (go != 1 || !mask || !d) return 0;
    clean_cmd_start();
    add_arg("BROWSER", d->name);
    add_arg("EXE", r->exe);
    for (k = 0; k < CLEAN_DELETABLE; k++)
        if (mask & (1UL << k)) add_word(kwords[k]);
    add_word("NUMBERS");
    rc = clean_exec();
    if (rc < 0) request(S(MSG_OK), "%s", S(MSG_ERR_OPENBROWSER));
    else if (out_line("RUNNING")) request(S(MSG_OK), S(MSG_CLEAN_RUNNING), r->name);
    else {
        unsigned long f = 0, b = 0, failed = 0;
        if ((q = out_line("ALL"))) { f = num(&q); b = num(&q); failed = num(&q); }
        if (failed) request(S(MSG_OK), S(MSG_CLEAN_FAILED), (long)f, (long)kbytes(b), (long)failed);
        else request(S(MSG_OK), S(MSG_CLEAN_DONE), (long)f, (long)kbytes(b));
    }
    return 0;
}
HOOKDEF(cleando_hook, cleando_func);


HOOK(clean_func)                         /* Clean...: the window of the selected browser */
{
    static const int labels[CLEAN_DELETABLE] = { MSG_CLEAN_CACHE, MSG_CLEAN_COOKIES, MSG_CLEAN_HISTORY,
                                                 MSG_CLEAN_PASSWORDS, MSG_CLEAN_DOWNLOADS, MSG_CLEAN_LOGS,
                                                 MSG_CLEAN_OLD, MSG_CLEAN_PREFS };
    static char title[64], intro[128], txt[CLEAN_DELETABLE][64];
    LONG a = active_row(0), rc;
    const struct Row *r;
    const struct BrowserDef *d;
    Object *b_do, *b_cancel, *grid;
    int k;
    (void)h; (void)o; (void)args;
    if (a < 0 || cw) return 0;
    r = &model.rows[a];
    if (!(d = row_def(r))) { request(S(MSG_OK), S(MSG_CLEAN_NODB), r->name); return 0; }
    set(app, MUIA_Application_Sleep, TRUE);
    clean_cmd_start();                    /* what each kind holds: OpenBrowser CLEAN ... DRY NUMBERS */
    add_arg("BROWSER", d->name);
    add_arg("EXE", r->exe);
    for (k = 0; k < CLEAN_DELETABLE; k++)       /* every kind by name: none named leaves downloads out */
        add_word(kwords[k]);
    add_word("DRY NUMBERS");
    rc = clean_exec();
    if (rc < 0 || out_line("RUNNING")) {
        set(app, MUIA_Application_Sleep, FALSE);
        if (rc < 0) request(S(MSG_OK), "%s", S(MSG_ERR_OPENBROWSER));
        else request(S(MSG_OK), S(MSG_CLEAN_RUNNING), r->name);
        return 0;
    }
    cw_row = (int)a;
    for (k = 0; k < CLEAN_DELETABLE; k++) {
        char w[2];
        const char *q;
        unsigned long known = 0, bytes = 0;
        w[0] = (char)('0' + k);
        w[1] = 0;
        cw_files[k] = 0;
        if ((q = out_line(w))) { known = num(&q); cw_files[k] = num(&q); bytes = num(&q); }
        if (!known) { cw_files[k] = 0; strcpy(txt[k], S(MSG_CLEAN_UNKNOWN)); }
        else if (!cw_files[k]) strcpy(txt[k], S(MSG_CLEAN_EMPTY));
        else snprintf(txt[k], sizeof txt[k], S(MSG_CLEAN_SIZE), (long)cw_files[k], (long)kbytes(bytes));
    }
    snprintf(title, sizeof title, S(MSG_CLEAN_TITLE), r->name);
    snprintf(intro, sizeof intro, S(MSG_CLEAN_INTRO), r->name);
    grid = ColGroup(3), GroupFrame, End;
    for (k = 0; k < CLEAN_DELETABLE; k++) {
        cw_cm[k] = MUI_MakeObject(MUIO_Checkmark, (ULONG)S(labels[k]));
        DoMethod(grid, OM_ADDMEMBER, (ULONG)cw_cm[k]);
        DoMethod(grid, OM_ADDMEMBER, (ULONG)LLabel1(S(labels[k])));
        DoMethod(grid, OM_ADDMEMBER, (ULONG)(TextObject, MUIA_Text_Contents, txt[k], End));
    }
    cw = WindowObject, MUIA_Window_Title, title, MUIA_Window_ID, MAKE_ID('D','B','C','L'),
        MUIA_Window_RefWindow, win,
        WindowContents, VGroup,
            Child, TextObject, MUIA_Text_Contents, intro, End,
            Child, grid,
            Child, HGroup,
                Child, b_do = MUI_MakeObject(MUIO_Button, (ULONG)S(MSG_CLEAN_DO)),
                Child, HSpace(0),
                Child, b_cancel = MUI_MakeObject(MUIO_Button, (ULONG)S(MSG_CANCEL)),
                End,
            End,
        End;
    if (!cw) { set(app, MUIA_Application_Sleep, FALSE); return 0; }
    for (k = 0; k < CLEAN_DELETABLE; k++) {
        set(cw_cm[k], MUIA_Selected, cw_files[k] > 0 && k != CLEAN_DOWNLOADS && k != CLEAN_PREFS);  /* downloads, settings: by hand only */
        set(cw_cm[k], MUIA_Disabled, cw_files[k] == 0);
    }
    DoMethod(app, OM_ADDMEMBER, (ULONG)cw);
    DoMethod(cw, MUIM_Notify, MUIA_Window_CloseRequest, TRUE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&cleando_hook, 0);
    DoMethod(b_do, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&cleando_hook, 1);
    DoMethod(b_cancel, MUIM_Notify, MUIA_Pressed, FALSE, (ULONG)app, 3, MUIM_CallHook, (ULONG)&cleando_hook, 0);
    set(cw, MUIA_Window_Open, TRUE);
    return 0;
}
HOOKDEF(clean_hook, clean_func);

/* ---- the Project menu entries of DefBrowser --------------------------------- */

HOOK(restore_func)                       /* Restore original files... */
{
    int n, failed = 0;
    (void)h; (void)o; (void)args;
    if (!request(S(MSG_OK_CANCEL), "%s", S(MSG_RESTORE_ASK))) return 0;
    n = integ_restore(&failed);
    if (n < 0) request(S(MSG_OK), "%s", S(MSG_RESTORE_NONE));
    else if (failed) request(S(MSG_OK), S(MSG_RESTORE_PARTIAL), (long)n, (long)failed);
    else request(S(MSG_OK), S(MSG_RESTORE_DONE), (long)n);
    rescan();
    return 0;
}
HOOKDEF(restore_hook, restore_func);

HOOK(cleanall_func)                      /* Clean all browsers... */
{
    static char report[2048];
    (void)h; (void)o; (void)args;
    if (!request(S(MSG_OK_CANCEL), "%s", S(MSG_CLEANALL_ASK))) return 0;
    set(app, MUIA_Application_Sleep, TRUE);
    model_scan(&model);
    clean_all(report, sizeof report);
    set(app, MUIA_Application_Sleep, FALSE);
    request(S(MSG_OK), "%s", report);
    rescan();
    return 0;
}
HOOKDEF(cleanall_hook, cleanall_func);

HOOK(about_func)
{
    (void)h; (void)o; (void)args;
    request(S(MSG_OK), "%s", S(MSG_ABOUT));
    return 0;
}
HOOKDEF(about_hook, about_func);

/* ---- the page -------------------------------------------------------------- */

static Object *button(int msg) { return MUI_MakeObject(MUIO_Button, (ULONG)S(msg)); }
static Object *checkmark(int msg) { return MUI_MakeObject(MUIO_Checkmark, (ULONG)S(msg)); }

/* another browser chosen or a checkmark set, not applied yet */
static int pending(Page *p)
{
    LONG a = MUIV_List_Active_Off;
    (void)p;
    if (!have_openurl || !list) return 0;
    get(list, MUIA_List_Active, &a);
    return touched || a < 0 || a >= model.nrows || strcmp(model.rows[a].exe, start_exe);
}

/* Reset: the page as at start or after the last Save/Use: the default browser read again, both checkmarks on */
static void after(Page *p);
static LONG reset_func(register struct Hook *h __asm("a0"), register Object *o __asm("a2"),
                       register ULONG *args __asm("a1"))
{
    (void)h; (void)o; (void)args;
    if (!have_openurl) return 0;
    nnset(c_icons, MUIA_Selected, TRUE);
    nnset(c_mime, MUIA_Selected, TRUE);
    rescan();
    get(list, MUIA_List_Active, &start_row);
    start_exe[0] = 0;
    if (start_row >= 0 && start_row < model.nrows) strcpy(start_exe, model.rows[start_row].exe);
    touched = 0;
    return 0;
}
static struct Hook reset_hook = { { NULL, NULL }, (APTR)reset_func, NULL, NULL };

static struct Hook select_hook;
static Object *page(Page *p)
{
    Object *b_select, *b_add, *b_remove, *b_test, *b_rescan, *b_clean, *lview;
    if (!loaded) {
        locale_open();
        loaded = 1;
    }
    have_openurl = db_bases(IntuitionBase, UtilityBase, GfxBase, MUIMasterBase);
    p->wintitle = S(MSG_WINDOW_TITLE);
    p->menu[0].label = S(MSG_MENU_RESTORE); p->menu[0].hook = &restore_hook;
    p->pending = pending;
    p->fileop[4] = &reset_hook;
    p->menu[1].label = S(MSG_MENU_CLEANALL); p->menu[1].hook = &cleanall_hook;
    p->menu[2].label = S(MSG_MENU_ABOUT); p->menu[2].key = "?"; p->menu[2].hook = &about_hook;
    if (!have_openurl)
        return TextObject, MUIA_Text_Contents, S(MSG_ERR_OPENURL), End;
    model_load_db(&model, db_file());          /* NULL: none beside DefBrowser nor UniPrefs, the built-in list */
    model_load_list(&model);                /* 1.3: ENV:DefBrowser/Browsers, added and removed programs */
    b_select = button(MSG_SELECT);
    b_add = button(MSG_ADD);
    b_remove = button(MSG_REMOVE);
    b_test = button(MSG_TEST);
    b_rescan = button(MSG_RESCAN);
    b_clean = button(MSG_CLEAN);
    DoMethod(b_select, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&select_hook);
    DoMethod(b_add, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&add_hook);
    DoMethod(b_remove, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&remove_hook);
    DoMethod(b_test, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&test_hook);
    DoMethod(b_rescan, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&rescan_hook);
    DoMethod(b_clean, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&clean_hook);
    lview = ListviewObject,
        MUIA_Listview_Input, TRUE,
        MUIA_Listview_List, list = ListObject,
            InputListFrame,
            MUIA_List_Format, "BAR,BAR,P=\33c",
            MUIA_List_Title, TRUE,          /* no AdjustWidth: the list takes the page's width (user 28.11) */
            MUIA_List_DisplayHook, &disp_hook,
            End,
        End;
    if (lview)
        DoMethod(lview, MUIM_Notify, MUIA_Listview_DoubleClick, TRUE, MUIV_Notify_Self, 2, MUIM_CallHook,
                 (ULONG)&select_hook);
    return VGroup,
        Child, TextObject, MUIA_Text_Contents, S(MSG_INTRO), End,
        Child, lview,
        Child, HGroup, Child, b_select, Child, b_add, Child, b_remove, Child, b_test, Child, b_rescan, Child, b_clean, End,
        Child, ColGroup(3), GroupFrameT(S(MSG_GROUP_USE)),
            Child, c_icons = checkmark(MSG_USE_ICONS),
            Child, LLabel1(S(MSG_USE_ICONS)),
            Child, t_icons = TextObject, MUIA_Text_Contents, "", End,
            Child, c_mime = checkmark(MSG_USE_MIME),
            Child, LLabel1(S(MSG_USE_MIME)),
            Child, t_mime = TextObject, MUIA_Text_Contents, "", End,
            End,
        End;
}

static void after(Page *p)
{
    (void)p;
    if (!have_openurl) return;
    nnset(c_icons, MUIA_Selected, TRUE);
    nnset(c_mime, MUIA_Selected, TRUE);
    rescan();
    get(list, MUIA_List_Active, &start_row);
    start_exe[0] = 0;
    if (start_row >= 0 && start_row < model.nrows) strcpy(start_exe, model.rows[start_row].exe);
    touched = 0;
    DoMethod(c_icons, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&touch_hook);
    DoMethod(c_mime, MUIM_Notify, MUIA_Selected, MUIV_EveryTime, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&touch_hook);
}

/* the selected browser applied as DefBrowser's apply(): ENVARC: and ENV: (archive) or ENV: only;
 * NULL when done, "" when a requester said why not */
static const char *apply_row(int archive)
{
    LONG a, sel;
    struct Row *r;
    char failed[128], name[BR_NAME_LEN], what[64];
    int style;
    if ((a = active_row(0)) < 0) return "";          /* its requester shown: the window stays */
    r = &model.rows[a];
    strcpy(name, r->name);
    style = r->def >= 0 ? model.defs[r->def].fileurl : FILEURL_TRIPLE;
    failed[0] = 0;
    set(app, MUIA_Application_Sleep, TRUE);
    if (!integ_openurl_apply(&model, a, archive)) strcpy(failed, archive ? "ENVARC:OpenURL.prefs" : "ENV:OpenURL.prefs");
    if (!failed[0] && !model_save_list(&model, archive)) strcpy(failed, "ENV:" LIST_VAR);
    if (!failed[0] && !integ_fileurl_apply(style, archive)) strcpy(failed, "ENV:DefBrowser/FileURL");
    sel = 0; get(c_icons, MUIA_Selected, &sel);
    if (!failed[0] && sel && integ_icon_status(what, sizeof what) == 0) integ_icon_apply(archive, failed, sizeof failed);
    sel = 0; get(c_mime, MUIA_Selected, &sel);
    if (!failed[0] && sel && integ_mime_status(what, sizeof what) == 0) integ_mime_apply(archive, failed, sizeof failed);
    set(app, MUIA_Application_Sleep, FALSE);
    if (failed[0]) {                                 /* as apply(): its requester, a rescan, the window stays */
        request(S(MSG_OK), S(MSG_ERR_WRITE), failed);
        rescan();
        return "";
    }
    request(S(MSG_OK), archive ? S(MSG_DONE_SAVE) : S(MSG_DONE_USE), name);
    start_row = a;
    strcpy(start_exe, model.rows[a].exe);
    touched = 0;
    return NULL;
}

/* Save (ENVARC: and ENV:) or Use (ENV:), when the page was changed: another
 * browser chosen, one added, a checkmark set */
static const char *write_db(Page *p, int archive)
{
    LONG a = MUIV_List_Active_Off;
    if (!have_openurl || !list) return NULL;
    get(list, MUIA_List_Active, &a);
    /* the page shown applies as DefBrowser's apply() does, changed or not; another page only when changed */
    if (!p->shown && a >= 0 && a < model.nrows && !strcmp(model.rows[a].exe, start_exe) && !touched) return NULL;
    return apply_row(archive);
}

/* Select, or a double-click in the list: as Save, the page stays */
HOOK(select_func)
{
    (void)h; (void)o; (void)args;
    if (!apply_row(1)) rescan();                     /* the "default" mark moves to the chosen browser */
    return 0;
}
HOOKDEF(select_hook, select_func);

static void ex(void)
{
    cw = NULL;                  /* gone with the application, before exit() */
    model_free(&model);
    db_bases_close();
    if (loaded) locale_close();
    loaded = 0;
    list = NULL;
}

#endif

static Module mod = {
    .name = "DefBrowser", .title = "Browser", .version = "0.14", .kind = MK_ACTION,
    .editor = DB_EDITOR,
    .categories = AP_CATEGORY_NETWORK,
    .page = PAGE(page), .wintitle = "DefBrowser", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_db),
};

/* the editor's place: SYS:Prefs/Network/DefBrowser, else SYS:Prefs/DefBrowser when only that one exists */
static void db_where(void)
{
#ifndef AP_NO_GUI
    BPTR l;
    if (!DOSBase) return;   /* UniPrefs 0.38 and older, CHECK=: no bases given yet */
    l = Lock((STRPTR)DB_EDITOR, SHARED_LOCK);
    if (l) { UnLock(l); return; }
    if ((l = Lock((STRPTR)DB_EDITOR_OLD, SHARED_LOCK)) != 0) {
        UnLock(l);
        mod.editor = DB_EDITOR_OLD;
    }
#endif
}

AP_INFO("Renaud Schweingruber",
        "DefBrowser 1.6 (Renaud Schweingruber)",
        "The default web browser: chooses which installed browser OpenURL, DefIcons and MIME use, and cleans a browser's cache, cookies, history, passwords, downloads, logs, old versions and settings.")
AP_MODULE(mod, DefBrowser, "0.14 (30.12.2026)")

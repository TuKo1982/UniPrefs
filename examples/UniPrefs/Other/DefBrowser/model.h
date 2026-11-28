/* model.h - browsers found on the system and OpenURL's prefs. */
#ifndef DEFBROWSER_MODEL_H
#define DEFBROWSER_MODEL_H

#include <exec/types.h>
#include <libraries/openurl.h>
#include "browserdb.h"

#define ROW_MAX     32
#define EXE_LEN     256
#define LAUNCHER    "C:OpenBrowser"
#define LST_MAX     32             /* programs added or removed by hand    */
#define LIST_VAR    "DefBrowser/Browsers"

struct Row {
    char name[BR_NAME_LEN];
    char exe[EXE_LEN];              /* full path of the program            */
    int  def;                       /* index in Model.defs, -1 = not in db  */
    struct URL_BrowserNode *node;   /* entry in Model.prefs, or NULL        */
    BOOL isdefault;                 /* first enabled entry of OpenURL       */
};

struct Model {
    struct BrowserDef defs[BR_MAX];
    int ndefs;
    struct Row rows[ROW_MAX];
    int nrows;
    struct URL_Prefs *prefs;        /* in-use prefs, from URL_GetPrefsA     */
    char plus[LST_MAX][EXE_LEN];    /* added with Add..., searched first    */
    int nplus;
    char minus[LST_MAX][EXE_LEN];   /* removed: never listed again          */
    int nminus;
};

void model_load_db(struct Model *m, const char *path); /* NULL = PROGDIR: */
BOOL model_scan(struct Model *m);   /* FALSE: OpenURL prefs unreadable      */
int  model_add_manual(struct Model *m, const char *exe); /* row index, -1   */
int  model_default_row(const struct Model *m);
void model_remove_row(struct Model *m, int r); /* rescan afterwards          */
void model_load_list(struct Model *m);          /* ENV:DefBrowser/Browsers  */
BOOL model_save_list(const struct Model *m, BOOL save);
void model_free(struct Model *m);

/* helpers shared with integrate.c */
BOOL file_exists(const char *path);
void node_exe(const char *ubnpath, char *exe, int size); /* program of ubn_Path */

#endif

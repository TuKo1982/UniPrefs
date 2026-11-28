/* browserdb.h - parser of browsers.db (pure C, also tested on the host). */
#ifndef DEFBROWSER_BROWSERDB_H
#define DEFBROWSER_BROWSERDB_H

#define BR_MAX       24
#define BR_NAME_LEN  32     /* = openurl NAME_LEN    */
#define BR_PORT_LEN  32     /* = openurl PORT_LEN    */
#define BR_CMD_LEN   64     /* = openurl REXX_CMD_LEN */
#define BR_FIND_LEN  256

enum { FILEURL_TRIPLE = 0, FILEURL_LOCALHOST = 1, FILEURL_PATH = 2 };

/* clean[] kinds: what the Clean window can delete; CLEAN_KEEP = never */
enum { CLEAN_CACHE = 0, CLEAN_COOKIES = 1, CLEAN_HISTORY = 2, CLEAN_PASSWORDS = 3,
       CLEAN_KEEP = 4, CLEAN_KINDS = 5 };
#define CLEAN_DELETABLE 4   /* kinds 0..3 can be deleted */

struct BrowserDef {
    char name[BR_NAME_LEN];
    char find[BR_FIND_LEN];
    char args[BR_CMD_LEN];
    char port[BR_PORT_LEN];
    char show[BR_CMD_LEN];
    char tofront[BR_CMD_LEN];
    char open[BR_CMD_LEN];
    char opennew[BR_CMD_LEN];
    int  fileurl;
    char clean[CLEAN_KINDS][BR_FIND_LEN];   /* '|' separated paths */
    char prefs[BR_NAME_LEN];                /* reader of the browser's prefs */
    char cachedir[BR_CMD_LEN];              /* %c when the prefs give none */
};

/* Parse text into defs[0..max-1]; returns the number of browsers. */
int db_parse(const char *text, struct BrowserDef *defs, int max);

/* Built-in copy of browsers.db (NUL terminated). */
extern const char db_builtin[];

#endif

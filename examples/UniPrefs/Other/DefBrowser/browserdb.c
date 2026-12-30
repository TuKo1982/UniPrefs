/* browserdb.c - parser of browsers.db (see browserdb.h). */
#include <string.h>
#include "browserdb.h"
#include "textfix.h"

static void setfield(char *dst, int size, const char *v, int len)
{
    if (len >= size) len = size - 1;
    memcpy(dst, v, len);
    dst[len] = 0;
}

int db_parse(const char *text, struct BrowserDef *defs, int max)
{
    int n = -1;
    const char *p = text;

    while (*p) {
        const char *ls = p, *le, *eq, *ks, *ke, *vs, *ve;
        while (*p && *p != '\n') p++;
        le = p;
        if (*p) p++;
        if (le > ls && le[-1] == '\r') le--;

        while (ls < le && (*ls == ' ' || *ls == '\t')) ls++;
        if (ls == le || *ls == ';' || *ls == '#') continue;

        if (*ls == '[') {
            const char *e = memchr(ls, ']', le - ls);
            if (!e) continue;
            if (n + 1 >= max) break;
            n++;
            memset(&defs[n], 0, sizeof defs[n]);
            strcpy(defs[n].args, "\"%u\"");
            defs[n].fileurl = FILEURL_TRIPLE;
            setfield(defs[n].name, BR_NAME_LEN, ls + 1, (int)(e - ls - 1));
            continue;
        }
        if (n < 0) continue;
        eq = memchr(ls, '=', le - ls);
        if (!eq) continue;
        ks = ls; ke = eq;
        while (ke > ks && (ke[-1] == ' ' || ke[-1] == '\t')) ke--;
        vs = eq + 1; ve = le;
        while (vs < ve && (*vs == ' ' || *vs == '\t')) vs++;
        while (ve > vs && (ve[-1] == ' ' || ve[-1] == '\t')) ve--;

#define KEY(k) ((int)(ke - ks) == (int)sizeof(k) - 1 && tf_strnicmp(ks, k, (int)sizeof(k) - 1) == 0)
        {
            struct BrowserDef *d = &defs[n];
            int vl = (int)(ve - vs);
            if (KEY("Find"))         setfield(d->find, BR_FIND_LEN, vs, vl);
            else if (KEY("Args"))    setfield(d->args, BR_CMD_LEN, vs, vl);
            else if (KEY("Port"))    setfield(d->port, BR_PORT_LEN, vs, vl);
            else if (KEY("Show"))    setfield(d->show, BR_CMD_LEN, vs, vl);
            else if (KEY("ToFront")) setfield(d->tofront, BR_CMD_LEN, vs, vl);
            else if (KEY("Open"))    setfield(d->open, BR_CMD_LEN, vs, vl);
            else if (KEY("OpenNew")) setfield(d->opennew, BR_CMD_LEN, vs, vl);
            else if (KEY("Cache"))   setfield(d->clean[CLEAN_CACHE], BR_FIND_LEN, vs, vl);
            else if (KEY("Cookies")) setfield(d->clean[CLEAN_COOKIES], BR_FIND_LEN, vs, vl);
            else if (KEY("History")) setfield(d->clean[CLEAN_HISTORY], BR_FIND_LEN, vs, vl);
            else if (KEY("Passwords")) setfield(d->clean[CLEAN_PASSWORDS], BR_FIND_LEN, vs, vl);
            else if (KEY("Downloads")) setfield(d->clean[CLEAN_DOWNLOADS], BR_FIND_LEN, vs, vl);
            else if (KEY("Logs"))    setfield(d->clean[CLEAN_LOGS], BR_FIND_LEN, vs, vl);
            else if (KEY("OldVersions")) setfield(d->clean[CLEAN_OLD], BR_FIND_LEN, vs, vl);
            else if (KEY("Settings")) setfield(d->clean[CLEAN_PREFS], BR_FIND_LEN, vs, vl);
            else if (KEY("Keep"))    setfield(d->clean[CLEAN_KEEP], BR_FIND_LEN, vs, vl);
            else if (KEY("Prefs"))   setfield(d->prefs, BR_NAME_LEN, vs, vl);
            else if (KEY("CacheDir")) setfield(d->cachedir, BR_CMD_LEN, vs, vl);
            else if (KEY("DownloadDir")) setfield(d->downloaddir, BR_CMD_LEN, vs, vl);
            else if (KEY("FileURL")) {
                if (vl == 9 && tf_strnicmp(vs, "localhost", 9) == 0) d->fileurl = FILEURL_LOCALHOST;
                else if (vl == 4 && tf_strnicmp(vs, "path", 4) == 0) d->fileurl = FILEURL_PATH;
                else d->fileurl = FILEURL_TRIPLE;
            }
        }
#undef KEY
    }
    return n + 1;
}

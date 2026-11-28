/* locale.c - DefBrowser.catalog access, English built in. */
#include <exec/types.h>
#include <libraries/locale.h>
#include <proto/exec.h>
#include <proto/locale.h>
#define LOCALE_DEFAULTS
#include "locale.h"

struct LocaleBase *LocaleBase;
static struct Catalog *cat;

void locale_open(void)
{
    LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38);
    if (LocaleBase)
    {
#ifdef FORCE_LANG   /* test builds only: show one catalog whatever the Locale prefs */
        struct TagItem t[2] = { { OC_Language, (ULONG)FORCE_LANG }, { TAG_DONE, 0 } };
        cat = OpenCatalogA(NULL, (STRPTR)"DefBrowser.catalog", t);
#else
        cat = OpenCatalogA(NULL, (STRPTR)"DefBrowser.catalog", NULL);
#endif
    }
}

void locale_close(void)
{
    if (LocaleBase) {
        CloseCatalog(cat);
        CloseLibrary((struct Library *)LocaleBase);
    }
    cat = NULL;
    LocaleBase = NULL;
}

const char *S(int id)
{
    if (id < 0 || id >= MSG_COUNT) return "";
    if (cat) return (const char *)GetCatalogStr(cat, id, (STRPTR)loc_default[id]);
    return loc_default[id];
}

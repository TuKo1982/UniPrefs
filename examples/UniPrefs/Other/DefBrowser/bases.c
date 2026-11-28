/* the library bases DefBrowser's own sources use by name: UniPrefs' (set by
 * the module from APHost when its page is built) or opened by the module */
#include <exec/types.h>
#include <intuition/intuitionbase.h>
#include "bases.h"

struct IntuitionBase *IntuitionBase;
struct Library *UtilityBase, *OpenURLBase, *MUIMasterBase;
struct GfxBase *GfxBase;

#include <proto/exec.h>
extern struct Library *IconBase;               /* integrate.c's */

/* UniPrefs' bases, and openurl.library: 0 when it is missing */
int db_bases(void *intui, void *util, void *gfx, void *mui)
{
    IntuitionBase = (struct IntuitionBase *)intui;
    UtilityBase = (struct Library *)util;
    GfxBase = (struct GfxBase *)gfx;
    MUIMasterBase = (struct Library *)mui;
    if (!OpenURLBase) OpenURLBase = OpenLibrary((STRPTR)"openurl.library", 7);
    return OpenURLBase != NULL;
}

void db_bases_close(void)
{
    if (IconBase) CloseLibrary(IconBase);
    if (OpenURLBase) CloseLibrary(OpenURLBase);
    IconBase = OpenURLBase = NULL;
}

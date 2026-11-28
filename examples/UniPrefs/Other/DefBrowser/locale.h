/* locale.h - DefBrowser strings: catalogs/DefBrowser.cd is the source,
 * build/locale_strings.h is generated from it by tools/catgen.py. */
#ifndef DEFBROWSER_LOCALE_H
#define DEFBROWSER_LOCALE_H

#include "locale_strings.h"

void locale_open(void);
void locale_close(void);
const char *S(int id);

#endif

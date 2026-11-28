/* integrate.h - writes the choice into OpenURL, DefIcons and MIME. */
#ifndef DEFBROWSER_INTEGRATE_H
#define DEFBROWSER_INTEGRATE_H

#include "model.h"

/* Status: 1 = uses the launcher, 0 = needs a change, -1 = file missing.
 * what receives the program used now (icons, MIME). */
int  integ_icon_status(char *what, int size);
int  integ_mime_status(char *what, int size);

/* save = ENVARC: and ENV:, else ENV: only. Return FALSE on a write error,
 * failed receives the path. Originals are backed up before the first change. */
BOOL integ_icon_apply(BOOL save, char *failed, int size);
BOOL integ_mime_apply(BOOL save, char *failed, int size);
BOOL integ_openurl_apply(struct Model *m, int row, BOOL save);
BOOL integ_fileurl_apply(int style, BOOL save);

int  integ_restore(int *failed);  /* files restored, -1 = no backup;
                                    failed = entries kept for another try */

#endif

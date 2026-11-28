/* edap - the pure part of Editor_Apollo (the ApolloOS Editor preferences, JanoEditor.prefs), shared with the host
 * tests. Spec: docs/editor-apollo-spec-2026-11-25.md. */
#ifndef EDAP_H
#define EDAP_H

#include "prefsfile.h"

/* record 0 of the JANO chunk: the 12 chars at the start of the editor's PREFS struct (Prefs.h:20-31) */
enum { EF_USEPUB, EF_USETXT, EF_USESCR, EF_BACKDROP, EF_LMARGIN, EF_AUTOIND, EF_XTEND, EF_RESERVED,
       EF_MATCHCASE, EF_WHOLE, EF_TAB, EF_DEPTH, EF_N };

#define EDAP_SEPLEN  40      /* WordsSep[MAX_SPLIT] (Prefs.c:42, Prefs.h:65): 39 characters and the NUL */
#define EDAP_NAMELEN 30      /* FontName[60], two names of 30 (Prefs.c:74, 214-215) */

/* the fields the file holds, big endian as the 68k editor keeps them (Prefs.c:62-72) */
typedef struct EdApPrefs {
    signed char f[EF_N];                 /* record 0 (12 bytes) */
    char sep[EDAP_SEPLEN];               /* record 1: wordssep, NUL-terminated */
    char tname[EDAP_NAMELEN];            /* record 2: attrtxt.ta_Name */
    u8 tattr[4];                         /* record 3: ta_YSize.w ta_Style.b ta_Flags.b */
    char sname[EDAP_NAMELEN];            /* record 4: attrscr.ta_Name */
    u8 sattr[4];                         /* record 5 */
    u8 geo[8];                           /* record 6: left top width height (words) */
    u8 scrw[2], scrd[2];                 /* records 7, 8 */
    u8 modeid[4], vmd[4];                /* records 9, 10 */
    u8 pens[24];                         /* record 11: struct pens, 12 words (Gui.h:43-51) */
} EdApPrefs;

/* what set_default_prefs and info_screen take from the system (Prefs.c:86-93, 116-136) */
typedef struct EdApEnv {
    const char *dfont; int dysize, dxsize, dflags;     /* GfxBase->DefaultFont */
    const char *sfont; int sysize, sflags;             /* the screen's font */
    int scrw, scrh, scrd, bar;                         /* the active screen */
    u32 vmd;                                           /* its display ID */
} EdApEnv;

#define EDAP_FILE   "JanoEditor.prefs"          /* Prefs.c:37, Version.h:2 */
#define EDAP_ARC    "ENVARC:JanoEditor.prefs"   /* Prefs.c:38, 155-158 */

int  edap_parse(EdApPrefs *e, const u8 *f, u32 len);      /* load_prefs read part: 1 = RETURN_OK */
u8  *edap_build(const EdApPrefs *e, u32 *len);             /* save_prefs: the whole file, malloc'd */
void edap_defaults(EdApPrefs *e, const EdApEnv *v);        /* set_default_prefs */
void edap_screen(EdApPrefs *e, const EdApEnv *v);          /* info_screen after a load */
void edap_geometry(EdApPrefs *e, const EdApEnv *v);        /* save_prefs without a window (Prefs.c:283-291) */
int  edap_get16(const u8 *p);
void edap_put16(u8 *p, int v);

#endif

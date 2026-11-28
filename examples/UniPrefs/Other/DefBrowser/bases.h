#ifndef DB_BASES_H
#define DB_BASES_H
#include <exec/libraries.h>
struct IntuitionBase;
struct GfxBase;
extern struct IntuitionBase *IntuitionBase;
extern struct Library *UtilityBase, *OpenURLBase, *MUIMasterBase;
extern struct GfxBase *GfxBase;
int db_bases(void *intui, void *util, void *gfx, void *mui);
void db_bases_close(void);
#endif

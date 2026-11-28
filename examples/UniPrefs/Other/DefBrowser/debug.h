/* debug.h - make KDEBUG=1: traces through KPutStr (read with rxnet debug). */
#ifndef DEFBROWSER_DEBUG_H
#define DEFBROWSER_DEBUG_H
#ifdef KDEBUG
#include <clib/debug_protos.h>
#define D(s) KPutStr((STRPTR)("DefBrowser: " s "\n"))
#define DR(s) do { ULONG _a5, _sp; __asm__ volatile ("move.l %%a5,%0\n\tmove.l %%sp,%1" : "=d"(_a5), "=d"(_sp)); KPrintF((STRPTR)("DefBrowser: " s " a5=%08lx sp=%08lx\n"), _a5, _sp); } while (0)
#define DS(s, v) do { KPutStr((STRPTR)("DefBrowser: " s " ")); KPutStr((STRPTR)(v)); KPutStr((STRPTR)"\n"); } while (0)
#else
#define D(s) ((void)0)
#define DS(s, v) ((void)0)
#define DR(s) ((void)0)
#endif
#endif

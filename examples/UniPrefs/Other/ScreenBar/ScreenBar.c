/* ScreenBar - the settings of the ScreenBar commodity: the page of its preferences
 * program SYS:Prefs/ScreenBar, from the same sources (shared/). Each change goes to
 * ENV:ScreenBar.prefs at once, where the running bar sees it; Save and Use keep it. */
#include "kit.h"
#include "shared/sbversion.h"

#ifndef AP_NO_GUI
#include <dos/notify.h>
#include "shared/screenbar.h"
#include "shared/sbconfig.c"
#include "shared/sbpage.c"

static int made;

HOOK(open_fn)      { return PageOpenFile((const char *)args) ? 0 : (MUI_Request(app, win, 0, "ScreenBar", "_OK",
                                "%s\nis not a ScreenBar settings file.", (ULONG)args), 1); }
HOOK(saveas_fn)    { return PageSaveAs((const char *)args) ? 0 : (MUI_Request(app, win, 0, "ScreenBar", "_OK",
                                "Cannot write %s.", (ULONG)args), 1); }
HOOK(defaults_fn)  { PageDefaults(); return 0; }
HOOK(lastsaved_fn) { PageLastSaved(); return 0; }
HOOK(restore_fn)   { PageRestore(); return 0; }
HOOKDEF(open_hook, open_fn);
HOOKDEF(saveas_hook, saveas_fn);
HOOKDEF(defaults_hook, defaults_fn);
HOOKDEF(lastsaved_hook, lastsaved_fn);
HOOKDEF(restore_hook, restore_fn);

static int pending(Page *p) { return PagePending(); }

/* the window goes: what was neither used nor saved leaves the bar again */
static void closing(Page *p) { PageRestore(); }

static void on_show(Page *p) { PageStatus(); }

static Object *page(Page *p)
{
    Object *o;
    made = 1;
    if (!(o = PageNew()))
        return MUI_NewObject(MUIC_Text, MUIA_Text_Contents, (ULONG)"Not enough memory.", TAG_DONE);
    p->fileop[0] = &open_hook;
    p->fileop[1] = &saveas_hook;
    p->fileop[2] = &defaults_hook;
    p->fileop[3] = &lastsaved_hook;
    p->fileop[4] = &restore_hook;
    p->pending = pending;
    p->closing = closing;
    p->on_show = on_show;
    return o;
}

static const char *write_settings(Page *p, int archive)
{
    return PageWrite(archive) ? NULL : "Cannot write the settings of ScreenBar.";
}

static void module_exit(void)
{
    if (made) PageExit();
    made = 0;
}
#endif

static const Module mod = {
    .name = "ScreenBar", .title = "ScreenBar", .version = SB_VERSION, .kind = MK_ACTION,
    .editor = "SYS:Prefs/ScreenBar",
    .categories = AP_CATEGORY_INPUT,
    .page = PAGE(page), .wintitle = "ScreenBar Preferences",
    .write = WRITE(write_settings), .exit = EXIT(module_exit),
};

AP_INFO("Renaud Schweingruber", "ScreenBar " SB_VERSION " (Renaud Schweingruber)",
        "The modules ScreenBar shows in the title bar of the Workbench: which ones, in what order, and the settings of each.")
AP_MODULE(mod, ScreenBar, SB_VERSION " (" SB_DATE ")")

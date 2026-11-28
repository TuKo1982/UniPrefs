/* apollo_spw.h - what the ApolloOS (AROS) preferences framework gives every Zune editor and that a page has to add
 * itself: the Test and Revert buttons of the PrefsWindow class (workbench/classes/zune/prefswindow/prefswindow.c:82-89,
 * texts from its catalog, catalogs/prefswindow.cd: 0 "_Test", 1 "_Revert") and what they do
 * (workbench/classes/zune/prefseditor/prefseditor.c:369-409): Test writes ENV: and keeps the window, Revert reads the
 * state the editor had at its start (a backup written at MUIM_Setup, prefseditor.c:82-99) back into the page and
 * writes it to ENV:. Revert is ghosted until a Test (systemprefswindow.c:263-264). Shared by Font_Apollo,
 * Palette_Apollo and Pointer_Apollo; GUI only. */
#ifndef APOLLO_SPW_H
#define APOLLO_SPW_H

/* the Import.../Export... requesters' titles: SystemPrefsWindow.catalog 11 "Import", 10 "Export"
 * (systemprefswindow.c:422, :470) */
#define APW_SPW_CATALOG_NAME "System/Classes/Zune/SystemPrefsWindow.catalog"

#ifndef AP_NO_GUI
#define APW_CATALOG "System/Classes/Zune/PrefsWindow.catalog"

static Page *apw_pg;
static Object *apw_revert;

HOOK(apw_test_func)
{
    (void)h; (void)o; (void)args;
    if (apw_pg && page_test(apw_pg) && apw_revert) set(apw_revert, MUIA_Disabled, FALSE);
    return 0;
}
HOOKDEF(apw_test_hook, apw_test_func);

/* Revert: the start-up state back into the page (a copy: the host keeps its own) and written to ENV: */
HOOK(apw_revert_func)
{
    ModState n;
    char err[200];
    (void)h; (void)o; (void)args;
    if (!apw_pg || !apw_pg->start_ok) return 0;
    n = apw_pg->start;
    n.env = NULL;
    n.envDirty = NULL;
    if (!(n.pf.data = malloc(apw_pg->start.pf.cap ? apw_pg->start.pf.cap : 1))) return 0;
    memcpy(n.pf.data, apw_pg->start.pf.data, apw_pg->start.pf.len);
    n.pf.cap = apw_pg->start.pf.cap ? apw_pg->start.pf.cap : 1;
    page_reload(apw_pg, &n, 0);
    st_save(&apw_pg->st, 0, err, sizeof(err));
    if (apw_revert) set(apw_revert, MUIA_Disabled, TRUE);
    return 0;
}
HOOKDEF(apw_revert_hook, apw_revert_func);

/* the row of the two buttons, left-aligned and of the same width as in prefswindow.c:83-89 */
static Object *apw_buttons(Page *p)
{
    Object *t = MUI_MakeObject(MUIO_Button, (ULONG)cat_str(APW_CATALOG, 0, "_Test"));
    apw_pg = p;
    apw_revert = MUI_MakeObject(MUIO_Button, (ULONG)cat_str(APW_CATALOG, 1, "_Revert"));
    if (!t || !apw_revert) return NULL;
    set(apw_revert, MUIA_Disabled, TRUE);
    DoMethod(t, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&apw_test_hook);
    DoMethod(apw_revert, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&apw_revert_hook);
    return HGroup,
        Child, HGroup, MUIA_Group_SameWidth, TRUE, MUIA_Weight, 0, Child, t, Child, apw_revert, End,
        Child, HSpace(0),
        End;
}

#endif /* !AP_NO_GUI */
#endif

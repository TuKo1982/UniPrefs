/* apollo_prefswin.h - what the ApolloOS (AROS) Zune PrefsWindow class adds to the IFF editors built on it
 * (IControl, Input, Serial of ApolloOS): the Test and Revert buttons left of Save, Use and Cancel
 * (workbench/classes/zune/prefswindow/prefswindow.c:82-89, texts catalog "System/Classes/Zune/PrefsWindow.catalog"
 * 0 "_Test", 1 "_Revert", prefswindow.cd:2,5).
 * Test (prefseditor.c:369-383): the page written to ENV: now; Cancel after a Test writes the start-up file back
 * (prefseditor.c:444-455): the host's page_test does both.
 * Revert (prefseditor.c:385-409): the start-up values back in the page and written to ENV:, not testing any more.
 * Shared by IControl_Apollo, Input_Apollo and Serial_Apollo. GUI only. */
#ifndef APOLLO_PREFSWIN_H
#define APOLLO_PREFSWIN_H
#ifndef AP_NO_GUI

#define APW_CATALOG "System/Classes/Zune/PrefsWindow.catalog"

static Page *apw_page;

HOOK(apw_test_func)
{
    (void)h; (void)o; (void)args;
    if (apw_page) page_test(apw_page);
    return 0;
}
HOOKDEF(apw_test_hook, apw_test_func);

HOOK(apw_revert_func)
{
    Page *p = apw_page;
    ModState n;
    char err[200];
    (void)h; (void)o; (void)args;
    if (!p || !p->start_ok || !p->start.pf.data) return 0;
    memset(&n, 0, sizeof(n));
    n.m = p->m;
    n.file = p->st.file;
    n.pf.cap = p->start.pf.cap ? p->start.pf.cap : 1;
    if (!(n.pf.data = malloc(n.pf.cap))) return 0;
    memcpy(n.pf.data, p->start.pf.data, p->start.pf.len);
    n.pf.len = p->start.pf.len;
    page_reload(p, &n, 0);                       /* the page takes n */
    st_save(&p->st, 0, err, sizeof(err));        /* ExportToDirectory ENV: (prefseditor.c:398) */
    free(p->env_old);
    p->env_old = NULL;
    p->tested = 0;                               /* MUIA_PrefsEditor_Testing FALSE (prefseditor.c:402) */
    return 0;
}
HOOKDEF(apw_revert_hook, apw_revert_func);

/* the row of the two buttons, put at the bottom of the page */
static Object *apw_buttons(Page *p)
{
    Object *t, *r;
    apw_page = p;
    t = SimpleButton((STRPTR)cat_str(APW_CATALOG, 0, "_Test"));
    r = SimpleButton((STRPTR)cat_str(APW_CATALOG, 1, "_Revert"));
    if (t) DoMethod(t, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&apw_test_hook);
    if (r) DoMethod(r, MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 2, MUIM_CallHook, (ULONG)&apw_revert_hook);
    return HGroup,
        Child, HGroup, MUIA_Group_SameWidth, TRUE, MUIA_Weight, 0, Child, t, Child, r, End,
        Child, HSpace(0),
        End;
}

/* the qualifiers as text, the words separated by spaces: the qualifier words of commodities' ParseIX
 * (workbench/libs/commodities/cxparse.doc:45-58), bit 0 first */
static inline void apw_qual_text(unsigned q, char *buf, int len)
{
    static const char *const w[16] = {
        "lshift", "rshift", "capslock", "control", "lalt", "ralt", "lcommand", "rcommand",
        "numericpad", "repeat", NULL, NULL, "midbutton", "rbutton", "leftbutton", "relativemouse"
    };
    int i, o = 0;
    buf[0] = 0;
    for (i = 0; i < 16 && o < len - 1; i++)
        if ((q & (1u << i)) && w[i])
            o += snprintf(buf + o, len - o, "%s%s", o ? " " : "", w[i]);
}

#endif
#endif

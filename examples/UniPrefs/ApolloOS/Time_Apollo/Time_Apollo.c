/* Time_Apollo - ApolloOS Prefs/Time 1.1 (AROS, workbench/prefs/time, git 6230dc2a): the system date and time; Save
 * also sets the battery-backed clock. No settings file (MK_ACTION). Window: month and year above a calendar, beside
 * it a clock and the hour, minute and second fields with - and + buttons; Save, Use, Cancel; menus Quit and Restore.
 * Spec: docs/time-apollo-spec-2026-11-25.md.
 *
 * Original bugs not copied (spec section 8): 1 without battclock.resource the editor does not start (here: the page
 * opens, Save ghosted); 2 the analog clock (Zune Clock class) is left out; the fields show the time when the page
 * opens and follow the system clock only through Restore.
 */
#include "kit.h"
#include "apollo_b.h"

/* the CLI (main.c:20-28, 163-176, prefs.c:19-27): template FROM,EDIT/S,USE/S,SAVE/S,PUBSCREEN/K; USE or SAVE: the
 * editor quits at once and sets nothing (InitPrefs 26), FROM is never read (175 commented out), else the window */
static int time_cli(const char *from, int save, char *msg, int msglen)
{
    (void)from;
    if (save == 2) return -1;
    snprintf(msg, msglen, "Time USE/SAVE sets nothing (as ApolloOS Time 1.1)");
    return 0;
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Time.catalog"     /* main.c:743, numbers = time.cd order */
#include <devices/timer.h>
#include <utility/date.h>
#include <libraries/locale.h>
#define __NOLIBBASE__
#include <proto/locale.h>
#include <proto/battclock.h>
static struct LocaleBase *LocaleBase;
static APTR BattClockBase;

static const char *month_lab[13] = { "January", "February", "March", "April", "May", "June", "July", "August",
    "September", "October", "November", "December", NULL };   /* main.c:48-63, locale MON_1.. (464-467) */

#define NCELL 42
static Object *year_s, *month_c, *cell_g[NCELL], *cell_b[NCELL], *hms_s[3], *active_s;
static struct ClockData cd;              /* the edited date and time (clockdata) */
static int frozen, first_cell;           /* frozen: a time field was changed (MUIA_Clock_Frozen 388) */
static char cell_txt[NCELL][16];

static int leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }
static int mdays(int y, int m)
{
    static const unsigned char d[12] = { 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31 };
    return d[m - 1] + (m == 2 && leap(y));
}

static void cal_show(void)
{
    struct ClockData c;
    int i, n = mdays(cd.year, cd.month);
    memset(&c, 0, sizeof(c));
    c.mday = 1; c.month = cd.month; c.year = cd.year;
    first_cell = (int)((Date2Amiga(&c) / 86400) % 7);        /* 1.1.1978 was a Sunday: Sunday first */
    if (cd.mday > n) cd.mday = n;
    for (i = 0; i < NCELL; i++) {
        int d = i - first_cell + 1, on = d >= 1 && d <= n;
        set(cell_g[i], MUIA_Group_ActivePage, on ? 0 : 1);
        if (!on) continue;
        snprintf(cell_txt[i], sizeof(cell_txt[i]), "\33c%d", d);
        set(cell_b[i], MUIA_Text_Contents, (ULONG)cell_txt[i]);
        set(cell_b[i], MUIA_Background, d == cd.mday ? MUII_FILL : MUII_ButtonBack);
    }
}

static void hms_show(void)
{
    char t[4];
    UWORD v[3];
    int i;
    v[0] = cd.hour; v[1] = cd.min; v[2] = cd.sec;
    for (i = 0; i < 3; i++) {
        snprintf(t, sizeof(t), "%02d", v[i]);              /* "%02d" (348-355) */
        nnset(hms_s[i], MUIA_String_Contents, (ULONG)t);
    }
}

static void all_show(void)
{
    char y[8];
    snprintf(y, sizeof(y), "%d", cd.year);
    nnset(year_s, MUIA_String_Contents, (ULONG)y);
    nnset(month_c, MUIA_Cycle_Active, cd.month - 1);
    cal_show();
    hms_show();
}

/* YearFunc (272-304): typed (0) or - / + (-1, 1), clamped 1978..2099 */
HOOK(year_func)
{
    char *t = NULL, b[8];
    long y;
    (void)h; (void)o;
    get(year_s, MUIA_String_Contents, &t);
    y = apb_year((t ? atol(t) : 1978) + (LONG)args[0]);
    snprintf(b, sizeof(b), "%ld", y);
    nnset(year_s, MUIA_String_Contents, (ULONG)b);
    cd.year = (UWORD)y;
    cal_show();
    return 0;
}
HOOKDEF(year_hook, year_func);

HOOK(month_func)
{
    (void)h; (void)o;
    cd.month = (UWORD)args[0] + 1;
    cal_show();
    return 0;
}
HOOKDEF(month_hook, month_func);

HOOK(day_func)
{
    int d = (int)args[0] - first_cell + 1;
    (void)h; (void)o;
    if (d < 1 || d > mdays(cd.year, cd.month)) return 0;
    cd.mday = (UWORD)d;
    cal_show();
    return 0;
}
HOOKDEF(day_hook, day_func);

/* ActiveFunc (308-333, notify 638): the time field last activated is the one - and + change */
static int win_notified;
HOOK(active_func)
{
    Object *a = (Object *)args[0];
    (void)h; (void)o;
    if (a == hms_s[0] || a == hms_s[1] || a == hms_s[2]) active_s = a;
    return 0;
}
HOOKDEF(active_hook, active_func);

/* ClockFunc (359-413): the active field plus -1, +1 or 0 (typed), wrapped 0..23 / 0..59; the clock stops */
HOOK(step_func)
{
    char *t = NULL;
    long n, max;
    UWORD *f;
    (void)h; (void)o;
    if (active_s == hms_s[0]) { max = 23; f = &cd.hour; }
    else if (active_s == hms_s[1]) { max = 59; f = &cd.min; }
    else if (active_s == hms_s[2]) { max = 59; f = &cd.sec; }
    else return 0;
    get(active_s, MUIA_String_Contents, &t);
    n = apb_time_step(t ? atol(t) : 0, (LONG)args[0], max);
    *f = (UWORD)n;
    frozen = 1;
    hms_show();
    return 0;
}
HOOKDEF(step_hook, step_func);

static Object *pm_button(const char *txt, struct Hook *hk, LONG d, Object *target)
{
    Object *b = TextObject, ButtonFrame, MUIA_Background, MUII_ButtonBack, MUIA_CycleChain, 1, MUIA_Font,
        MUIV_Font_Button, MUIA_InputMode, MUIV_InputMode_RelVerify, MUIA_Text_Contents, txt, MUIA_FixWidthTxt, "+", End;
    /* MUIA_Timer: repeats while held (641-644) */
    if (b) DoMethod(b, MUIM_Notify, MUIA_Timer, MUIV_EveryTime, target ? (ULONG)target : (ULONG)MUIV_Notify_Self, 3, MUIM_CallHook,
                    (ULONG)hk, d);
    return b;
}

static Object *num_field(const char *w)
{
    return StringObject, StringFrame, MUIA_CycleChain, 1, MUIA_String_Accept, "0123456789", MUIA_FixWidthTxt, w, End;
}

/* the current time, read again (InitPrefs prefs.c:19-27, RestorePrefs 61-64) */
static void now_read(void)
{
    struct DateStamp ds;
    DateStamp(&ds);
    Amiga2Date((ULONG)ds.ds_Days * 86400 + (ULONG)ds.ds_Minute * 60 + ds.ds_Tick / TICKS_PER_SECOND, &cd);
    frozen = 0;
}

static void after(Page *p);
static LONG restore_func(register struct Hook *h __asm("a0"), register Page *p __asm("a2"), register char *path __asm("a1"))
{
    (void)h; (void)path;
    after(p);
    return 0;
}
static struct Hook restore_hook = { { NULL, NULL }, (APTR)restore_func, NULL, NULL };

/* changed and not set yet (Use and Save set the clock in any case, 692-735) */
static struct ClockData start_cd;
static int pending(Page *p)
{
    (void)p;
    return frozen || cd.mday != start_cd.mday || cd.month != start_cd.month || cd.year != start_cd.year;
}

static Object *page(Page *p)
{
    Object *cal = ColGroup(7), MUIA_Group_Spacing, 1, End, *ysub, *yadd, *tsub, *tadd;
    struct Locale *loc;
    int i;
    static const char *const wd[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
    p->wintitle = TR(2, "Time Preferences");
    p->fileop[4] = &restore_hook;
    p->pending = pending;
    p->nosave = OpenResource((STRPTR)"battclock.resource") == NULL;
    if (!LocaleBase) LocaleBase = (struct LocaleBase *)OpenLibrary((STRPTR)"locale.library", 38);
    if (LocaleBase && (loc = OpenLocale(NULL)) != NULL) {
        for (i = 0; i < 12; i++) month_lab[i] = (const char *)GetLocaleStr(loc, MON_1 + i);
        CloseLocale(loc);
    }
    month_c = CycleObject, MUIA_Cycle_Entries, month_lab, End;
    year_s = num_field("55555");
    ysub = pm_button("\33c-", &year_hook, -1, year_s);
    yadd = pm_button("\33c+", &year_hook, 1, year_s);
    for (i = 0; i < 7; i++)
        DoMethod(cal, OM_ADDMEMBER, (ULONG)(TextObject, MUIA_Text_PreParse, "\33c", MUIA_Text_Contents, wd[i], End));
    for (i = 0; i < NCELL; i++) {
        cell_b[i] = TextObject, ButtonFrame, MUIA_Background, MUII_ButtonBack, MUIA_InputMode, MUIV_InputMode_RelVerify,
            MUIA_Text_Contents, "", End;
        cell_g[i] = VGroup, MUIA_Group_PageMode, TRUE, Child, cell_b[i], Child, RectangleObject, End, End;
        DoMethod(cell_b[i], MUIM_Notify, MUIA_Pressed, FALSE, MUIV_Notify_Self, 3, MUIM_CallHook, (ULONG)&day_hook, i);
        DoMethod(cal, OM_ADDMEMBER, (ULONG)cell_g[i]);
    }
    for (i = 0; i < 3; i++) {
        hms_s[i] = num_field("555");
        DoMethod(hms_s[i], MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
                 (ULONG)&step_hook, 0);
    }
    tsub = pm_button("\33c-", &step_hook, -1, NULL);
    tadd = pm_button("\33c+", &step_hook, 1, NULL);
    DoMethod(year_s, MUIM_Notify, MUIA_String_Acknowledge, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&year_hook, 0);
    DoMethod(month_c, MUIM_Notify, MUIA_Cycle_Active, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
             (ULONG)&month_hook, MUIV_TriggerValue);
    return HGroup, MUIA_Group_SameWidth, TRUE,
        Child, VGroup, GroupFrame, MUIA_Background, MUII_GroupBack,
            Child, HGroup, Child, month_c, Child, HVSpace, Child, ysub, Child, year_s, Child, yadd, End,
            Child, cal,
            End,
        Child, VGroup, GroupFrame, MUIA_Background, MUII_GroupBack,
            Child, VSpace(0),
            Child, HGroup,
                Child, HVSpace,
                Child, hms_s[0], Child, CLabel2(":"), Child, hms_s[1], Child, CLabel2(":"), Child, hms_s[2],
                Child, HGroup, MUIA_Group_Spacing, 0, Child, tsub, Child, tadd, End,
                Child, HVSpace,
                End,
            Child, VSpace(0),
            End,
        End;
}

static void after(Page *p)
{
    (void)p;
    now_read();
    start_cd = cd;
    active_s = NULL;
    if (!win_notified && win) {
        DoMethod(win, MUIM_Notify, MUIA_Window_ActiveObject, MUIV_EveryTime, MUIV_Notify_Self, 3, MUIM_CallHook,
                 (ULONG)&active_hook, MUIV_TriggerValue);
        win_notified = 1;
    }
    all_show();
}

/* Use: TR_SETSYSTIME to the date of the calendar and the time of the fields, or the time of now when no field was
 * changed (692-723), 0 micros (prefs.c:31-44); Save: WriteBattClock first (48-57) */
static const char *write_time(Page *p, int archive)
{
    struct ClockData c = cd;
    struct MsgPort *mp;
    struct timerequest *tr;
    ULONG secs;
    (void)p;
    if (!frozen) {
        struct ClockData n;
        struct DateStamp ds;
        DateStamp(&ds);
        Amiga2Date((ULONG)ds.ds_Days * 86400 + (ULONG)ds.ds_Minute * 60 + ds.ds_Tick / TICKS_PER_SECOND, &n);
        c.hour = n.hour; c.min = n.min; c.sec = n.sec;
    }
    secs = Date2Amiga(&c);
    if (archive && (BattClockBase = OpenResource((STRPTR)"battclock.resource")) != NULL) WriteBattClock(secs);
    if (!(mp = CreateMsgPort())) return "out of memory";
    if (!(tr = (struct timerequest *)CreateIORequest(mp, sizeof(*tr)))) { DeleteMsgPort(mp); return "out of memory"; }
    if (OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)tr, 0)) {
        DeleteIORequest((struct IORequest *)tr);
        DeleteMsgPort(mp);
        return "cannot open timer.device";
    }
    tr->tr_node.io_Command = TR_SETSYSTIME;
    tr->tr_time.tv_secs = secs;
    tr->tr_time.tv_micro = 0;
    DoIO((struct IORequest *)tr);
    CloseDevice((struct IORequest *)tr);
    DeleteIORequest((struct IORequest *)tr);
    DeleteMsgPort(mp);
    return NULL;
}

static void ex(void)
{
    if (LocaleBase) CloseLibrary((struct Library *)LocaleBase);
    LocaleBase = NULL;
    win_notified = 0;
}
#endif

static const Module mod = {
    .name = "Time_Apollo", .title = "Time", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/Time",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "Time Preferences", .after = AFTER(after), .exit = EXIT(ex),
    .write = WRITE(write_time),
    .mflags = MF_EXT, .cli = time_cli,
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Time 1.1",
        "The system date and time of ApolloOS; Save also sets the battery-backed clock.",
           "ApolloOS")
AP_MODULE(mod, Time_Apollo, "0.1 (25.11.2026)")

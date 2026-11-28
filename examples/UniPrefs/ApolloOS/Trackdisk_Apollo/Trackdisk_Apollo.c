/* Trackdisk_Apollo - ApolloOS Prefs/Trackdisk 41.5 (AROS, workbench/prefs/trackdisk, git 6230dc2a): the "No click"
 * flag and the retry count of floppy units 0 and 1 (trackdisk.device TDU_PublicUnit). Use sets them in the units at
 * once; Save also writes SYS:Prefs/Presets/trackdisk.prefs (a 52-byte tag list), which IPrefs applies at boot
 * (workbench/c/iprefs/trackdiskprefs.c). No IFF file: MK_ACTION. Spec: docs/trackdisk-apollo-spec-2026-11-25.md.
 *
 * Original bugs not copied (spec section 8): 1 a failed Open or Write of the file is silent (here: the error, the
 * units are still set as Use does); 2 the editor has no CLI at all (__nocommandline): here as well, the page opens.
 */
#include "kit.h"
#include "apollo_b.h"

#define TD_FILE "SYS:Prefs/Presets/trackdisk.prefs"   /* TRACKDISK_PREFS_NAME (prefs/trackdisk.h:6) */

/* no ReadArgs (trackdisk_prefs.c:41 __nocommandline, main(void)): every start opens the window */
static int td_cli(const char *from, int save, char *msg, int msglen)
{
    (void)from; (void)save; (void)msg; (void)msglen;
    return -1;
}

#ifndef AP_NO_GUI
#define CATALOG "System/Prefs/Trackdisk.catalog"   /* locale.c:12, numbers = trackdisk.cd order */
#include <devices/trackdisk.h>

static Object *grp[APB_TD_UNITS], *noclick[APB_TD_UNITS], *retries[APB_TD_UNITS];
static char label[APB_TD_UNITS][64];
static u32 st_flags[APB_TD_UNITS], st_retry[APB_TD_UNITS];
static int disabled[APB_TD_UNITS];

/* LoadPrefs (153-164): the values of each unit that opens; the others are ghosted with InitUnitPrefs' 0 and 3 */
static void units_read(void)
{
    struct MsgPort *mp = CreateMsgPort();
    struct IOStdReq *io = mp ? (struct IOStdReq *)CreateIORequest(mp, sizeof(struct IOStdReq)) : NULL;
    int i;
    for (i = 0; i < APB_TD_UNITS; i++) {
        st_flags[i] = 0;
        st_retry[i] = 3;
        disabled[i] = 1;
        if (io && !OpenDevice((STRPTR)TD_NAME, i, (struct IORequest *)io, 0)) {
            struct TDU_PublicUnit *u = (struct TDU_PublicUnit *)io->io_Unit;
            st_flags[i] = u->tdu_PubFlags;
            st_retry[i] = u->tdu_RetryCnt;
            disabled[i] = 0;
            CloseDevice((struct IORequest *)io);
        }
    }
    if (io) DeleteIORequest((struct IORequest *)io);
    if (mp) DeleteMsgPort(mp);
}

/* UsePrefs (192-207): PubFlags and RetryCnt into every unit that opened at the start */
static void units_set(const u32 *flags, const u32 *retry)
{
    struct MsgPort *mp = CreateMsgPort();
    struct IOStdReq *io = mp ? (struct IOStdReq *)CreateIORequest(mp, sizeof(struct IOStdReq)) : NULL;
    int i;
    for (i = 0; io && i < APB_TD_UNITS; i++)
        if (!disabled[i] && !OpenDevice((STRPTR)TD_NAME, i, (struct IORequest *)io, 0)) {
            struct TDU_PublicUnit *u = (struct TDU_PublicUnit *)io->io_Unit;
            u->tdu_PubFlags = (UBYTE)flags[i];
            u->tdu_RetryCnt = (UBYTE)retry[i];
            CloseDevice((struct IORequest *)io);
        }
    if (io) DeleteIORequest((struct IORequest *)io);
    if (mp) DeleteMsgPort(mp);
}

/* ControlsToPrefs (166-176): PubFlags = TDPF_NOCLICK or 0, RetryCnt = the slider */
static void controls(u32 *flags, u32 *retry)
{
    int i;
    for (i = 0; i < APB_TD_UNITS; i++) {
        LONG s = 0, v = 0;
        get(noclick[i], MUIA_Selected, &s);
        get(retries[i], MUIA_Numeric_Value, &v);
        flags[i] = s ? TDPF_NOCLICK : 0;
        retry[i] = (u32)v;
    }
}

static int pending(Page *p)
{
    u32 f[APB_TD_UNITS], r[APB_TD_UNITS];
    (void)p;
    controls(f, r);
    return memcmp(f, st_flags, sizeof(f)) || memcmp(r, st_retry, sizeof(r));
}

/* CreateDriveControls (119-144): a framed row per unit, "Drive %u", "No click:" toggle image, "Retries:" slider 1..10 */
static Object *page(Page *p)
{
    Object *g = VGroup, End;
    int i;
    p->wintitle = TR(6, "trackdisk.device preferences");
    p->pending = pending;
    for (i = 0; i < APB_TD_UNITS; i++) {
        snprintf(label[i], sizeof(label[i]), TR(7, "Drive %u"), i);
        noclick[i] = ImageObject, MUIA_Image_Spec, MUII_CheckMark, MUIA_InputMode, MUIV_InputMode_Toggle,
            MUIA_CycleChain, TRUE, MUIA_Frame, MUIV_Frame_ImageButton, MUIA_ShowSelState, FALSE, End;
        retries[i] = SliderObject, MUIA_CycleChain, TRUE, MUIA_Numeric_Min, 1, MUIA_Numeric_Max, 10, End;
        grp[i] = HGroup, MUIA_FrameTitle, label[i], MUIA_Background, MUII_GroupBack, MUIA_Frame, MUIV_Frame_Group,
            Child, Label(TR(8, "No click:")), Child, noclick[i],
            Child, Label(TR(9, "Retries:")), Child, retries[i],
            End;
        DoMethod(g, OM_ADDMEMBER, (ULONG)grp[i]);
    }
    return g;
}

static void after(Page *p)
{
    int i;
    (void)p;
    units_read();
    for (i = 0; i < APB_TD_UNITS; i++) {
        nnset(noclick[i], MUIA_Selected, (st_flags[i] & TDPF_NOCLICK) != 0);
        nnset(retries[i], MUIA_Numeric_Value, st_retry[i]);
        set(grp[i], MUIA_Disabled, disabled[i]);
    }
}

/* main 89-98: Save = SavePrefs (178-190) then UsePrefs; Use = UsePrefs */
static const char *write_td(Page *p, int archive)
{
    u32 f[APB_TD_UNITS], r[APB_TD_UNITS];
    const char *err = NULL;
    (void)p;
    controls(f, r);
    if (archive) {
        u8 buf[APB_TD_SIZE];
        BPTR fh;
        apb_td_build(buf, f, r);
        if (!(fh = Open((STRPTR)TD_FILE, MODE_NEWFILE))) err = "cannot write " TD_FILE;
        else {
            if (Write(fh, buf, APB_TD_SIZE) != APB_TD_SIZE) err = "cannot write " TD_FILE;
            Close(fh);
        }
    }
    units_set(f, r);
    memcpy(st_flags, f, sizeof(f));
    memcpy(st_retry, r, sizeof(r));
    return err;
}
#endif

static const Module mod = {
    .name = "Trackdisk_Apollo", .title = "Trackdisk", .version = "0.1", .kind = MK_ACTION, .editor = "SYS:Prefs/Trackdisk",
    .categories = AP_CATEGORY_APOLLOOS,
    .page = PAGE(page), .wintitle = "trackdisk.device preferences", .after = AFTER(after),
    .write = WRITE(write_td),
    .mflags = MF_EXT, .cli = td_cli,
};

AP_INFO_OS("Renaud Schweingruber",
        "ApolloOS Trackdisk 41.5",
        "Floppy drives 0 and 1 of ApolloOS: no click and the number of retries; Save also writes SYS:Prefs/Presets/trackdisk.prefs.",
           "ApolloOS")
AP_MODULE(mod, Trackdisk_Apollo, "0.1 (25.11.2026)")

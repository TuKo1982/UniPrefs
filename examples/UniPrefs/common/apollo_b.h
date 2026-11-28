/* apollo_b.h - the pure parts (no AmigaOS calls) of IControl_Apollo, Input_Apollo, Serial_Apollo, Time_Apollo and
 * Trackdisk_Apollo: what the ApolloOS editors do to the values when they write, the ranges of their gadgets and the
 * trackdisk.prefs format. Included by those modules and by the host tests (tests/test_core.c apollo_b_tests).
 * Sources: ApolloOS git 6230dc2a, file:line as cited; specs docs/<editor>-apollo-spec-2026-11-25.md. */
#ifndef APOLLO_B_H
#define APOLLO_B_H

#include "prefsfile.h"

/* big-endian fields (the modules have no pf_get/pf_put: not in the host table) */
static inline s32 apb_get(const u8 *p, int size, int sgn)
{
    u32 v = 0;
    int i;
    for (i = 0; i < size; i++) v = v << 8 | p[i];
    if (sgn && size < 4 && (v & (1u << (size * 8 - 1)))) v |= ~0u << (size * 8);
    return (s32)v;
}
static inline void apb_put(u8 *p, int size, s32 v)
{
    int i;
    for (i = size - 1; i >= 0; i--) { p[i] = (u8)v; v = (s32)((u32)v >> 8); }
}

static inline long apb_clamp(long v, long lo, long hi) { return v < lo ? lo : v > hi ? hi : v; }   /* Zune numeric.c:159 */

/* ---- IControl ----------------------------------------------------------- */

/* Gadgets2IControlPrefs (icontroleditor.c:192-249), on the 34-byte ICTL data after the gadgets were read:
 * ICF_PULLDOWNTITLEMENUS only with ICF_POPUPMENUS (204-210), ic_VDragModes[0] only the four bounds (228-240),
 * ICF_AVOIDWINBORDERERASE always (246) */
static inline void apb_ictl_gui_write(u8 *d)
{
    u32 f = (u32)apb_get(d + 20, 4, 0);
    if (!(f & (1u << 16))) f &= ~(1u << 17);
    f |= 1u << 14;
    apb_put(d + 20, 4, (s32)f);
    apb_put(d + 30, 2, apb_get(d + 30, 2, 0) & 0x000F);
}

/* ---- Input -------------------------------------------------------------- */

#define APB_INPT 116          /* struct FileInputPrefs (input/prefs.h:49-63) */
#define APB_KMSW 70           /* struct FileKMSPrefs (input/prefs.h:65-72) */

/* a timeval field as the editor's sliders give it back: the slider value from the field (InputPrefs2Gadgets
 * ipeditor.c:494-496), clamped by Zune (numeric.c:159), then the field from the slider (Gadgets2InputPrefs 406-429) */
static inline void apb_tv_put(u8 *p, unsigned long total)
{
    apb_put(p, 4, (s32)(total / 1000000));
    apb_put(p + 4, 4, (s32)(total % 1000000));
}
static inline unsigned long apb_tv_total(const u8 *p)
{
    return (unsigned long)(u32)apb_get(p, 4, 0) * 1000000ul + (u32)apb_get(p + 4, 4, 0);
}
/* RepeatRate: slider 0..12 = 12 - micros / 20000, written (12 - slider) * 20000 micros, 0 seconds */
static inline long apb_rate_slider(const u8 *p) { return apb_clamp(12 - (long)((u32)apb_get(p + 4, 4, 0) / 20000), 0, 12); }
/* RepeatDelay 0..74, DoubleClick 0..199: total / 20000 - 1, written 20000 + slider * 20000 */
static inline long apb_delay_slider(const u8 *p, long max) { return apb_clamp((long)(apb_tv_total(p) / 20000) - 1, 0, max); }

/* what Gadgets2InputPrefs writes from what InputPrefs2Gadgets showed (no gadget touched): INPT and KMSW data */
static inline void apb_input_gui_write(u8 *i, u8 *k)
{
    long t = apb_get(i + 16, 2, 0);
    apb_tv_put(i + 34, (unsigned long)(12 - apb_rate_slider(i + 34)) * 20000);
    apb_tv_put(i + 26, 20000ul + (unsigned long)apb_delay_slider(i + 26, 74) * 20000);
    apb_tv_put(i + 18, 20000ul + (unsigned long)apb_delay_slider(i + 18, 199) * 20000);
    apb_put(i + 42, 2, apb_get(i + 42, 2, 0) ? 0xFFFF : 0);             /* ~0 or 0 (431-436) */
    apb_put(i + 16, 2, t == 3 || t == 4 ? 4 : t == 2 ? 2 : 1);           /* 539-556, then 1 << (2 - active) (440) */
    i[112] = i[113] = i[114] = 0;                                        /* prefs.c:393-396 */
    i[115] = i[115] ? 1 : 0;                                             /* MUIA_Selected (457-458) */
    if (k) k[0] = k[0] ? 1 : 0;                                          /* 460-461 */
}

/* ---- Time --------------------------------------------------------------- */

#define APB_YEAR_MIN 1978     /* YearFunc (time/main.c:287-296) */
#define APB_YEAR_MAX 2099
static inline long apb_year(long y) { return apb_clamp(y, APB_YEAR_MIN, APB_YEAR_MAX); }
/* ClockFunc (time/main.c:384-405): the hour (max 23), minute or second (max 59) field plus diff (-1, +1, or 0 when
 * typed): below 0 wraps to max, above max to 0 */
static inline long apb_time_step(long n, long diff, long max)
{
    n += diff;
    return n < 0 ? max : n > max ? 0 : n;
}

/* ---- Trackdisk ---------------------------------------------------------- */

#define APB_TD_UNITS 2        /* TD_NUMUNITS (compiler/include/prefs/trackdisk.h:4) */
#define APB_TD_SIZE 52        /* struct TrackdiskPrefs (trackdisk_prefs.h:15-27): 2 x 6 ULONGs + TAG_DONE */
#define APB_TDPR_UNITNUM 0x80000000u   /* TAG_USER + 0, 1, 2 (prefs/trackdisk.h:8-10) */
#define APB_TDPR_PUBFLAGS 0x80000001u
#define APB_TDPR_RETRYCNT 0x80000002u

/* the file SavePrefs writes (trackdisk_prefs.c:178-190, InitUnitPrefs 108-117): per unit UnitNum, unit, PubFlags,
 * flags, RetryCnt, count; then TAG_DONE (0); big-endian ULONGs */
static inline void apb_td_build(u8 *out, const u32 *flags, const u32 *retries)
{
    int i;
    for (i = 0; i < APB_TD_UNITS; i++) {
        u8 *u = out + i * 24;
        apb_put(u, 4, (s32)APB_TDPR_UNITNUM); apb_put(u + 4, 4, i);
        apb_put(u + 8, 4, (s32)APB_TDPR_PUBFLAGS); apb_put(u + 12, 4, (s32)flags[i]);
        apb_put(u + 16, 4, (s32)APB_TDPR_RETRYCNT); apb_put(u + 20, 4, (s32)retries[i]);
    }
    apb_put(out + 48, 4, 0);
}

/* how IPrefs reads it at boot (workbench/c/iprefs/trackdiskprefs.c:19-50, defaults 58-61): 8-byte pairs, a UnitNum
 * pair selects the unit (0 first), other pairs for units 0..1 set its value, TAG_DONE ends */
static inline void apb_td_read(const u8 *b, u32 len, u32 *flags, u32 *retries)
{
    u32 p, unit = 0;
    int i;
    for (i = 0; i < APB_TD_UNITS; i++) { flags[i] = 0; retries[i] = 3; }
    for (p = 0; p + 8 <= len; p += 8) {
        u32 tag = (u32)apb_get(b + p, 4, 0), v = (u32)apb_get(b + p + 4, 4, 0);
        if (tag == APB_TDPR_UNITNUM) unit = v;
        else if (unit < APB_TD_UNITS) {
            if (tag == APB_TDPR_PUBFLAGS) flags[unit] = v;
            else if (tag == APB_TDPR_RETRYCNT) retries[unit] = v;
        }
        if (tag == 0) break;
    }
}

#endif

/* pra.h - the pure part of Printer_Apollo (ApolloOS Prefs/Printer 0.1), shared with the host tests.
 * Spec: docs/printer-apollo-spec-2026-11-25.md. "file:line" = ApolloOS source (workbench/prefs/printer unless
 * said otherwise), git 6230dc2a. */
#ifndef PRA_H
#define PRA_H

/* the four structures as m68k lays them out (compiler/include/prefs/printertxt.h:31-76, printergfx.h:22-41) */
#define PRA_TXT 64          /* PrinterTxtPrefs: Reserved 16, Driver 30, Port 1, pad, 8 UWORDs from 48 */
#define PRA_UNT 56          /* PrinterUnitPrefs: Reserved 16, UnitNum 4, OpenDeviceFlags 4, DeviceName 32 */
#define PRA_DEV 52          /* PrinterDeviceUnitPrefs: Reserved 16, UnitNum 4, UnitName 32 */
#define PRA_GFX 38          /* PrinterGfxPrefs: Reserved 16, Aspect .. PrintYOffset 37 */
#define PRA_UNITS 10        /* editor.c:30 */

static inline void pra_w16(unsigned char *d, unsigned v) { d[0] = (unsigned char)(v >> 8); d[1] = (unsigned char)v; }
static inline void pra_w32(unsigned char *d, unsigned long v)
{
    d[0] = (unsigned char)(v >> 24); d[1] = (unsigned char)(v >> 16); d[2] = (unsigned char)(v >> 8); d[3] = (unsigned char)v;
}
static inline unsigned pra_r16(const unsigned char *d) { return ((unsigned)d[0] << 8) | d[1]; }

/* Prefs_Default(unit) (prefs.c:379-422): everything 0, then these fields */
static inline void pra_default(unsigned char *txt, unsigned char *unt, unsigned char *dev, unsigned char *gfx, int unit)
{
    int i;
    for (i = 0; i < PRA_TXT; i++) txt[i] = 0;
    for (i = 0; i < PRA_UNT; i++) unt[i] = 0;
    for (i = 0; i < PRA_DEV; i++) dev[i] = 0;
    for (i = 0; i < PRA_GFX; i++) gfx[i] = 0;
    memcpy(txt + 16, "PostScript", 11);           /* pt_Driver (390) */
    txt[46] = 0;                                  /* pt_Port PP_PARALLEL (391) */
    pra_w16(txt + 48, 1);                         /* pt_PaperType PT_SINGLE (392) */
    pra_w16(txt + 50, 0);                         /* pt_PaperSize PS_US_LETTER (393) */
    pra_w16(txt + 52, 65);                        /* pt_PaperLength (394) */
    pra_w16(txt + 54, 0);                         /* pt_Pitch PP_PICA (395) */
    pra_w16(txt + 56, 0);                         /* pt_Spacing PS_SIX_LPI (396) */
    pra_w16(txt + 58, 5);                         /* pt_LeftMargin (397) */
    pra_w16(txt + 60, 75);                        /* pt_RightMargin (398) */
    pra_w16(txt + 62, 1);                         /* pt_Quality PQ_LETTER (399) */
    pra_w32(unt + 16, (unsigned long)unit);       /* pu_UnitNum (401) */
    memcpy(unt + 24, "printtofile", 12);          /* pu_DeviceName (403) */
    pra_w32(dev + 16, (unsigned long)unit);       /* pd_UnitNum (405) */
    snprintf((char *)dev + 20, 32, "Unit %d", unit);   /* pd_UnitName (406) */
    pra_w16(gfx + 16, 1);                         /* pg_Aspect PA_VERTICAL (408) */
    pra_w16(gfx + 18, 2);                         /* pg_Shade PS_COLOR (409) */
    pra_w16(gfx + 20, 0);                         /* pg_Image PI_POSITIVE (410) */
    pra_w16(gfx + 22, 256);                       /* pg_Threshold (411) */
    gfx[28] = 0; gfx[29] = 0;                     /* pg_GraphicFlags = PGFB_CENTER_IMAGE, a bit number: 0 (414) */
    gfx[30] = 2;                                  /* pg_PrintDensity = PD_FLOYD (415) */
}

/* the reader (prefs.c:79-212): each chunk of its exact size, of any number the last; others ignored */
static inline int pra_size_of(unsigned long id)
{
    switch (id) {
    case 0x50545854UL: return PRA_TXT;   /* PTXT */
    case 0x50554E54UL: return PRA_UNT;   /* PUNT */
    case 0x50444556UL: return PRA_DEV;   /* PDEV */
    case 0x50474658UL: return PRA_GFX;   /* PGFX */
    }
    return -1;
}

/* the paper sizes of the Paper Size cycle in deci-inches (UpdatePrintMax, editor.c:561-580); the file holds the
 * cycle position << 4 (intuition/preferences.h:184-198: US_LETTER 0x00 .. EURO_A8 0xD0); CUSTOM (0x40) and
 * anything else: 0 x 0 */
static inline void pra_paper(unsigned papersize, long *w, long *h)
{
    static const short t[14][2] = {
        { 85, 110 }, { 85, 140 }, { 95, 110 }, { 149, 110 }, { 0, 0 },
        { 841 * 100 / 254, 1189 * 100 / 254 }, { 594 * 100 / 254, 841 * 100 / 254 },
        { 420 * 100 / 254, 594 * 100 / 254 }, { 297 * 100 / 254, 420 * 100 / 254 },
        { 210 * 100 / 254, 297 * 100 / 254 }, { 148 * 100 / 254, 210 * 100 / 254 },
        { 105 * 100 / 254, 148 * 100 / 254 }, { 74 * 100 / 254, 105 * 100 / 254 }, { 52 * 100 / 254, 74 * 100 / 254 } };
    if ((papersize & 0x0F) || (papersize >> 4) >= 14) { *w = *h = 0; return; }
    *w = t[papersize >> 4][0];
    *h = t[papersize >> 4][1];
}

/* deci-inches shown in the units cycle's unit (fromdeci + "%.*f", editor.c:536-547, 757): in with one decimal,
 * mm and pt rounded to whole numbers */
enum { PRA_IN, PRA_MM, PRA_PT };
static inline void pra_to_text(int units, long v, char *buf, int len)
{
    if (units == PRA_IN) snprintf(buf, len, "%s%ld.%ld", v < 0 ? "-" : "", (v < 0 ? -v : v) / 10, (v < 0 ? -v : v) % 10);
    else {
        long x = v * (units == PRA_MM ? 254 : 720);           /* hundredths */
        snprintf(buf, len, "%ld", (x >= 0 ? x + 50 : x - 50) / 100);
    }
}

/* a typed number back to deci-inches (todeci + atof, editor.c:525-534): truncated toward zero */
static inline long pra_from_text(int units, const char *s)
{
    long ip = 0, frac = 0, scale = 1;       /* the number = (ip * scale + frac) / scale, 4 decimals kept */
    int neg = 0, d = 0;
    while (*s == ' ') s++;
    if (*s == '-' || *s == '+') neg = *s++ == '-';
    while (*s >= '0' && *s <= '9') ip = ip * 10 + (*s++ - '0');
    if (*s == '.') {
        s++;
        while (*s >= '0' && *s <= '9') {
            if (d < 4) { frac = frac * 10 + (*s - '0'); scale *= 10; d++; }
            s++;
        }
    }
    {
        long num = ip * scale + frac, r;
        if (units == PRA_IN) r = num * 10 / scale;
        else if (units == PRA_MM) r = num * 100 / (254 * scale);
        else r = num * 10 / (72 * scale);
        return neg ? -r : r;
    }
}

/* the Port cycle for a device name (editor.c:724-743): 0 parallel, 1 serial, 2 printtofile, 3 usbparallel, -1 custom */
static inline int pra_port_of(const char *dev)
{
    static const char *const n[4] = { "parallel", "serial", "printtofile", "usbparallel" };
    int i;
    for (i = 0; i < 4; i++) if (!strcmp(dev, n[i])) return i;
    return -1;
}
static inline const char *pra_device_of(int port)
{
    static const char *const n[4] = { "parallel", "serial", "printtofile", "usbparallel" };
    return port >= 0 && port < 4 ? n[port] : "parallel";
}
/* pt_Port the window writes for a Port cycle position (editor.c:616-633): serial 1, the others PP_PARALLEL */
static inline int pra_pt_port(int port) { return port == 1 ? 1 : 0; }

#endif

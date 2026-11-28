/* sma.h - the pure part of ScreenMode_Apollo (ApolloOS Prefs/ScreenMode 1.12), shared with the host tests.
 * Spec: docs/screenmode-apollo-spec-2026-11-25.md. "file:line" = ApolloOS source, git 6230dc2a. */
#ifndef SMA_H
#define SMA_H

/* struct ScreenModePrefs (compiler/include/prefs/screenmode.h:24-32): Reserved[4], DisplayID, Width, Height, Depth,
 * Control = 28 bytes, written as it is (prefs.c:131-136, 166) */
#define SMA_SIZE      28
#define SMA_OFF_ID    16
#define SMA_OFF_W     20
#define SMA_OFF_H     22
#define SMA_OFF_DEPTH 24
#define SMA_OFF_CTRL  26
#define SMA_INVALID   0xFFFFFFFFUL     /* INVALID_ID (prefs.c:280) */
#define SMA_STD       0xFFFFU          /* ~0: the mode's nominal size (smeditor.c:63-69) */

static inline void sma_put16(unsigned char *d, unsigned v) { d[0] = (unsigned char)(v >> 8); d[1] = (unsigned char)v; }
static inline unsigned sma_get16(const unsigned char *d) { return ((unsigned)d[0] << 8) | d[1]; }

/* Prefs_Default (prefs.c:263-290): Reserved 0, the Workbench screen's mode (INVALID_ID without a public screen), the
 * Workbench width, height and depth of GetPrefs, Control 0 */
static inline void sma_default(unsigned char *d, unsigned long id, unsigned w, unsigned h, unsigned depth)
{
    int i;
    for (i = 0; i < SMA_SIZE; i++) d[i] = 0;
    d[SMA_OFF_ID] = (unsigned char)(id >> 24);
    d[SMA_OFF_ID + 1] = (unsigned char)(id >> 16);
    d[SMA_OFF_ID + 2] = (unsigned char)(id >> 8);
    d[SMA_OFF_ID + 3] = (unsigned char)id;
    sma_put16(d + SMA_OFF_W, w);
    sma_put16(d + SMA_OFF_H, h);
    sma_put16(d + SMA_OFF_DEPTH, depth);
}

/* AdjustWidth / AdjustHeight (smproperties.c:183-201) */
static inline long sma_adjust(long v, long lo, long hi)
{
    if (v < lo) v = lo;
    if (v > hi) v = hi;
    return v;
}

/* what the window writes for a size (smeditor.c:62-70): the nominal size is written as ~0 */
static inline unsigned sma_store_dim(unsigned v, unsigned nominal)
{
    v &= 0xFFFF;
    return v == (nominal & 0xFFFF) ? SMA_STD : v;
}

/* the depth slider (smproperties.c:252-301): 1..MaxDepth, or MaxDepth alone (disabled) from 9 bits on */
static inline void sma_depth_range(unsigned maxdepth, unsigned *lo, unsigned *hi, int *variable)
{
    *lo = maxdepth > 8 ? maxdepth : 1;
    *hi = maxdepth;
    *variable = maxdepth <= 8;
}

/* the slider's value for a depth read from a file (smproperties.c:378-387, 297-301): a fixed depth stays MaxDepth,
 * -1 = MaxDepth, else the value kept inside the slider's range (MUI clamps the level) */
static inline unsigned sma_depth_shown(int depth, unsigned maxdepth)
{
    unsigned lo, hi;
    int var;
    sma_depth_range(maxdepth, &lo, &hi, &var);
    if (!var || depth == -1) return hi;
    if (depth < (int)lo) return lo;
    if (depth > (int)hi) return hi;
    return (unsigned)depth;
}

/* Frequency (smattributes.c:273-292): line rate = pixel clock / pixels per line, a colour clock being 280 ns, so
 * 1e9 / (280 * TotalColorClocks) Hz; the frame rate = line rate / TotalRows. 0 = not shown (bug 4: the original
 * divides by zero for a pixel clock over 280 ns) */
static inline int sma_rates(unsigned long colorclocks, unsigned long rows, unsigned long *hz, unsigned long *khz)
{
    unsigned long line;
    if (!colorclocks || !rows) return 0;
    line = 1000000000UL / (280UL * colorclocks);
    *khz = line / 1000;
    *hz = line / rows;
    return 1;
}

/* "Maximum Colors" (smattributes.c:251): 1 << MaxDepth, at most 24 bits */
static inline unsigned long sma_colors(unsigned maxdepth)
{
    return 1UL << (maxdepth > 24 ? 24 : maxdepth);
}

#endif

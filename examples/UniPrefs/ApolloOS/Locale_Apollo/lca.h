/* lca.h - the pure part of Locale_Apollo (ApolloOS Prefs/Locale 2.4), shared with the host tests.
 * Spec: docs/locale-apollo-spec-2026-11-25.md. "file:line" = ApolloOS source (workbench/prefs/locale), git 6230dc2a. */
#ifndef LCA_H
#define LCA_H

/* struct LocalePrefs (compiler/include/prefs/locale.h): Reserved 16, RegionName 32, PreferredLanguages 10 x 30,
 * GMTOffset 4 (348), Flags 4 (352), RegionData 504 (356) = 860 bytes */
#define LCA_SIZE     860
#define LCA_NAME     16
#define LCA_LANGS    48
#define LCA_GMT      348
#define LCA_FLAGS    352
#define LCA_CTRY     356
#define LCA_CTRYSIZE 504
#define LCA_GMTCLOCK 0x10000UL     /* LOCF_GMT_CLOCK (compiler/include/libraries/locale.h:88) */

/* Prefs_Default (prefs.c:711-738): Reserved 0, "united_states", no languages, GMTOffset 5 * 60, Flags 0; the region
 * data comes from LOCALE:Countries/united_states.country (lca_region) */
static inline void lca_default(unsigned char *d)
{
    int i;
    for (i = 0; i < LCA_SIZE; i++) d[i] = 0;
    memcpy(d + LCA_NAME, "united_states", 14);
    d[LCA_GMT + 2] = 300 >> 8;
    d[LCA_GMT + 3] = 300 & 0xff;
}

static inline unsigned long lca_be32(const unsigned char *d)
{
    return ((unsigned long)d[0] << 24) | ((unsigned long)d[1] << 16) | ((unsigned long)d[2] << 8) | d[3];
}

/* Prefs_LoadRegion (prefs.c:314-388): a FORM whose chunks are stepped through (StopChunk PRHD, IFFPARSE_STEP): the
 * first CTRY of exactly 504 bytes; NULL = none (the region data is then left as it was) */
static inline const unsigned char *lca_region(const unsigned char *f, unsigned long len)
{
    unsigned long pos, n;
    if (len < 12 || lca_be32(f) != 0x464F524DUL) return NULL;          /* FORM */
    if (lca_be32(f + 4) + 8 < len) len = lca_be32(f + 4) + 8;
    for (pos = 12; pos + 8 <= len; pos += 8 + n + (n & 1)) {
        n = lca_be32(f + pos + 4);
        if (n > len - pos - 8) break;
        if (lca_be32(f + pos) == 0x43545259UL && n == LCA_CTRYSIZE) return f + pos + 8;   /* CTRY */
    }
    return NULL;
}

/* the 36 zones of the map, minutes east of UTC (page_timezone.c:69-107) */
static const short lca_zones[36] = {
    0, 60, 120, 180, 210, 240, 270, 300, 330, 360, 390, 420, 480, 540, 570, 600, 630, 660, 690, 720, 780,
    -720, -660, -600, -570, -540, -510, -480, -420, -360, -300, -240, -210, -180, -120, -60 };

/* the zone of an offset, -1 = not one of the 36 (page_timezone.c:897-911) */
static inline int lca_zone_of(long east)
{
    int i;
    for (i = 0; i < 36; i++) if (lca_zones[i] == east) return i;
    return -1;
}

/* the city list (cities.h:17-89): name, offset as [+-]HHMM */
static const struct { const char *name; short hhmm; } lca_cities[] = {
    { "Abu Dhabi", 400 }, { "Adelaide", 930 }, { "Alaska (YST)", -900 }, { "Almaty (ZP6)", 600 },
    { "Amsterdam", 100 }, { "Athens", 200 }, { "Azores", -100 }, { "Baghdad", 300 }, { "Bangkok", 700 },
    { "Beijing", 800 }, { "Berlin", 100 }, { "Bombay", 530 }, { "Budapest", 100 }, { "Buenos Aires", -300 },
    { "Cairo", 200 }, { "Calcutta", 530 }, { "Canada Atlantic Time (AST/EDT)", -400 },
    { "Cape Verde Island (WAT)", -100 }, { "Casablanca (GMT/UTC)", 0 }, { "Darwin", 930 }, { "Dhaka", 600 },
    { "Eastern Europe", 200 }, { "Eniwetok", -1200 }, { "Georgetown", -300 }, { "Guam", 1000 }, { "Hanoi", 700 },
    { "Hawaii (HST)", -1000 }, { "Hobart (EAST)", 1000 }, { "Hong Kong", 800 }, { "Islamabad", 500 },
    { "Istanbul (EET)", 200 }, { "Jakarta (WAST)", 700 }, { "Jerusalem", 200 }, { "Kabul", 430 },
    { "Karachi (ZP5)", 500 }, { "Kuwait (BT)", 300 }, { "Kwajalein (IDLW)", -1200 }, { "London", 0 },
    { "Madrid", 100 }, { "Marshall Islands (IDLE)", 1200 }, { "Mexico City (CST/MDT)", -600 },
    { "Mid Atlantic (AT)", -200 }, { "Midway Islands", -1100 }, { "Moscow", 300 }, { "Muscat", 400 },
    { "New Caledonia", 1000 }, { "New Delhi", 530 }, { "Newfoundland", -330 }, { "New Zealand", 1200 },
    { "Paris", 100 }, { "Prague", 100 }, { "Pyongyang", 830 }, { "Rome (CET)", 100 }, { "Samoa (NZST)", 1200 },
    { "Seoul", 900 }, { "Singapore (CCT)", 800 }, { "Solomon Islands", 1000 }, { "Stockholm", 100 },
    { "St. Petersburg", 300 }, { "Sydney", 1000 }, { "Tbilisi(ZP4)", 400 }, { "Tehran", 330 },
    { "Tijuana (PST)", -800 }, { "Tokyo (JST)", 900 }, { "USA Central Standard", -600 },
    { "USA Eastern Standard (EST)", -500 }, { "USA Mountain Standard (MST)", -700 },
    { "USA Pacific Standard", -800 },
};
#define LCA_NCITIES ((int)(sizeof(lca_cities) / sizeof(lca_cities[0])))

/* a city's lp_GMTOffset (minutes west): hours and minutes (bug 3 not copied: the original drops the minutes,
 * page_timezone.c:576) */
static inline long lca_city_gmt(int i)
{
    int v = lca_cities[i].hhmm;
    long east = (v / 100) * 60 + v % 100;
    return -east;
}

/* the zone text (page_timezone.c:369-385): the offset without its sign; 60 -> catalog 30, whole hours -> 31,
 * else 32; fmt1/fmt2/fmt3 are those catalog texts */
static inline void lca_zone_text(char *buf, int len, long gmt, const char *f1, const char *f2, const char *f3)
{
    long m = gmt < 0 ? -gmt : gmt;
    if (m == 60) snprintf(buf, len, "%s", f1);
    else if (m % 60) snprintf(buf, len, f3, m / 60, m % 60);
    else snprintf(buf, len, f2, m / 60);
}

/* a list name from a file name (ScanDirectory, prefs.c:236-274): up to the first '.', the first letter upper case,
 * then (native name first for a language) each '_' a space and the letter after the last '_' upper case */
static inline void lca_real(char *real, int len, const char *file)
{
    int i;
    for (i = 0; i < len - 1 && file[i] && file[i] != '.'; i++) real[i] = file[i];
    real[i] = 0;
}
static inline char lca_upper(char c)
{
    unsigned char u = (unsigned char)c;
    if ((u >= 'a' && u <= 'z') || (u >= 0xE0 && u <= 0xFE && u != 0xF7)) return (char)(u - 0x20);
    return c;
}
static inline void lca_display(char *s)
{
    char *p = s;
    if (*s) *s = lca_upper(*s);
    while ((p = strchr(p, '_')) != NULL) {
        *p = ' ';
        if (p[1] && !strchr(p, '_')) p[1] = lca_upper(p[1]);
    }
}

/* the native name of a .language file: the text after "$NLANG:" (GetAROSLanguageAttribs, prefs.c:139-212) */
static inline int lca_native(const unsigned char *f, unsigned long len, char *out, int outlen)
{
    unsigned long i, j;
    for (i = 0; i + 7 <= len; i++)
        if (!memcmp(f + i, "$NLANG:", 7)) {
            for (j = i + 7; j < len && f[j]; j++) ;
            if (j >= len) return 0;
            snprintf(out, outlen, "%.*s", (int)(j - i - 7), (const char *)f + i + 7);
            return 1;
        }
    return 0;
}

#endif

/* textfix.c - pure text transforms used by DefBrowser (see textfix.h). */
#include <string.h>
#include "textfix.h"

static int lower(int c) { return (c >= 'A' && c <= 'Z') ? c + 32 : c; }

int tf_strnicmp(const char *a, const char *b, int n)
{
    while (n != 0) {
        int ca = lower((unsigned char)*a), cb = lower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        if (!ca) return 0;
        a++; b++;
        if (n > 0) n--;
    }
    return 0;
}

const char *tf_filepart(const char *path)
{
    const char *p = path, *r = path;
    for (; *p; p++)
        if (*p == ':' || *p == '/') r = p + 1;
    return r;
}

static int copy_out(const char *line, char *out, int outsz, int rc)
{
    int n = (int)strlen(line);
    if (n >= outsz) return FIX_TOOLONG;
    memcpy(out, line, n + 1);
    return rc;
}

int mime_fix_line(const char *line, const char *cmd, char *out, int outsz)
{
    const char *f[5];   /* starts of fields 0..3, and of the rest (field 4) */
    const char *p = line;
    int i, len;

    f[0] = line;
    for (i = 1; i < 5; i++) {
        p = strchr(p, ',');
        if (!p) return copy_out(line, out, outsz, FIX_NONE);
        f[i] = ++p;
    }
    len = (int)(f[1] - f[0]) - 1;
    if (len != 9 || tf_strnicmp(f[0], "text/html", 9) != 0)
        return copy_out(line, out, outsz, FIX_NONE);

    len = (int)(f[4] - f[3]) - 1;   /* length of the command field */
    if (len == (int)strlen(cmd) && strncmp(f[3], cmd, len) == 0)
        return copy_out(line, out, outsz, FIX_ALREADY);

    {
        int head = (int)(f[3] - line);
        int clen = (int)strlen(cmd);
        int tail = (int)strlen(f[4]);
        if (head + clen + 1 + tail >= outsz) return FIX_TOOLONG;
        memcpy(out, line, head);
        memcpy(out + head, cmd, clen);
        out[head + clen] = ',';
        memcpy(out + head + clen + 1, f[4], tail + 1);
    }
    return FIX_CHANGED;
}

int tf_file_url(const char *path, int style, char *out, int outsz)
{
    static const char hex[] = "0123456789ABCDEF";
    const char *pre = style == 0 ? "file:///" : style == 1 ? "file://localhost/" : "";
    int n = (int)strlen(pre);
    if (n >= outsz) return 0;
    memcpy(out, pre, n);
    for (; *path; path++) {
        unsigned char c = (unsigned char)*path;
        if (style != 2 && (c == ' ' || c == '%' || c == '"' || c == '#' || c == '?')) {
            if (n + 3 >= outsz) return 0;
            out[n++] = '%';
            out[n++] = hex[c >> 4];
            out[n++] = hex[c & 15];
        } else {
            if (n + 1 >= outsz) return 0;
            out[n++] = (char)c;
        }
    }
    out[n] = 0;
    return 1;
}

int tf_has_scheme(const char *s)
{
    static const char *const bare[] = { "mailto:", "about:", "news:", "javascript:", "data:", 0 };
    const char *p = s;
    int i;
    for (i = 0; bare[i]; i++)
        if (tf_strnicmp(s, bare[i], (int)strlen(bare[i])) == 0) return 1;
    while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') ||
           (p > s && ((*p >= '0' && *p <= '9') || *p == '+' || *p == '-' || *p == '.')))
        p++;
    return p > s && p[0] == ':' && p[1] == '/' && p[2] == '/';
}

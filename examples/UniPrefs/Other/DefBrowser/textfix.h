/* textfix.h - pure text transforms used by DefBrowser.
 * No AmigaOS calls here: this file is also built and tested on the host
 * (tests/test_textfix.c). */
#ifndef DEFBROWSER_TEXTFIX_H
#define DEFBROWSER_TEXTFIX_H

/* Return codes of the *_fix_line() functions */
#define FIX_NONE    0   /* line does not concern us, out = copy of line */
#define FIX_CHANGED 1   /* line rewritten into out                      */
#define FIX_ALREADY 2   /* line already uses the launcher, out = copy   */
#define FIX_TOOLONG -1  /* out buffer too small                         */

/* ENVARC:MIME.prefs line: "type,exts,dir,command,n,n,n,n".
 * For type "text/html" the command field is replaced by cmd. */
int mime_fix_line(const char *line, const char *cmd, char *out, int outsz);

/* File part of an AmigaDOS path (after the last ':' or '/'). */
const char *tf_filepart(const char *path);

/* Case-insensitive ASCII compare, n < 0 = whole strings. */
int tf_strnicmp(const char *a, const char *b, int n);

/* Build a file URL from an absolute AmigaDOS path.
 * style 0 = "file:///Vol:dir/f", 1 = "file://localhost/Vol:dir/f", 2 = plain path.
 * Styles 0/1 escape ' ', '%', '"', '#' and '?' as %XX. Returns 0 if too long. */
int tf_file_url(const char *path, int style, char *out, int outsz);

/* Does s start with a URL scheme ("http:", "mailto:", "about:", ...)?
 * A one-letter-or-more word followed by ':' then "//" counts, plus the
 * known schemes without "//" (mailto, about, news, javascript, data). */
int tf_has_scheme(const char *s);

#endif

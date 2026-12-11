/* strbuf.h - a tiny growable text buffer.
 *
 * Used when a function has to build text of unknown length (the save-file
 * text, JSON for the web version). Append with sb_printf(); when you are
 * done, either read ->data or take ownership with sb_take().
 */
#ifndef STRBUF_H
#define STRBUF_H

#include <stddef.h>

typedef struct {
    char *data;    /* always '\0'-terminated once sb_init succeeded */
    size_t len;    /* characters used, not counting the '\0' */
    size_t cap;    /* bytes allocated */
    int failed;    /* set to 1 if memory ran out; later appends do nothing */
} StrBuf;

void sb_init(StrBuf *sb);

/* printf-style append. Returns 1 on success, 0 if memory ran out. */
int sb_printf(StrBuf *sb, const char *fmt, ...);

/* Append `text` with JSON string escaping (no surrounding quotes). */
int sb_add_json_escaped(StrBuf *sb, const char *text);

/* Hand the finished text to the caller (who must free() it).
 * Returns NULL if memory ran out. The buffer must not be used afterwards. */
char *sb_take(StrBuf *sb);

/* Free the buffer if you did not call sb_take(). */
void sb_free(StrBuf *sb);

#endif

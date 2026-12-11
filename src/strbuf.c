#include "strbuf.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

void sb_init(StrBuf *sb)
{
    sb->cap = 256;
    sb->len = 0;
    sb->failed = 0;
    sb->data = malloc(sb->cap);
    if (sb->data == NULL) {
        sb->failed = 1;
        sb->cap = 0;
    } else {
        sb->data[0] = '\0';
    }
}

/* Make sure there is room for `extra` more characters plus the '\0'. */
static int sb_reserve(StrBuf *sb, size_t extra)
{
    if (sb->failed) {
        return 0;
    }
    size_t needed = sb->len + extra + 1;
    if (needed <= sb->cap) {
        return 1;
    }
    size_t new_cap = sb->cap;
    while (new_cap < needed) {
        new_cap *= 2; /* doubling keeps the number of realloc calls small */
    }
    char *bigger = realloc(sb->data, new_cap);
    if (bigger == NULL) {
        sb->failed = 1;
        return 0;
    }
    sb->data = bigger;
    sb->cap = new_cap;
    return 1;
}

int sb_printf(StrBuf *sb, const char *fmt, ...)
{
    if (sb->failed) {
        return 0;
    }
    va_list args;
    va_start(args, fmt);
    va_list copy;
    va_copy(copy, args);
    /* First pass: with a NULL buffer vsnprintf only measures the text. */
    int needed = vsnprintf(NULL, 0, fmt, copy);
    va_end(copy);
    if (needed < 0 || !sb_reserve(sb, (size_t)needed)) {
        va_end(args);
        sb->failed = 1;
        return 0;
    }
    vsnprintf(sb->data + sb->len, (size_t)needed + 1, fmt, args);
    va_end(args);
    sb->len += (size_t)needed;
    return 1;
}

int sb_add_json_escaped(StrBuf *sb, const char *text)
{
    for (; *text != '\0'; text++) {
        unsigned char c = (unsigned char)*text;
        if (c == '"') {
            sb_printf(sb, "\\\"");
        } else if (c == '\\') {
            sb_printf(sb, "\\\\");
        } else if (c < 0x20) {
            sb_printf(sb, "\\u%04x", c); /* control characters */
        } else {
            sb_printf(sb, "%c", c);
        }
    }
    return !sb->failed;
}

char *sb_take(StrBuf *sb)
{
    if (sb->failed) {
        free(sb->data);
        sb->data = NULL;
        return NULL;
    }
    char *text = sb->data;
    sb->data = NULL;
    return text;
}

void sb_free(StrBuf *sb)
{
    free(sb->data);
    sb->data = NULL;
}

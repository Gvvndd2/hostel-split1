#include "money.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* WHY NOT float/double FOR MONEY?
 * Computers store floats in binary, and most decimal fractions cannot be
 * stored exactly in binary. 0.10 is really 0.1000000000000000055...
 * Add a few such numbers and tiny errors pile up, so "does everyone's
 * balance add up to exactly zero?" would sometimes be false, and
 * comparing with == would be unreliable. Integers are exact, so we keep
 * whole paise in a long long and only turn them into "12.50" text when
 * showing them to the user. */

MoneyStatus money_parse(const char *text, long long *out_paise)
{
    if (text == NULL || out_paise == NULL) {
        return MONEY_EMPTY;
    }

    /* Skip leading spaces, and ignore trailing spaces by shortening len. */
    while (isspace((unsigned char)*text)) {
        text++;
    }
    size_t len = strlen(text);
    while (len > 0 && isspace((unsigned char)text[len - 1])) {
        len--;
    }
    if (len == 0) {
        return MONEY_EMPTY;
    }
    if (text[0] == '-') {
        return MONEY_NEGATIVE;
    }

    /* Part 1: the rupees, one or more digits. */
    size_t i = 0;
    long long rupees = 0;
    while (i < len && isdigit((unsigned char)text[i])) {
        rupees = rupees * 10 + (text[i] - '0');
        /* Stop early so `rupees` can never overflow. */
        if (rupees > MONEY_MAX_PAISE / 100) {
            return MONEY_TOO_LARGE;
        }
        i++;
    }
    if (i == 0) {
        return MONEY_BAD_FORMAT; /* no digits at the start */
    }

    /* Part 2: optional '.' followed by 1 or 2 digits. */
    long long paise = 0;
    if (i < len) {
        if (text[i] != '.') {
            return MONEY_BAD_FORMAT;
        }
        i++;
        size_t frac_start = i;
        while (i < len && isdigit((unsigned char)text[i])) {
            i++;
        }
        if (i != len) {
            return MONEY_BAD_FORMAT; /* junk after the digits */
        }
        size_t frac_len = len - frac_start;
        if (frac_len == 0) {
            return MONEY_BAD_FORMAT; /* "12." */
        }
        if (frac_len > 2) {
            return MONEY_TOO_MANY_DECIMALS;
        }
        paise = (text[frac_start] - '0') * 10;
        if (frac_len == 2) {
            paise += text[frac_start + 1] - '0';
        }
    }

    long long total = rupees * 100 + paise;
    if (total > MONEY_MAX_PAISE) {
        return MONEY_TOO_LARGE;
    }
    *out_paise = total;
    return MONEY_OK;
}

const char *money_status_text(MoneyStatus status)
{
    switch (status) {
    case MONEY_OK:
        return "ok";
    case MONEY_EMPTY:
        return "Amount is empty.";
    case MONEY_BAD_FORMAT:
        return "Not a valid amount. Use digits like 250 or 99.50.";
    case MONEY_NEGATIVE:
        return "Amount cannot be negative.";
    case MONEY_TOO_MANY_DECIMALS:
        return "Use at most 2 decimal places (paise).";
    case MONEY_TOO_LARGE:
        return "Amount is too large (limit is Rs 100000000).";
    }
    return "unknown money error";
}

void money_format(long long paise, char *buf, size_t size)
{
    const char *sign = "";
    if (paise < 0) {
        sign = "-";
        paise = -paise;
    }
    /* Integer division and remainder split paise into rupees and paise. */
    snprintf(buf, size, "%sRs %lld.%02lld", sign, paise / 100, paise % 100);
}

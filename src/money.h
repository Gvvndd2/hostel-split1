/* money.h - parsing and printing money as integer paise.
 *
 * All money in this program is a `long long` number of PAISE
 * (1 rupee = 100 paise). Rs 12.50 is stored as 1250.
 */
#ifndef MONEY_H
#define MONEY_H

#include <stddef.h>

/* Largest amount accepted for a single entry: Rs 100,000,000.00.
 * A limit keeps every sum we ever do far away from overflowing. */
#define MONEY_MAX_PAISE 10000000000LL

/* Buffer size that is always big enough for money_format(). */
#define MONEY_STR_SIZE 40

typedef enum {
    MONEY_OK = 0,
    MONEY_EMPTY,             /* "" or only spaces */
    MONEY_BAD_FORMAT,        /* letters, commas, "12.", ".5", "+5" ... */
    MONEY_NEGATIVE,          /* starts with '-' */
    MONEY_TOO_MANY_DECIMALS, /* "12.345" */
    MONEY_TOO_LARGE          /* above MONEY_MAX_PAISE */
} MoneyStatus;

/* Parse text such as "12", "12.5" or "12.50" (rupees) into paise.
 * Leading/trailing spaces are ignored. On success returns MONEY_OK and
 * stores the result in *out_paise. On failure *out_paise is untouched. */
MoneyStatus money_parse(const char *text, long long *out_paise);

/* Short human-readable explanation for a MoneyStatus. */
const char *money_status_text(MoneyStatus status);

/* Write paise as text like "Rs 12.50" (or "-Rs 12.50" when negative).
 * `size` should be at least MONEY_STR_SIZE. */
void money_format(long long paise, char *buf, size_t size);

#endif

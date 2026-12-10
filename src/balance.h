/* balance.h - pure logic: net balances and the settle-up plan. */
#ifndef BALANCE_H
#define BALANCE_H

#include "ledger.h"

/* One suggested payment: `from` pays `to` this many paise. */
typedef struct {
    int from;
    int to;
    long long amount;
} Transfer;

/* Compute each member's net balance from the history.
 * out[i] > 0 means member i should receive money, < 0 means they owe.
 * `out` must have room for ledger->member_count values. */
void balance_compute(const Ledger *ledger, long long *out);

/* Sum of n balances. For balances from balance_compute this is always 0. */
long long balance_sum(const long long *balances, int n);

/* Greedy settle-up: repeatedly make the person who owes the most pay the
 * person who is owed the most. Fills out[] and returns how many transfers
 * there are (never more than n - 1 for balances that sum to zero).
 * out[] must have room for n transfers. `balances` is not modified.
 * Returns -1 if memory runs out. */
int settle_suggest(const long long *balances, int n, Transfer *out);

#endif

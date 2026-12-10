#include "balance.h"

#include <stdlib.h>
#include <string.h>

void balance_compute(const Ledger *ledger, long long *out)
{
    for (int i = 0; i < ledger->member_count; i++) {
        out[i] = 0;
    }

    for (int e = 0; e < ledger->entry_count; e++) {
        const Entry *entry = &ledger->entries[e];
        if (entry->type == ENTRY_EXPENSE) {
            /* The payer put the whole amount in... */
            out[entry->payer] += entry->amount;
            /* ...and each participant consumed their share. */
            for (int s = 0; s < entry->share_count; s++) {
                out[entry->shares[s].member] -= entry->shares[s].amount;
            }
        } else {
            /* A paid B: A's debt shrinks (+), B is owed less (-). */
            out[entry->payer] += entry->amount;
            out[entry->receiver] -= entry->amount;
        }
    }
}

long long balance_sum(const long long *balances, int n)
{
    long long sum = 0;
    for (int i = 0; i < n; i++) {
        sum += balances[i];
    }
    return sum;
}

int settle_suggest(const long long *balances, int n, Transfer *out)
{
    if (n <= 0) {
        return 0;
    }
    /* Work on a copy so the caller's balances stay untouched. */
    long long *left = malloc((size_t)n * sizeof(long long));
    if (left == NULL) {
        return -1;
    }
    memcpy(left, balances, (size_t)n * sizeof(long long));

    int count = 0;
    for (;;) {
        int creditor = 0; /* index of the largest positive balance */
        int debtor = 0;   /* index of the most negative balance */
        for (int i = 1; i < n; i++) {
            /* Strict > and < : on a tie the earlier member wins, so the
             * plan is the same every time. */
            if (left[i] > left[creditor]) {
                creditor = i;
            }
            if (left[i] < left[debtor]) {
                debtor = i;
            }
        }
        if (left[creditor] <= 0 || left[debtor] >= 0) {
            break; /* nobody is owed anything, or nobody owes anything */
        }

        long long amount = left[creditor];
        if (-left[debtor] < amount) {
            amount = -left[debtor];
        }
        /* This payment clears at least one of the two people completely,
         * so the loop runs at most n times. */
        out[count].from = debtor;
        out[count].to = creditor;
        out[count].amount = amount;
        count++;
        left[creditor] -= amount;
        left[debtor] += amount;
    }

    free(left);
    return count;
}

#include "report.h"

#include <stdlib.h>
#include <string.h>

#include "balance.h"

static int longest_name(const Ledger *ledger)
{
    int longest = 0;
    for (int i = 0; i < ledger->member_count; i++) {
        int len = (int)strlen(ledger->members[i].name);
        if (len > longest) {
            longest = len;
        }
    }
    return longest;
}

void report_write_balances(FILE *out, const Ledger *ledger)
{
    if (ledger->member_count == 0) {
        fprintf(out, "  (no members yet)\n");
        return;
    }
    long long *balances = malloc((size_t)ledger->member_count * sizeof(long long));
    if (balances == NULL) {
        fprintf(out, "  (out of memory)\n");
        return;
    }
    balance_compute(ledger, balances);

    int width = longest_name(ledger);
    char text[MONEY_STR_SIZE];
    for (int i = 0; i < ledger->member_count; i++) {
        money_format(balances[i], text, sizeof text);
        /* Show "+" in front of positive amounts so the sign is obvious. */
        fprintf(out, "  %-*s  %s%s\n", width, ledger->members[i].name,
                balances[i] > 0 ? "+" : "", text);
    }
    free(balances);
}

void report_write_plan(FILE *out, const Ledger *ledger)
{
    if (ledger->member_count == 0) {
        fprintf(out, "  (no members yet)\n");
        return;
    }
    int n = ledger->member_count;
    long long *balances = malloc((size_t)n * sizeof(long long));
    Transfer *plan = malloc((size_t)n * sizeof(Transfer));
    if (balances == NULL || plan == NULL) {
        fprintf(out, "  (out of memory)\n");
        free(balances);
        free(plan);
        return;
    }
    balance_compute(ledger, balances);
    int count = settle_suggest(balances, n, plan);

    if (count < 0) {
        fprintf(out, "  (out of memory)\n");
    } else if (count == 0) {
        fprintf(out, "  Everyone is settled up.\n");
    } else {
        char text[MONEY_STR_SIZE];
        for (int i = 0; i < count; i++) {
            money_format(plan[i].amount, text, sizeof text);
            fprintf(out, "  %s pays %s: %s\n", ledger->members[plan[i].from].name,
                    ledger->members[plan[i].to].name, text);
        }
    }
    free(balances);
    free(plan);
}

void report_write_history(FILE *out, const Ledger *ledger)
{
    if (ledger->entry_count == 0) {
        fprintf(out, "  (no entries yet)\n");
        return;
    }
    char text[MONEY_STR_SIZE];
    for (int i = 0; i < ledger->entry_count; i++) {
        const Entry *e = &ledger->entries[i];
        money_format(e->amount, text, sizeof text);
        if (e->type == ENTRY_PAYMENT) {
            fprintf(out, "  %2d. payment  %s paid %s %s\n", i + 1,
                    ledger->members[e->payer].name,
                    ledger->members[e->receiver].name, text);
        } else {
            fprintf(out, "  %2d. expense  %s - %s paid %s\n", i + 1, e->description,
                    ledger->members[e->payer].name, text);
            fprintf(out, "      split:");
            for (int s = 0; s < e->share_count; s++) {
                char part[MONEY_STR_SIZE];
                money_format(e->shares[s].amount, part, sizeof part);
                fprintf(out, "%s %s %s", s == 0 ? "" : ",",
                        ledger->members[e->shares[s].member].name, part);
            }
            fprintf(out, "\n");
        }
    }
}

void report_write_summary(FILE *out, const Ledger *ledger)
{
    fprintf(out, "Shared expenses summary\n");
    fprintf(out, "-----------------------\n");
    fprintf(out, "Balances (+ = should receive, - = owes):\n");
    report_write_balances(out, ledger);
    fprintf(out, "\nSuggested payments to settle up:\n");
    report_write_plan(out, ledger);
}

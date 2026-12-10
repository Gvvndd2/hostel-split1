#include <stdlib.h>

#include "ledger.h"
#include "report.h"
#include "testutil.h"

/* Run a report function into a temporary file and return the text. */
static char *capture(void (*fn)(FILE *, const Ledger *), const Ledger *l)
{
    FILE *f = tmpfile();
    fn(f, l);
    long size = ftell(f);
    rewind(f);
    char *text = malloc((size_t)size + 1);
    size_t got = fread(text, 1, (size_t)size, f);
    text[got] = '\0';
    fclose(f);
    return text;
}

static void test_reports(void)
{
    Ledger l;
    ledger_init(&l);
    ledger_add_member(&l, "Member A");
    ledger_add_member(&l, "Member B");
    int both[] = {0, 1};

    char *text = capture(report_write_summary, &l);
    CHECK(strstr(text, "Everyone is settled up.") != NULL);
    free(text);

    text = capture(report_write_history, &l);
    CHECK(strstr(text, "no entries yet") != NULL);
    free(text);

    ledger_add_expense_equal(&l, "Groceries", 0, both, 2, 60001);
    ledger_add_payment(&l, 1, 0, 1000);

    text = capture(report_write_balances, &l);
    /* A paid 600.01, owes 300.01 -> +300.00, then received 10 -> +290.00 */
    CHECK(strstr(text, "Member A  +Rs 290.00") != NULL);
    CHECK(strstr(text, "Member B  -Rs 290.00") != NULL);
    free(text);

    text = capture(report_write_plan, &l);
    CHECK(strstr(text, "Member B pays Member A: Rs 290.00") != NULL);
    free(text);

    text = capture(report_write_history, &l);
    CHECK(strstr(text, " 1. expense  Groceries - Member A paid Rs 600.01") != NULL);
    CHECK(strstr(text, "Member A Rs 300.01, Member B Rs 300.00") != NULL);
    CHECK(strstr(text, " 2. payment  Member B paid Member A Rs 10.00") != NULL);
    free(text);

    text = capture(report_write_summary, &l);
    CHECK(strstr(text, "Balances") != NULL);
    CHECK(strstr(text, "Suggested payments") != NULL);
    free(text);

    /* Empty group must not crash. */
    Ledger empty;
    ledger_init(&empty);
    text = capture(report_write_summary, &empty);
    CHECK(strstr(text, "no members yet") != NULL);
    free(text);

    ledger_free(&l);
}

int main(void)
{
    test_reports();
    return test_summary("report");
}

#include <stdlib.h>

#include "balance.h"
#include "ledger.h"
#include "testutil.h"

/* Apply a plan to balances: the payer's balance goes up, the receiver's down. */
static void apply_plan(long long *bal, const Transfer *plan, int count)
{
    for (int i = 0; i < count; i++) {
        bal[plan[i].from] += plan[i].amount;
        bal[plan[i].to] -= plan[i].amount;
    }
}

static void test_simple_plan(void)
{
    long long bal[3] = {5000, -2000, -3000};
    Transfer plan[3];
    int count = settle_suggest(bal, 3, plan);
    CHECK_EQ(count, 2);
    /* Largest debtor (index 2) pays first. */
    CHECK_EQ(plan[0].from, 2);
    CHECK_EQ(plan[0].to, 0);
    CHECK_EQ(plan[0].amount, 3000);
    CHECK_EQ(plan[1].from, 1);
    CHECK_EQ(plan[1].to, 0);
    CHECK_EQ(plan[1].amount, 2000);
    CHECK_EQ(bal[0], 5000); /* input untouched */

    apply_plan(bal, plan, count);
    CHECK_EQ(bal[0], 0);
    CHECK_EQ(bal[1], 0);
    CHECK_EQ(bal[2], 0);
}

static void test_edge_plans(void)
{
    Transfer plan[4];
    long long zero[3] = {0, 0, 0};
    CHECK_EQ(settle_suggest(zero, 3, plan), 0);
    CHECK_EQ(settle_suggest(zero, 0, plan), 0);
    long long one[1] = {0};
    CHECK_EQ(settle_suggest(one, 1, plan), 0);

    long long pair[2] = {1, -1}; /* a single paisa still gets settled */
    CHECK_EQ(settle_suggest(pair, 2, plan), 1);
    CHECK_EQ(plan[0].from, 1);
    CHECK_EQ(plan[0].to, 0);
    CHECK_EQ(plan[0].amount, 1);

    /* Ties: the earlier member is chosen, so results are repeatable. */
    long long tie[4] = {100, 100, -100, -100};
    CHECK_EQ(settle_suggest(tie, 4, plan), 2);
    CHECK_EQ(plan[0].from, 2);
    CHECK_EQ(plan[0].to, 0);
    CHECK_EQ(plan[1].from, 3);
    CHECK_EQ(plan[1].to, 1);
}

/* Greedy is a heuristic. For these balances (in rupees) the best plan has
 * 3 payments ({+7,+2,-9} and {+8,-8}), but greedy needs 4. This test
 * documents that honestly while still checking the plan is *correct*. */
static void test_heuristic_not_minimal(void)
{
    long long bal[5] = {-900, -800, 200, 700, 800};
    Transfer plan[5];
    int count = settle_suggest(bal, 5, plan);
    CHECK_EQ(count, 4);
    CHECK(count <= 4); /* never more than n - 1 */
    apply_plan(bal, plan, count);
    for (int i = 0; i < 5; i++) {
        CHECK_EQ(bal[i], 0);
    }
}

/* Build random ledgers, check the zero-sum invariant, then check that
 * applying the suggested plan zeroes every balance. */
static void test_random_ledgers(void)
{
    srand(12345); /* fixed seed: the test is repeatable */
    for (int round = 0; round < 200; round++) {
        Ledger l;
        ledger_init(&l);
        int members = 2 + rand() % 7;
        for (int i = 0; i < members; i++) {
            char name[16];
            snprintf(name, sizeof name, "M%d", i);
            CHECK_EQ(ledger_add_member(&l, name), LEDGER_OK);
        }

        int entries = 1 + rand() % 12;
        for (int k = 0; k < entries; k++) {
            int who[MAX_MEMBERS];
            int n = 0;
            for (int i = 0; i < members; i++) {
                if (rand() % 2) {
                    who[n++] = i;
                }
            }
            if (n == 0) {
                who[n++] = rand() % members;
            }
            long long amount = 1 + rand() % 100000;
            int payer = rand() % members;
            if (rand() % 4 == 0) {
                int to = rand() % members;
                if (to != payer) {
                    CHECK_EQ(ledger_add_payment(&l, payer, to, amount), LEDGER_OK);
                }
            } else {
                CHECK_EQ(ledger_add_expense_equal(&l, "Stuff", payer, who, n, amount), LEDGER_OK);
            }
        }

        long long bal[MAX_MEMBERS];
        Transfer plan[MAX_MEMBERS];
        balance_compute(&l, bal);
        CHECK_EQ(balance_sum(bal, members), 0);

        int count = settle_suggest(bal, members, plan);
        CHECK(count >= 0 && count <= members - 1);
        apply_plan(bal, plan, count);
        int all_zero = 1;
        for (int i = 0; i < members; i++) {
            if (bal[i] != 0) {
                all_zero = 0;
            }
        }
        CHECK(all_zero);

        /* Deleting any entry keeps the sum at zero too. */
        if (l.entry_count > 0) {
            CHECK_EQ(ledger_delete_entry(&l, rand() % l.entry_count), LEDGER_OK);
            balance_compute(&l, bal);
            CHECK_EQ(balance_sum(bal, members), 0);
        }
        ledger_free(&l);
    }
}

static void test_settling_with_real_payments(void)
{
    /* Follow the plan by recording the payments in the ledger itself. */
    Ledger l;
    ledger_init(&l);
    ledger_add_member(&l, "Member A");
    ledger_add_member(&l, "Member B");
    ledger_add_member(&l, "Member C");
    int all[] = {0, 1, 2};
    CHECK_EQ(ledger_add_expense_equal(&l, "Rent", 0, all, 3, 1000001), LEDGER_OK);
    CHECK_EQ(ledger_add_expense_equal(&l, "Wifi", 1, all, 3, 59900), LEDGER_OK);

    long long bal[3];
    Transfer plan[3];
    balance_compute(&l, bal);
    int count = settle_suggest(bal, 3, plan);
    CHECK(count > 0);
    for (int i = 0; i < count; i++) {
        CHECK_EQ(ledger_add_payment(&l, plan[i].from, plan[i].to, plan[i].amount), LEDGER_OK);
    }
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 0);
    CHECK_EQ(bal[1], 0);
    CHECK_EQ(bal[2], 0);
    CHECK_EQ(settle_suggest(bal, 3, plan), 0);
    ledger_free(&l);
}

int main(void)
{
    test_simple_plan();
    test_edge_plans();
    test_heuristic_not_minimal();
    test_random_ledgers();
    test_settling_with_real_payments();
    return test_summary("balance");
}

#include "balance.h"
#include "ledger.h"
#include "testutil.h"

/* Make a ledger with members "Member A", "Member B", ... */
static void make_group(Ledger *l, int count)
{
    ledger_init(l);
    for (int i = 0; i < count; i++) {
        char name[32];
        snprintf(name, sizeof name, "Member %c", 'A' + i);
        CHECK_EQ(ledger_add_member(l, name), LEDGER_OK);
    }
}

static void test_members(void)
{
    Ledger l;
    ledger_init(&l);
    CHECK_EQ(ledger_add_member(&l, "Asha"), LEDGER_OK);
    CHECK_EQ(ledger_add_member(&l, "Ben Q"), LEDGER_OK);
    CHECK_EQ(ledger_add_member(&l, "asha"), LEDGER_NAME_DUPLICATE);  /* case-insensitive */
    CHECK_EQ(ledger_add_member(&l, "BEN q"), LEDGER_NAME_DUPLICATE);
    CHECK_EQ(ledger_add_member(&l, ""), LEDGER_NAME_EMPTY);
    CHECK_EQ(ledger_add_member(&l, " Lead"), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(ledger_add_member(&l, "Trail "), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(ledger_add_member(&l, "A|B"), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(ledger_add_member(&l, "A,B"), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(ledger_add_member(&l, "A=B"), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(ledger_add_member(&l, "tab\there"), LEDGER_NAME_BAD_CHAR);
    CHECK_EQ(l.member_count, 2);

    /* Length: exactly 30 is fine, 31 is too long. */
    char thirty[31], thirty_one[32];
    memset(thirty, 'x', 30);
    thirty[30] = '\0';
    memset(thirty_one, 'y', 31);
    thirty_one[31] = '\0';
    CHECK_EQ(ledger_add_member(&l, thirty), LEDGER_OK);
    CHECK_EQ(ledger_add_member(&l, thirty_one), LEDGER_NAME_TOO_LONG);

    CHECK_EQ(ledger_find_member(&l, "ASHA"), 0);
    CHECK_EQ(ledger_find_member(&l, "ben q"), 1);
    CHECK_EQ(ledger_find_member(&l, "nobody"), -1);

    /* resolve: name or 1-based number */
    CHECK_EQ(ledger_resolve_member(&l, "asha"), 0);
    CHECK_EQ(ledger_resolve_member(&l, "2"), 1);
    CHECK_EQ(ledger_resolve_member(&l, "3"), 2);
    CHECK_EQ(ledger_resolve_member(&l, "4"), -1);
    CHECK_EQ(ledger_resolve_member(&l, "0"), -1);
    CHECK_EQ(ledger_resolve_member(&l, ""), -1);
    CHECK_EQ(ledger_resolve_member(&l, "2x"), -1);
    CHECK_EQ(ledger_resolve_member(&l, "99999999999999999999"), -1);
    ledger_free(&l);
}

static void test_member_growth(void)
{
    /* Starts with capacity 4, so this forces several realloc calls. */
    Ledger l;
    ledger_init(&l);
    for (int i = 0; i < MAX_MEMBERS; i++) {
        char name[32];
        snprintf(name, sizeof name, "Person %d", i);
        CHECK_EQ(ledger_add_member(&l, name), LEDGER_OK);
    }
    CHECK_EQ(l.member_count, MAX_MEMBERS);
    CHECK_EQ(ledger_add_member(&l, "One Too Many"), LEDGER_TOO_MANY_MEMBERS);
    CHECK_STR(l.members[0].name, "Person 0");          /* data survived the moves */
    CHECK_STR(l.members[MAX_MEMBERS - 1].name, "Person 49");
    ledger_free(&l);
    CHECK_EQ(l.member_count, 0);
    CHECK(l.members == NULL);
}

static void test_split_equal(void)
{
    long long parts[8];

    split_equal(100, 3, parts);   /* 33 each, 1 paisa left over -> first person */
    CHECK_EQ(parts[0], 34);
    CHECK_EQ(parts[1], 33);
    CHECK_EQ(parts[2], 33);

    split_equal(1, 3, parts);     /* fewer paise than people */
    CHECK_EQ(parts[0], 1);
    CHECK_EQ(parts[1], 0);
    CHECK_EQ(parts[2], 0);

    split_equal(10, 4, parts);    /* 2 left over -> first two people */
    CHECK_EQ(parts[0], 3);
    CHECK_EQ(parts[1], 3);
    CHECK_EQ(parts[2], 2);
    CHECK_EQ(parts[3], 2);

    split_equal(900, 3, parts);   /* divides evenly: no leftover */
    CHECK_EQ(parts[0], 300);
    CHECK_EQ(parts[2], 300);

    split_equal(777, 1, parts);
    CHECK_EQ(parts[0], 777);

    /* Brute force: parts always add up to the total, and differ by <= 1. */
    for (long long total = 1; total <= 500; total++) {
        for (int n = 1; n <= 8; n++) {
            split_equal(total, n, parts);
            long long sum = 0;
            long long lo = parts[0], hi = parts[0];
            for (int i = 0; i < n; i++) {
                sum += parts[i];
                if (parts[i] < lo) lo = parts[i];
                if (parts[i] > hi) hi = parts[i];
            }
            if (sum != total || hi - lo > 1) {
                CHECK(0);
            }
        }
    }
    CHECK(1);
}

static void test_equal_expense(void)
{
    Ledger l;
    make_group(&l, 3);
    int all[] = {0, 1, 2};
    CHECK_EQ(ledger_add_expense_equal(&l, "Groceries", 1, all, 3, 10000), LEDGER_OK); /* Rs 100 */
    CHECK_EQ(l.entry_count, 1);
    const Entry *e = &l.entries[0];
    CHECK_EQ(e->type, ENTRY_EXPENSE);
    CHECK_STR(e->description, "Groceries");
    CHECK_EQ(e->payer, 1);
    CHECK_EQ(e->amount, 10000);
    CHECK_EQ(e->share_count, 3);
    /* 10000 / 3 = 3333 remainder 1: member 0 pays one extra paisa. */
    CHECK_EQ(e->shares[0].amount, 3334);
    CHECK_EQ(e->shares[1].amount, 3333);
    CHECK_EQ(e->shares[2].amount, 3333);

    long long bal[3];
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], -3334);
    CHECK_EQ(bal[1], 10000 - 3333);
    CHECK_EQ(bal[2], -3333);
    CHECK_EQ(balance_sum(bal, 3), 0);
    ledger_free(&l);
}

static void test_subset_expense(void)
{
    Ledger l;
    make_group(&l, 4);
    /* Typed in the "wrong" order: leftover still goes to the lowest index. */
    int who[] = {3, 1};
    CHECK_EQ(ledger_add_expense_equal(&l, "Pizza", 0, who, 2, 1001), LEDGER_OK);
    const Entry *e = &l.entries[0];
    CHECK_EQ(e->share_count, 2);
    CHECK_EQ(e->shares[0].member, 1);
    CHECK_EQ(e->shares[0].amount, 501);
    CHECK_EQ(e->shares[1].member, 3);
    CHECK_EQ(e->shares[1].amount, 500);

    long long bal[4];
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 1001);  /* paid for others, not in the split */
    CHECK_EQ(bal[1], -501);
    CHECK_EQ(bal[2], 0);     /* not involved at all */
    CHECK_EQ(bal[3], -500);
    CHECK_EQ(balance_sum(bal, 4), 0);
    ledger_free(&l);
}

static void test_exact_expense(void)
{
    Ledger l;
    make_group(&l, 3);
    int who[] = {0, 2};
    long long parts[] = {7000, 3000};
    CHECK_EQ(ledger_add_expense_exact(&l, "Taxi", 1, who, parts, 2, 10000), LEDGER_OK);

    long long bad_parts[] = {7000, 2999};
    CHECK_EQ(ledger_add_expense_exact(&l, "Taxi", 1, who, bad_parts, 2, 10000), LEDGER_SPLIT_MISMATCH);
    long long neg_parts[] = {11000, -1000};
    CHECK_EQ(ledger_add_expense_exact(&l, "Taxi", 1, who, neg_parts, 2, 10000), LEDGER_BAD_AMOUNT);
    CHECK_EQ(l.entry_count, 1); /* failures add nothing */

    long long bal[3];
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], -7000);
    CHECK_EQ(bal[1], 10000);
    CHECK_EQ(bal[2], -3000);
    ledger_free(&l);
}

static void test_expense_validation(void)
{
    Ledger l;
    make_group(&l, 3);
    int all[] = {0, 1, 2};
    int dup[] = {1, 1};
    int outside[] = {0, 7};
    CHECK_EQ(ledger_add_expense_equal(&l, "", 0, all, 3, 100), LEDGER_DESC_EMPTY);
    CHECK_EQ(ledger_add_expense_equal(&l, "   ", 0, all, 3, 100), LEDGER_DESC_EMPTY);
    CHECK_EQ(ledger_add_expense_equal(&l, "a|b", 0, all, 3, 100), LEDGER_DESC_BAD_CHAR);
    char long_desc[100];
    memset(long_desc, 'd', 61);
    long_desc[61] = '\0';
    CHECK_EQ(ledger_add_expense_equal(&l, long_desc, 0, all, 3, 100), LEDGER_DESC_TOO_LONG);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 5, all, 3, 100), LEDGER_BAD_MEMBER);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", -1, all, 3, 100), LEDGER_BAD_MEMBER);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, all, 3, 0), LEDGER_BAD_AMOUNT);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, all, 3, -5), LEDGER_BAD_AMOUNT);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, all, 3, MONEY_MAX_PAISE + 1), LEDGER_BAD_AMOUNT);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, all, 0, 100), LEDGER_NO_PARTICIPANTS);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, dup, 2, 100), LEDGER_DUP_PARTICIPANT);
    CHECK_EQ(ledger_add_expense_equal(&l, "x", 0, outside, 2, 100), LEDGER_BAD_MEMBER);
    CHECK_EQ(l.entry_count, 0);
    ledger_free(&l);
}

static void test_payment_and_delete(void)
{
    Ledger l;
    make_group(&l, 3);
    int all[] = {0, 1, 2};
    CHECK_EQ(ledger_add_expense_equal(&l, "Rent", 0, all, 3, 30000), LEDGER_OK);  /* 0 */
    CHECK_EQ(ledger_add_payment(&l, 1, 0, 10000), LEDGER_OK);                     /* 1 */
    CHECK_EQ(ledger_add_expense_equal(&l, "Gas", 2, all, 3, 6000), LEDGER_OK);    /* 2 */
    CHECK_EQ(l.entry_count, 3);

    CHECK_EQ(ledger_add_payment(&l, 1, 1, 100), LEDGER_SAME_PERSON);
    CHECK_EQ(ledger_add_payment(&l, 1, 9, 100), LEDGER_BAD_MEMBER);
    CHECK_EQ(ledger_add_payment(&l, 1, 0, 0), LEDGER_BAD_AMOUNT);
    CHECK_EQ(ledger_add_payment(&l, 1, 0, -100), LEDGER_BAD_AMOUNT);

    long long bal[3];
    balance_compute(&l, bal);
    /* A: +30000 -10000 -2000 (gas) -10000 (paid by B) = 8000
       B: -10000 +10000 -2000 = -2000;  C: -10000 +6000 -2000 = -6000 */
    CHECK_EQ(bal[0], 8000);
    CHECK_EQ(bal[1], -2000);
    CHECK_EQ(bal[2], -6000);
    CHECK_EQ(balance_sum(bal, 3), 0);

    /* Delete the payment (index 1): balances recompute from history. */
    CHECK_EQ(ledger_delete_entry(&l, 1), LEDGER_OK);
    CHECK_EQ(l.entry_count, 2);
    CHECK_STR(l.entries[0].description, "Rent");
    CHECK_STR(l.entries[1].description, "Gas");
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 18000);
    CHECK_EQ(bal[1], -12000);
    CHECK_EQ(bal[2], -6000);
    CHECK_EQ(balance_sum(bal, 3), 0);

    CHECK_EQ(ledger_delete_entry(&l, 5), LEDGER_BAD_INDEX);
    CHECK_EQ(ledger_delete_entry(&l, -1), LEDGER_BAD_INDEX);
    CHECK_EQ(ledger_delete_entry(&l, 1), LEDGER_OK);  /* delete last */
    CHECK_EQ(ledger_delete_entry(&l, 0), LEDGER_OK);  /* delete the only one */
    CHECK_EQ(l.entry_count, 0);
    CHECK_EQ(ledger_delete_entry(&l, 0), LEDGER_BAD_INDEX);
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 0);
    CHECK_EQ(bal[1], 0);
    CHECK_EQ(bal[2], 0);
    ledger_free(&l);
}

static void test_entry_growth(void)
{
    Ledger l;
    make_group(&l, 2);
    int both[] = {0, 1};
    for (int i = 0; i < 100; i++) { /* forces the entries array to grow */
        CHECK_EQ(ledger_add_expense_equal(&l, "Chai", i % 2, both, 2, 1500), LEDGER_OK);
    }
    CHECK_EQ(l.entry_count, 100);
    long long bal[2];
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 0);
    CHECK_EQ(bal[1], 0);
    ledger_free(&l);
}

int main(void)
{
    test_members();
    test_member_growth();
    test_split_equal();
    test_equal_expense();
    test_subset_expense();
    test_exact_expense();
    test_expense_validation();
    test_payment_and_delete();
    test_entry_growth();
    return test_summary("ledger");
}

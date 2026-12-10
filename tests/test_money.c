#include "money.h"
#include "testutil.h"

/* Parse text that must succeed and check the paise value. */
static void ok(const char *text, long long expected)
{
    long long value = -1;
    MoneyStatus st = money_parse(text, &value);
    CHECK_EQ(st, MONEY_OK);
    CHECK_EQ(value, expected);
}

/* Parse text that must fail with the given status; value must stay untouched. */
static void bad(const char *text, MoneyStatus expected)
{
    long long value = 777;
    MoneyStatus st = money_parse(text, &value);
    CHECK_EQ(st, expected);
    CHECK_EQ(value, 777);
}

static void test_valid(void)
{
    ok("0", 0);
    ok("0.00", 0);
    ok("12", 1200);
    ok("12.5", 1250);
    ok("12.50", 1250);
    ok("12.05", 1205);
    ok("0.05", 5);
    ok("0.5", 50);
    ok("007", 700);
    ok("  7.25  ", 725);
    ok("\t99.99\n", 9999);
    ok("100000000", MONEY_MAX_PAISE);       /* exactly the limit */
    ok("100000000.00", MONEY_MAX_PAISE);
}

static void test_invalid(void)
{
    bad("", MONEY_EMPTY);
    bad("    ", MONEY_EMPTY);
    bad("abc", MONEY_BAD_FORMAT);
    bad("12.345", MONEY_TOO_MANY_DECIMALS);
    bad("12.000", MONEY_TOO_MANY_DECIMALS);
    bad("-5", MONEY_NEGATIVE);
    bad("-0", MONEY_NEGATIVE);
    bad("-0.50", MONEY_NEGATIVE);
    bad("12.", MONEY_BAD_FORMAT);
    bad(".5", MONEY_BAD_FORMAT);
    bad(".", MONEY_BAD_FORMAT);
    bad("1,000", MONEY_BAD_FORMAT);
    bad("1 000", MONEY_BAD_FORMAT);
    bad("12.5x", MONEY_BAD_FORMAT);
    bad("12x", MONEY_BAD_FORMAT);
    bad("+5", MONEY_BAD_FORMAT);
    bad("1e3", MONEY_BAD_FORMAT);
    bad("0x10", MONEY_BAD_FORMAT);
    bad("12..5", MONEY_BAD_FORMAT);
    bad("1.2.3", MONEY_BAD_FORMAT);
    bad("Rs 5", MONEY_BAD_FORMAT);
    bad("100000000.01", MONEY_TOO_LARGE);
    bad("100000001", MONEY_TOO_LARGE);
    bad("99999999999999999999999", MONEY_TOO_LARGE);
}

static void test_format(void)
{
    char buf[MONEY_STR_SIZE];
    money_format(0, buf, sizeof buf);
    CHECK_STR(buf, "Rs 0.00");
    money_format(5, buf, sizeof buf);
    CHECK_STR(buf, "Rs 0.05");
    money_format(1250, buf, sizeof buf);
    CHECK_STR(buf, "Rs 12.50");
    money_format(100000, buf, sizeof buf);
    CHECK_STR(buf, "Rs 1000.00");
    money_format(-1250, buf, sizeof buf);
    CHECK_STR(buf, "-Rs 12.50");
    money_format(-1, buf, sizeof buf);
    CHECK_STR(buf, "-Rs 0.01");
    money_format(MONEY_MAX_PAISE, buf, sizeof buf);
    CHECK_STR(buf, "Rs 100000000.00");

    /* A too-small buffer must be cut off safely, not overflow. */
    char tiny[4];
    money_format(123456, tiny, sizeof tiny);
    CHECK_STR(tiny, "Rs ");
}

static void test_status_text(void)
{
    CHECK(strlen(money_status_text(MONEY_EMPTY)) > 0);
    CHECK(strlen(money_status_text(MONEY_TOO_MANY_DECIMALS)) > 0);
}

int main(void)
{
    test_valid();
    test_invalid();
    test_format();
    test_status_text();
    return test_summary("money");
}

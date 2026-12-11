/* web_api.c - glue between JavaScript and the C core. See web_api.h. */

/* open_memstream (used for the summary) is POSIX, not plain C11. */
#define _POSIX_C_SOURCE 200809L

#include "web_api.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "balance.h"
#include "ledger.h"
#include "money.h"
#include "report.h"
#include "storage.h"
#include "strbuf.h"

/* The one group the web page is working on. Not initialised until first
 * use, see current(). */
static Ledger g_ledger;
static int g_ready = 0;
static char g_error[200] = "";

static Ledger *current(void)
{
    if (!g_ready) {
        ledger_init(&g_ledger);
        g_ready = 1;
    }
    return &g_ledger;
}

static int fail(const char *message)
{
    snprintf(g_error, sizeof g_error, "%s", message);
    return -1;
}

static int fail_ledger(LedgerStatus status)
{
    return fail(ledger_status_text(status));
}

static int ok(void)
{
    g_error[0] = '\0';
    return 0;
}

void *wasm_alloc(size_t size)
{
    return malloc(size > 0 ? size : 1);
}

void wasm_free(void *ptr)
{
    free(ptr);
}

const char *web_last_error(void)
{
    return g_error;
}

int web_new_group(void)
{
    ledger_free(current());
    ledger_init(&g_ledger);
    return ok();
}

int web_load(const char *file_text)
{
    if (file_text == NULL) {
        return fail("no text to load");
    }
    Ledger loaded;
    StorageResult r = storage_parse(file_text, &loaded);
    if (r.status != STORAGE_OK) {
        if (r.line > 0) {
            snprintf(g_error, sizeof g_error, "line %d: %s", r.line, r.message);
        } else {
            fail(r.message);
        }
        return -1;
    }
    /* Only now throw the old group away, so a bad file changes nothing. */
    ledger_free(current());
    g_ledger = loaded;
    return ok();
}

char *web_save(void)
{
    char *text = storage_format(current());
    if (text == NULL) {
        fail("out of memory");
    } else {
        ok();
    }
    return text;
}

int web_add_member(const char *name)
{
    if (name == NULL) {
        return fail_ledger(LEDGER_NAME_EMPTY);
    }
    LedgerStatus st = ledger_add_member(current(), name);
    return st == LEDGER_OK ? ok() : fail_ledger(st);
}

/* Parse a comma list like "0,2,3" into who[]. Returns the count, or -1
 * after setting the error message. "*" means every member. */
static int parse_who(const char *text, int *who)
{
    const Ledger *ledger = current();
    if (text == NULL || text[0] == '\0') {
        return fail_ledger(LEDGER_NO_PARTICIPANTS);
    }
    if (strcmp(text, "*") == 0) {
        for (int i = 0; i < ledger->member_count; i++) {
            who[i] = i;
        }
        return ledger->member_count;
    }
    int count = 0;
    const char *p = text;
    for (;;) {
        char *end;
        long value = strtol(p, &end, 10);
        if (end == p) {
            return fail("participants must be a list of member numbers");
        }
        if (count >= MAX_MEMBERS) {
            return fail_ledger(LEDGER_TOO_MANY_MEMBERS);
        }
        who[count++] = (int)value;
        if (*end == '\0') {
            break;
        }
        if (*end != ',') {
            return fail("participants must be a list of member numbers");
        }
        p = end + 1;
    }
    return count;
}

/* Parse rupee strings "10,20.50" into paise, one per person. The pieces
 * go through money_parse, the same parser the command line uses. */
static int parse_amount_list(const char *text, long long *out, int expected)
{
    if (text == NULL) {
        return fail("amounts are missing");
    }
    char piece[64];
    int count = 0;
    const char *p = text;
    for (;;) {
        const char *comma = strchr(p, ',');
        size_t len = comma != NULL ? (size_t)(comma - p) : strlen(p);
        if (len >= sizeof piece) {
            return fail(money_status_text(MONEY_TOO_LARGE));
        }
        memcpy(piece, p, len);
        piece[len] = '\0';
        if (count >= expected) {
            return fail("number of amounts does not match the number of people");
        }
        MoneyStatus ms = money_parse(piece, &out[count]);
        if (ms != MONEY_OK) {
            return fail(money_status_text(ms));
        }
        count++;
        if (comma == NULL) {
            break;
        }
        p = comma + 1;
    }
    if (count != expected) {
        return fail("number of amounts does not match the number of people");
    }
    return count;
}

int web_add_expense_equal(const char *description, int payer, const char *who,
                          const char *amount_text)
{
    long long total;
    MoneyStatus ms = money_parse(amount_text, &total);
    if (ms != MONEY_OK) {
        return fail(money_status_text(ms));
    }
    int people[MAX_MEMBERS];
    int n = parse_who(who, people);
    if (n < 0) {
        return -1;
    }
    LedgerStatus st = ledger_add_expense_equal(current(), description, payer, people, n, total);
    return st == LEDGER_OK ? ok() : fail_ledger(st);
}

int web_add_expense_exact(const char *description, int payer, const char *who,
                          const char *amounts, const char *total_text)
{
    long long total;
    MoneyStatus ms = money_parse(total_text, &total);
    if (ms != MONEY_OK) {
        return fail(money_status_text(ms));
    }
    int people[MAX_MEMBERS];
    long long parts[MAX_MEMBERS];
    int n = parse_who(who, people);
    if (n < 0 || parse_amount_list(amounts, parts, n) < 0) {
        return -1;
    }
    LedgerStatus st = ledger_add_expense_exact(current(), description, payer, people,
                                               parts, n, total);
    return st == LEDGER_OK ? ok() : fail_ledger(st);
}

int web_add_payment(int from, int to, const char *amount_text)
{
    long long amount;
    MoneyStatus ms = money_parse(amount_text, &amount);
    if (ms != MONEY_OK) {
        return fail(money_status_text(ms));
    }
    LedgerStatus st = ledger_add_payment(current(), from, to, amount);
    return st == LEDGER_OK ? ok() : fail_ledger(st);
}

int web_delete_entry(int index)
{
    LedgerStatus st = ledger_delete_entry(current(), index);
    return st == LEDGER_OK ? ok() : fail_ledger(st);
}

/* ---------- JSON output ---------- */

static void json_string(StrBuf *sb, const char *text)
{
    sb_printf(sb, "\"");
    sb_add_json_escaped(sb, text);
    sb_printf(sb, "\"");
}

char *web_state_json(void)
{
    const Ledger *ledger = current();
    int n = ledger->member_count;
    long long *balances = malloc((size_t)(n > 0 ? n : 1) * sizeof(long long));
    if (balances == NULL) {
        fail("out of memory");
        return NULL;
    }
    balance_compute(ledger, balances);

    StrBuf sb;
    sb_init(&sb);
    sb_printf(&sb, "{\"members\":[");
    for (int i = 0; i < n; i++) {
        sb_printf(&sb, "%s{\"name\":", i == 0 ? "" : ",");
        json_string(&sb, ledger->members[i].name);
        sb_printf(&sb, ",\"balance\":%lld}", balances[i]);
    }
    sb_printf(&sb, "],\"entries\":[");
    for (int i = 0; i < ledger->entry_count; i++) {
        const Entry *e = &ledger->entries[i];
        sb_printf(&sb, "%s{\"index\":%d,\"type\":\"%s\",\"description\":", i == 0 ? "" : ",", i,
                  e->type == ENTRY_PAYMENT ? "payment" : "expense");
        json_string(&sb, e->type == ENTRY_PAYMENT ? "Payment" : e->description);
        sb_printf(&sb, ",\"payer\":%d,\"receiver\":%d,\"amount\":%lld,\"participants\":[",
                  e->payer, e->type == ENTRY_PAYMENT ? e->receiver : -1, e->amount);
        for (int s = 0; s < e->share_count; s++) {
            sb_printf(&sb, "%s{\"member\":%d,\"amount\":%lld}", s == 0 ? "" : ",",
                      e->shares[s].member, e->shares[s].amount);
        }
        sb_printf(&sb, "]}");
    }
    sb_printf(&sb, "]}");
    free(balances);
    char *text = sb_take(&sb);
    if (text == NULL) {
        fail("out of memory");
    } else {
        ok();
    }
    return text;
}

char *web_plan_json(void)
{
    const Ledger *ledger = current();
    int n = ledger->member_count;
    long long *balances = malloc((size_t)(n > 0 ? n : 1) * sizeof(long long));
    Transfer *plan = malloc((size_t)(n > 0 ? n : 1) * sizeof(Transfer));
    if (balances == NULL || plan == NULL) {
        free(balances);
        free(plan);
        fail("out of memory");
        return NULL;
    }
    balance_compute(ledger, balances);
    int count = n > 0 ? settle_suggest(balances, n, plan) : 0;
    if (count < 0) {
        free(balances);
        free(plan);
        fail("out of memory");
        return NULL;
    }

    StrBuf sb;
    sb_init(&sb);
    sb_printf(&sb, "{\"transfers\":[");
    for (int i = 0; i < count; i++) {
        sb_printf(&sb, "%s{\"from\":%d,\"to\":%d,\"amount\":%lld}", i == 0 ? "" : ",",
                  plan[i].from, plan[i].to, plan[i].amount);
    }
    sb_printf(&sb, "]}");
    free(balances);
    free(plan);
    char *text = sb_take(&sb);
    if (text == NULL) {
        fail("out of memory");
    } else {
        ok();
    }
    return text;
}

char *web_summary_text(void)
{
    /* The report code writes to a FILE*. open_memstream gives us a FILE*
     * that collects the text in memory instead of a real file. */
    char *text = NULL;
    size_t size = 0;
    FILE *mem = open_memstream(&text, &size);
    if (mem == NULL) {
        fail("out of memory");
        return NULL;
    }
    report_write_summary(mem, current());
    fclose(mem); /* fills in `text` and `size` */
    ok();
    return text;
}

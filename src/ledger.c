#include "ledger.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

const char *ledger_status_text(LedgerStatus status)
{
    switch (status) {
    case LEDGER_OK:
        return "ok";
    case LEDGER_NO_MEMORY:
        return "Out of memory.";
    case LEDGER_NAME_EMPTY:
        return "Name cannot be empty.";
    case LEDGER_NAME_TOO_LONG:
        return "Name is too long (max 30 characters).";
    case LEDGER_NAME_BAD_CHAR:
        return "Name cannot contain | , = control characters, or start/end with a space.";
    case LEDGER_NAME_DUPLICATE:
        return "A member with that name already exists (names ignore upper/lower case).";
    case LEDGER_TOO_MANY_MEMBERS:
        return "The group is full (max 50 members).";
    case LEDGER_DESC_EMPTY:
        return "Description cannot be empty.";
    case LEDGER_DESC_TOO_LONG:
        return "Description is too long (max 60 characters).";
    case LEDGER_DESC_BAD_CHAR:
        return "Description cannot contain | or control characters.";
    case LEDGER_BAD_MEMBER:
        return "Unknown member.";
    case LEDGER_BAD_AMOUNT:
        return "Amount must be more than zero and within the limit.";
    case LEDGER_NO_PARTICIPANTS:
        return "Choose at least one member to split between.";
    case LEDGER_DUP_PARTICIPANT:
        return "The same member was chosen more than once.";
    case LEDGER_SPLIT_MISMATCH:
        return "The parts do not add up to the total.";
    case LEDGER_SAME_PERSON:
        return "A payment must be between two different people.";
    case LEDGER_BAD_INDEX:
        return "No entry with that number.";
    }
    return "unknown error";
}

void ledger_init(Ledger *ledger)
{
    ledger->members = NULL;
    ledger->member_count = 0;
    ledger->member_capacity = 0;
    ledger->entries = NULL;
    ledger->entry_count = 0;
    ledger->entry_capacity = 0;
}

void ledger_free(Ledger *ledger)
{
    /* Every expense owns its own shares array, so free those first. */
    for (int i = 0; i < ledger->entry_count; i++) {
        free(ledger->entries[i].shares);
    }
    free(ledger->entries);
    free(ledger->members);
    ledger_init(ledger); /* leave a valid empty ledger behind */
}

/* ---------- validation ---------- */

/* Bytes below 32 and 127 are control characters (tab, newline, ...).
 * Bytes >= 128 are allowed so UTF-8 names (e.g. non-English) still work. */
static int is_control(unsigned char c)
{
    return c < 32 || c == 127;
}

LedgerStatus ledger_check_name(const char *name)
{
    size_t len = strlen(name);
    if (len == 0) {
        return LEDGER_NAME_EMPTY;
    }
    if (len > NAME_MAX_LEN) {
        return LEDGER_NAME_TOO_LONG;
    }
    if (name[0] == ' ' || name[len - 1] == ' ') {
        return LEDGER_NAME_BAD_CHAR;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        /* | , = are used as separators in the data file. */
        if (is_control(c) || c == '|' || c == ',' || c == '=') {
            return LEDGER_NAME_BAD_CHAR;
        }
    }
    return LEDGER_OK;
}

LedgerStatus ledger_check_description(const char *desc)
{
    size_t len = strlen(desc);
    if (len == 0) {
        return LEDGER_DESC_EMPTY;
    }
    if (len > DESC_MAX_LEN) {
        return LEDGER_DESC_TOO_LONG;
    }
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)desc[i];
        if (is_control(c) || c == '|') {
            return LEDGER_DESC_BAD_CHAR;
        }
    }
    /* A description that is only spaces is as good as empty. */
    for (size_t i = 0; i < len; i++) {
        if (desc[i] != ' ') {
            return LEDGER_OK;
        }
    }
    return LEDGER_DESC_EMPTY;
}

/* strcasecmp is not standard C11, so compare by hand. */
static int equal_ignore_case(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0') {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int valid_member(const Ledger *ledger, int index)
{
    return index >= 0 && index < ledger->member_count;
}

/* ---------- members ---------- */

int ledger_find_member(const Ledger *ledger, const char *name)
{
    for (int i = 0; i < ledger->member_count; i++) {
        if (equal_ignore_case(ledger->members[i].name, name)) {
            return i;
        }
    }
    return -1;
}

int ledger_resolve_member(const Ledger *ledger, const char *text)
{
    /* A name wins over a number, in case someone is called "2". */
    int found = ledger_find_member(ledger, text);
    if (found >= 0) {
        return found;
    }
    if (text[0] == '\0') {
        return -1;
    }
    long number = 0;
    for (const char *p = text; *p != '\0'; p++) {
        if (!isdigit((unsigned char)*p)) {
            return -1;
        }
        number = number * 10 + (*p - '0');
        if (number > MAX_MEMBERS) {
            return -1;
        }
    }
    if (number >= 1 && number <= ledger->member_count) {
        return (int)number - 1;
    }
    return -1;
}

LedgerStatus ledger_add_member(Ledger *ledger, const char *name)
{
    LedgerStatus status = ledger_check_name(name);
    if (status != LEDGER_OK) {
        return status;
    }
    if (ledger_find_member(ledger, name) >= 0) {
        return LEDGER_NAME_DUPLICATE;
    }
    if (ledger->member_count >= MAX_MEMBERS) {
        return LEDGER_TOO_MANY_MEMBERS;
    }

    if (ledger->member_count == ledger->member_capacity) {
        int new_capacity = ledger->member_capacity == 0 ? 4 : ledger->member_capacity * 2;
        /* Use a temporary pointer: if realloc fails it returns NULL but
         * the old block is still valid, and we must not lose it. */
        Member *bigger = realloc(ledger->members, (size_t)new_capacity * sizeof(Member));
        if (bigger == NULL) {
            return LEDGER_NO_MEMORY;
        }
        ledger->members = bigger;
        ledger->member_capacity = new_capacity;
    }

    Member *m = &ledger->members[ledger->member_count];
    memcpy(m->name, name, strlen(name) + 1); /* length already checked */
    ledger->member_count++;
    return LEDGER_OK;
}

/* ---------- splitting ---------- */

void split_equal(long long total, int n, long long *out)
{
    long long base = total / n;
    long long leftover = total % n; /* 0 .. n-1 paise that do not divide */
    for (int i = 0; i < n; i++) {
        /* The first `leftover` people pay one extra paisa each. */
        out[i] = base + (i < leftover ? 1 : 0);
    }
}

/* ---------- entries ---------- */

/* Make room for one more entry and return a pointer to the new slot,
 * or NULL if out of memory. */
static Entry *next_entry_slot(Ledger *ledger)
{
    if (ledger->entry_count == ledger->entry_capacity) {
        int new_capacity = ledger->entry_capacity == 0 ? 8 : ledger->entry_capacity * 2;
        Entry *bigger = realloc(ledger->entries, (size_t)new_capacity * sizeof(Entry));
        if (bigger == NULL) {
            return NULL;
        }
        ledger->entries = bigger;
        ledger->entry_capacity = new_capacity;
    }
    return &ledger->entries[ledger->entry_count];
}

/* Shared by the equal and exact versions: validate everything, then store. */
static LedgerStatus add_expense(Ledger *ledger, const char *desc, int payer,
                                const int *who, const long long *amounts,
                                int n, long long total)
{
    LedgerStatus status = ledger_check_description(desc);
    if (status != LEDGER_OK) {
        return status;
    }
    if (!valid_member(ledger, payer)) {
        return LEDGER_BAD_MEMBER;
    }
    if (total <= 0 || total > MONEY_MAX_PAISE) {
        return LEDGER_BAD_AMOUNT;
    }
    if (n <= 0) {
        return LEDGER_NO_PARTICIPANTS;
    }

    long long sum = 0;
    for (int i = 0; i < n; i++) {
        if (!valid_member(ledger, who[i])) {
            return LEDGER_BAD_MEMBER;
        }
        for (int j = 0; j < i; j++) {
            if (who[j] == who[i]) {
                return LEDGER_DUP_PARTICIPANT;
            }
        }
        if (amounts[i] < 0 || amounts[i] > MONEY_MAX_PAISE) {
            return LEDGER_BAD_AMOUNT;
        }
        sum += amounts[i];
    }
    if (sum != total) {
        return LEDGER_SPLIT_MISMATCH;
    }

    Share *shares = malloc((size_t)n * sizeof(Share));
    if (shares == NULL) {
        return LEDGER_NO_MEMORY;
    }
    Entry *slot = next_entry_slot(ledger);
    if (slot == NULL) {
        free(shares);
        return LEDGER_NO_MEMORY;
    }

    for (int i = 0; i < n; i++) {
        shares[i].member = who[i];
        shares[i].amount = amounts[i];
    }
    slot->type = ENTRY_EXPENSE;
    memcpy(slot->description, desc, strlen(desc) + 1); /* length checked */
    slot->payer = payer;
    slot->receiver = -1;
    slot->amount = total;
    slot->share_count = n;
    slot->shares = shares;
    ledger->entry_count++;
    return LEDGER_OK;
}

LedgerStatus ledger_add_expense_exact(Ledger *ledger, const char *desc,
                                      int payer, const int *who,
                                      const long long *amounts, int n,
                                      long long total)
{
    return add_expense(ledger, desc, payer, who, amounts, n, total);
}

LedgerStatus ledger_add_expense_equal(Ledger *ledger, const char *desc,
                                      int payer, const int *who, int n,
                                      long long total)
{
    if (n <= 0) {
        return LEDGER_NO_PARTICIPANTS;
    }
    if (n > MAX_MEMBERS) {
        return LEDGER_DUP_PARTICIPANT; /* cannot be valid: more than the group size */
    }
    if (total <= 0 || total > MONEY_MAX_PAISE) {
        return LEDGER_BAD_AMOUNT;
    }

    /* Sort a copy of `who` (insertion sort) so that "the first people"
     * who get the leftover paise are always the earliest members of the
     * group, no matter what order the user typed them in. */
    int sorted[MAX_MEMBERS];
    for (int i = 0; i < n; i++) {
        int value = who[i];
        int j = i - 1;
        while (j >= 0 && sorted[j] > value) {
            sorted[j + 1] = sorted[j];
            j--;
        }
        sorted[j + 1] = value;
    }

    long long parts[MAX_MEMBERS];
    split_equal(total, n, parts);
    return add_expense(ledger, desc, payer, sorted, parts, n, total);
}

LedgerStatus ledger_add_payment(Ledger *ledger, int from, int to, long long amount)
{
    if (!valid_member(ledger, from) || !valid_member(ledger, to)) {
        return LEDGER_BAD_MEMBER;
    }
    if (from == to) {
        return LEDGER_SAME_PERSON;
    }
    if (amount <= 0 || amount > MONEY_MAX_PAISE) {
        return LEDGER_BAD_AMOUNT;
    }
    Entry *slot = next_entry_slot(ledger);
    if (slot == NULL) {
        return LEDGER_NO_MEMORY;
    }
    slot->type = ENTRY_PAYMENT;
    slot->description[0] = '\0';
    slot->payer = from;
    slot->receiver = to;
    slot->amount = amount;
    slot->share_count = 0;
    slot->shares = NULL;
    ledger->entry_count++;
    return LEDGER_OK;
}

LedgerStatus ledger_delete_entry(Ledger *ledger, int index)
{
    if (index < 0 || index >= ledger->entry_count) {
        return LEDGER_BAD_INDEX;
    }
    free(ledger->entries[index].shares);
    /* Shift everything after it one place to the left. */
    memmove(&ledger->entries[index], &ledger->entries[index + 1],
            (size_t)(ledger->entry_count - index - 1) * sizeof(Entry));
    ledger->entry_count--;
    return LEDGER_OK;
}

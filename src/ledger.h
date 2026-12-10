/* ledger.h - the data model: members and the history of entries.
 *
 * The history (a list of expenses and payments) is the single source of
 * truth. Balances are never stored; balance.c recomputes them from the
 * history every time, so deleting an entry can never leave stale numbers.
 */
#ifndef LEDGER_H
#define LEDGER_H

#include "money.h"

#define NAME_MAX_LEN 30 /* bytes, not counting the terminating '\0' */
#define DESC_MAX_LEN 60
#define MAX_MEMBERS 50

typedef struct {
    char name[NAME_MAX_LEN + 1];
} Member;

/* How much one member owes for one expense. */
typedef struct {
    int member;         /* index into ledger->members */
    long long amount;   /* paise */
} Share;

typedef enum { ENTRY_EXPENSE, ENTRY_PAYMENT } EntryType;

typedef struct {
    EntryType type;
    char description[DESC_MAX_LEN + 1]; /* expenses only */
    int payer;          /* expense: who paid.  payment: who sent the money */
    int receiver;       /* payment only: who got the money */
    long long amount;   /* paise */
    int share_count;    /* expense only */
    Share *shares;      /* expense only, malloc'ed array of share_count */
} Entry;

typedef struct {
    Member *members;    /* dynamic array (malloc/realloc) */
    int member_count;
    int member_capacity;
    Entry *entries;     /* dynamic array (malloc/realloc) */
    int entry_count;
    int entry_capacity;
} Ledger;

typedef enum {
    LEDGER_OK = 0,
    LEDGER_NO_MEMORY,
    LEDGER_NAME_EMPTY,
    LEDGER_NAME_TOO_LONG,
    LEDGER_NAME_BAD_CHAR,
    LEDGER_NAME_DUPLICATE,
    LEDGER_TOO_MANY_MEMBERS,
    LEDGER_DESC_EMPTY,
    LEDGER_DESC_TOO_LONG,
    LEDGER_DESC_BAD_CHAR,
    LEDGER_BAD_MEMBER,        /* member index out of range */
    LEDGER_BAD_AMOUNT,        /* zero, negative or too large */
    LEDGER_NO_PARTICIPANTS,
    LEDGER_DUP_PARTICIPANT,
    LEDGER_SPLIT_MISMATCH,    /* exact parts do not add up to the total */
    LEDGER_SAME_PERSON,       /* payment from someone to themselves */
    LEDGER_BAD_INDEX          /* entry index out of range */
} LedgerStatus;

const char *ledger_status_text(LedgerStatus status);

void ledger_init(Ledger *ledger);
void ledger_free(Ledger *ledger);

/* Validation helpers (also used when loading files). */
LedgerStatus ledger_check_name(const char *name);
LedgerStatus ledger_check_description(const char *desc);

/* Members. Names are matched ignoring upper/lower case (ASCII). */
LedgerStatus ledger_add_member(Ledger *ledger, const char *name);
int ledger_find_member(const Ledger *ledger, const char *name); /* -1 if none */
/* Accepts a name OR a 1-based list number ("2"). Returns index or -1. */
int ledger_resolve_member(const Ledger *ledger, const char *text);

/* Pure helper: split `total` paise between n people as equally as
 * possible. Each gets total / n; the leftover (total % n) paise go one
 * each to the FIRST people in the list. The parts always add up to
 * exactly `total`. out[] must have room for n values. */
void split_equal(long long total, int n, long long *out);

/* Equal split between the given members. `who` lists member indexes in any
 * order; the leftover paise go to the lowest member indexes (the people
 * added to the group first). */
LedgerStatus ledger_add_expense_equal(Ledger *ledger, const char *desc,
                                      int payer, const int *who, int n,
                                      long long total);

/* Exact split: who[i] owes amounts[i] paise; they must add up to total. */
LedgerStatus ledger_add_expense_exact(Ledger *ledger, const char *desc,
                                      int payer, const int *who,
                                      const long long *amounts, int n,
                                      long long total);

/* `from` paid `to` an amount (settling a debt). */
LedgerStatus ledger_add_payment(Ledger *ledger, int from, int to,
                                long long amount);

/* Delete the entry at 0-based index. */
LedgerStatus ledger_delete_entry(Ledger *ledger, int index);

#endif

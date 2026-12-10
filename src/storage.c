#include "storage.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEADER "hostel-split 1"
#define LINE_BUF_SIZE 4096 /* 50 members * ~45 bytes + description fits easily */
#define PATH_BUF_SIZE 1024

static StorageResult make_result(StorageStatus status, int line, const char *text)
{
    StorageResult r;
    r.status = status;
    r.line = line;
    snprintf(r.message, sizeof r.message, "%s", text);
    return r;
}

/* ---------- saving ---------- */

StorageResult storage_save(const char *path, const Ledger *ledger)
{
    char tmp_path[PATH_BUF_SIZE];
    if (snprintf(tmp_path, sizeof tmp_path, "%s.tmp", path) >= (int)sizeof tmp_path) {
        return make_result(STORAGE_IO_ERROR, 0, "file path is too long");
    }

    FILE *f = fopen(tmp_path, "w");
    if (f == NULL) {
        char text[160];
        snprintf(text, sizeof text, "cannot write '%.80s': %s", tmp_path, strerror(errno));
        return make_result(STORAGE_IO_ERROR, 0, text);
    }

    fprintf(f, "%s\n", HEADER);
    fprintf(f, "# hostel-split data file. Amounts are in paise (100 paise = Rs 1).\n");

    for (int i = 0; i < ledger->member_count; i++) {
        fprintf(f, "member|%s\n", ledger->members[i].name);
    }
    for (int i = 0; i < ledger->entry_count; i++) {
        const Entry *e = &ledger->entries[i];
        if (e->type == ENTRY_PAYMENT) {
            fprintf(f, "payment|%s|%s|%lld\n", ledger->members[e->payer].name,
                    ledger->members[e->receiver].name, e->amount);
        } else {
            fprintf(f, "expense|%s|%s|%lld|", e->description,
                    ledger->members[e->payer].name, e->amount);
            for (int s = 0; s < e->share_count; s++) {
                fprintf(f, "%s%s=%lld", s == 0 ? "" : ",",
                        ledger->members[e->shares[s].member].name,
                        e->shares[s].amount);
            }
            fprintf(f, "\n");
        }
    }

    /* A write error (disk full...) may only show up at flush/close time. */
    int write_failed = ferror(f);
    if (fclose(f) != 0) {
        write_failed = 1;
    }
    if (write_failed) {
        remove(tmp_path);
        return make_result(STORAGE_IO_ERROR, 0, "error while writing the file (disk full?)");
    }

    if (rename(tmp_path, path) != 0) {
        char text[160];
        snprintf(text, sizeof text, "cannot replace '%.80s': %s", path, strerror(errno));
        remove(tmp_path);
        return make_result(STORAGE_IO_ERROR, 0, text);
    }
    return make_result(STORAGE_OK, 0, "saved");
}

/* ---------- loading ---------- */

/* Split `text` at every `sep`, writing the pieces' start addresses into
 * fields[] (at most max_fields) and replacing each separator with '\0'.
 * Returns the TOTAL number of fields found, even if more than max_fields,
 * so the caller can detect "too many fields". */
static int split_fields(char *text, char sep, char **fields, int max_fields)
{
    int count = 0;
    char *start = text;
    for (;;) {
        char *end = strchr(start, sep);
        if (count < max_fields) {
            fields[count] = start;
        }
        count++;
        if (end == NULL) {
            break;
        }
        *end = '\0';
        start = end + 1;
    }
    return count;
}

/* Parse a whole number of paise: digits only, at most 12 of them. */
static int parse_paise(const char *text, long long *out)
{
    size_t len = strlen(text);
    if (len == 0 || len > 12) {
        return 0;
    }
    for (size_t i = 0; i < len; i++) {
        if (text[i] < '0' || text[i] > '9') {
            return 0;
        }
    }
    *out = strtoll(text, NULL, 10);
    return 1;
}

/* Look up a member by name; on failure write a message and return -1. */
static int lookup(const Ledger *ledger, const char *name, StorageResult *r)
{
    int index = ledger_find_member(ledger, name);
    if (index < 0) {
        char text[160];
        snprintf(text, sizeof text, "unknown member '%.40s'", name);
        *r = make_result(STORAGE_CORRUPT, 0, text);
    }
    return index;
}

static void fail_ledger(StorageResult *r, const char *what, LedgerStatus status)
{
    char text[160];
    snprintf(text, sizeof text, "%s: %s", what, ledger_status_text(status));
    *r = make_result(STORAGE_CORRUPT, 0, text);
}

/* Parse "Name=Paise,Name=Paise,..." into who[] / amounts[]. Returns the
 * number of shares, or -1 after writing a message into r. */
static int parse_shares(const Ledger *ledger, char *text, int *who,
                        long long *amounts, StorageResult *r)
{
    char *items[MAX_MEMBERS];
    int count = split_fields(text, ',', items, MAX_MEMBERS);
    if (count > MAX_MEMBERS) {
        *r = make_result(STORAGE_CORRUPT, 0, "too many shares in one expense");
        return -1;
    }
    for (int i = 0; i < count; i++) {
        char *equals = strchr(items[i], '=');
        if (equals == NULL) {
            *r = make_result(STORAGE_CORRUPT, 0, "share must look like Name=Paise");
            return -1;
        }
        *equals = '\0';
        who[i] = lookup(ledger, items[i], r);
        if (who[i] < 0) {
            return -1;
        }
        if (!parse_paise(equals + 1, &amounts[i])) {
            *r = make_result(STORAGE_CORRUPT, 0, "share amount must be whole paise (digits only)");
            return -1;
        }
    }
    return count;
}

/* Handle one record line. Returns 1 on success, 0 on failure (r is set). */
static int parse_record(Ledger *ledger, char *line, StorageResult *r)
{
    char *f[6];
    int count = split_fields(line, '|', f, 6);

    if (strcmp(f[0], "member") == 0) {
        if (count != 2) {
            *r = make_result(STORAGE_CORRUPT, 0, "member line needs exactly: member|Name");
            return 0;
        }
        LedgerStatus st = ledger_add_member(ledger, f[1]);
        if (st != LEDGER_OK) {
            fail_ledger(r, "member", st);
            return 0;
        }
        return 1;
    }

    if (strcmp(f[0], "payment") == 0) {
        if (count != 4) {
            *r = make_result(STORAGE_CORRUPT, 0, "payment line needs: payment|From|To|Paise");
            return 0;
        }
        int from = lookup(ledger, f[1], r);
        int to = from < 0 ? -1 : lookup(ledger, f[2], r);
        long long amount;
        if (from < 0 || to < 0) {
            return 0;
        }
        if (!parse_paise(f[3], &amount)) {
            *r = make_result(STORAGE_CORRUPT, 0, "payment amount must be whole paise (digits only)");
            return 0;
        }
        LedgerStatus st = ledger_add_payment(ledger, from, to, amount);
        if (st != LEDGER_OK) {
            fail_ledger(r, "payment", st);
            return 0;
        }
        return 1;
    }

    if (strcmp(f[0], "expense") == 0) {
        if (count != 5) {
            *r = make_result(STORAGE_CORRUPT, 0,
                             "expense line needs: expense|Description|Payer|Paise|Name=Paise,...");
            return 0;
        }
        int payer = lookup(ledger, f[2], r);
        if (payer < 0) {
            return 0;
        }
        long long total;
        if (!parse_paise(f[3], &total)) {
            *r = make_result(STORAGE_CORRUPT, 0, "expense total must be whole paise (digits only)");
            return 0;
        }
        int who[MAX_MEMBERS];
        long long amounts[MAX_MEMBERS];
        int n = parse_shares(ledger, f[4], who, amounts, r);
        if (n < 0) {
            return 0;
        }
        LedgerStatus st = ledger_add_expense_exact(ledger, f[1], payer, who, amounts, n, total);
        if (st != LEDGER_OK) {
            fail_ledger(r, "expense", st);
            return 0;
        }
        return 1;
    }

    char text[160];
    snprintf(text, sizeof text, "unknown record type '%.30s'", f[0]);
    *r = make_result(STORAGE_CORRUPT, 0, text);
    return 0;
}

StorageResult storage_load(const char *path, Ledger *ledger)
{
    ledger_init(ledger);

    FILE *f = fopen(path, "r");
    if (f == NULL) {
        if (errno == ENOENT) {
            return make_result(STORAGE_NOT_FOUND, 0, "file does not exist");
        }
        char text[160];
        snprintf(text, sizeof text, "cannot open '%.60s': %s", path, strerror(errno));
        return make_result(STORAGE_IO_ERROR, 0, text);
    }

    StorageResult result = make_result(STORAGE_OK, 0, "loaded");
    char line[LINE_BUF_SIZE];
    int line_number = 0;
    int header_seen = 0;
    int ok = 1;

    while (ok && fgets(line, sizeof line, f) != NULL) {
        line_number++;
        size_t len = strlen(line);
        if (len > 0 && line[len - 1] == '\n') {
            line[--len] = '\0';
        } else if (!feof(f)) {
            /* No newline and not at the end of the file: the line did
             * not fit in our buffer. */
            result = make_result(STORAGE_CORRUPT, line_number, "line is too long");
            ok = 0;
            break;
        }
        if (len > 0 && line[len - 1] == '\r') { /* files edited on Windows */
            line[--len] = '\0';
        }
        if (len == 0 || line[0] == '#') {
            continue; /* blank line or comment */
        }

        if (!header_seen) {
            if (strcmp(line, HEADER) != 0) {
                result = make_result(STORAGE_CORRUPT, line_number,
                                     "missing header, first line must be: " HEADER);
                ok = 0;
            }
            header_seen = 1;
            continue;
        }

        if (!parse_record(ledger, line, &result)) {
            result.line = line_number;
            ok = 0;
        }
    }

    if (ok && ferror(f)) {
        result = make_result(STORAGE_IO_ERROR, 0, "error while reading the file");
        ok = 0;
    }
    fclose(f);

    if (ok && !header_seen) {
        result = make_result(STORAGE_CORRUPT, 0, "file is empty (missing header " HEADER ")");
        ok = 0;
    }
    if (!ok) {
        ledger_free(ledger); /* leaves a valid, empty ledger */
    }
    return result;
}

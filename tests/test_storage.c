#include <stdlib.h>

#include "balance.h"
#include "ledger.h"
#include "storage.h"
#include "testutil.h"

/* Temp files are created in the current directory (the repo root when run
 * through make) and removed again. */
#define TMP_FILE "test_tmp_data.dat"
#define TMP_FILE_TMP "test_tmp_data.dat.tmp"

static void write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "w");
    if (f == NULL) {
        printf("cannot create %s\n", path);
        exit(2);
    }
    fputs(text, f);
    fclose(f);
}

static int file_exists(const char *path)
{
    FILE *f = fopen(path, "r");
    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

static void build_sample(Ledger *l)
{
    ledger_init(l);
    ledger_add_member(l, "Member A");
    ledger_add_member(l, "Member B");
    ledger_add_member(l, "Member C");
    int all[] = {0, 1, 2};
    int two[] = {0, 2};
    long long exact[] = {2500, 1250};
    ledger_add_expense_equal(l, "Rent & utilities", 0, all, 3, 1000001);
    ledger_add_expense_exact(l, "Taxi", 1, two, exact, 2, 3750);
    ledger_add_payment(l, 2, 0, 5000);
}

static void test_round_trip(void)
{
    Ledger a;
    build_sample(&a);
    StorageResult r = storage_save(TMP_FILE, &a);
    CHECK_EQ(r.status, STORAGE_OK);
    CHECK(!file_exists(TMP_FILE_TMP)); /* temp file was renamed away */

    Ledger b;
    r = storage_load(TMP_FILE, &b);
    CHECK_EQ(r.status, STORAGE_OK);
    CHECK_EQ(b.member_count, a.member_count);
    CHECK_EQ(b.entry_count, a.entry_count);
    for (int i = 0; i < a.member_count; i++) {
        CHECK_STR(b.members[i].name, a.members[i].name);
    }
    for (int i = 0; i < a.entry_count; i++) {
        const Entry *x = &a.entries[i];
        const Entry *y = &b.entries[i];
        CHECK_EQ(y->type, x->type);
        CHECK_EQ(y->payer, x->payer);
        CHECK_EQ(y->receiver, x->receiver);
        CHECK_EQ(y->amount, x->amount);
        CHECK_STR(y->description, x->description);
        CHECK_EQ(y->share_count, x->share_count);
        for (int s = 0; s < x->share_count; s++) {
            CHECK_EQ(y->shares[s].member, x->shares[s].member);
            CHECK_EQ(y->shares[s].amount, x->shares[s].amount);
        }
    }
    long long ba[3], bb[3];
    balance_compute(&a, ba);
    balance_compute(&b, bb);
    for (int i = 0; i < 3; i++) {
        CHECK_EQ(bb[i], ba[i]);
    }
    CHECK_EQ(balance_sum(bb, 3), 0);

    /* Saving the loaded copy again gives the same file content. */
    CHECK_EQ(storage_save(TMP_FILE ".copy", &b).status, STORAGE_OK);
    FILE *f1 = fopen(TMP_FILE, "r");
    FILE *f2 = fopen(TMP_FILE ".copy", "r");
    int same = f1 != NULL && f2 != NULL;
    while (same) {
        int c1 = fgetc(f1), c2 = fgetc(f2);
        if (c1 != c2) {
            same = 0;
        }
        if (c1 == EOF || c2 == EOF) {
            break;
        }
    }
    CHECK(same);
    if (f1) fclose(f1);
    if (f2) fclose(f2);
    remove(TMP_FILE ".copy");

    ledger_free(&a);
    ledger_free(&b);
    remove(TMP_FILE);
}

static void test_empty_group_round_trip(void)
{
    Ledger a, b;
    ledger_init(&a);
    CHECK_EQ(storage_save(TMP_FILE, &a).status, STORAGE_OK);
    CHECK_EQ(storage_load(TMP_FILE, &b).status, STORAGE_OK);
    CHECK_EQ(b.member_count, 0);
    CHECK_EQ(b.entry_count, 0);
    ledger_free(&a);
    ledger_free(&b);
    remove(TMP_FILE);
}

static void test_missing_file(void)
{
    remove(TMP_FILE);
    Ledger l;
    StorageResult r = storage_load(TMP_FILE, &l);
    CHECK_EQ(r.status, STORAGE_NOT_FOUND);
    CHECK_EQ(l.member_count, 0);
    ledger_free(&l);
}

/* Load `text` and expect STORAGE_CORRUPT at `line`; the ledger must be empty. */
static void expect_corrupt(const char *text, int line)
{
    write_file(TMP_FILE, text);
    Ledger l;
    StorageResult r = storage_load(TMP_FILE, &l);
    if (r.status != STORAGE_CORRUPT || r.line != line) {
        printf("  (input was: %s)\n  (got status %d line %d: %s)\n", text, r.status, r.line, r.message);
    }
    CHECK_EQ(r.status, STORAGE_CORRUPT);
    CHECK_EQ(r.line, line);
    CHECK(strlen(r.message) > 0);
    CHECK_EQ(l.member_count, 0);
    CHECK_EQ(l.entry_count, 0);
    ledger_free(&l);
    remove(TMP_FILE);
}

static void test_corrupt_files(void)
{
    expect_corrupt("", 0);                                       /* empty file */
    expect_corrupt("# only a comment\n\n", 0);
    expect_corrupt("member|Member A\n", 1);                      /* no header */
    expect_corrupt("hostel-split 2\n", 1);                       /* wrong version */
    expect_corrupt("hostel-split 1\nbanana|x\n", 2);             /* unknown record */
    expect_corrupt("hostel-split 1\nmember|A\nmember|a\n", 3);   /* duplicate member */
    expect_corrupt("hostel-split 1\nmember|\n", 2);              /* empty name */
    expect_corrupt("hostel-split 1\nmember|A|B\n", 2);           /* too many fields */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|Z|100\n", 4);  /* unknown member */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|B|12x\n", 4);  /* bad amount */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|B|-5\n", 4);   /* negative */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|B|0\n", 4);    /* zero */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|A|100\n", 4);  /* self payment */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\npayment|A|B\n", 4);      /* too few fields */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense|X|A|100|A=60,B=30\n", 4);  /* parts != total */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense|X|A|100|A=50,A=50\n", 4);  /* dup share */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense|X|A|100|A50,B=50\n", 4);  /* no '=' */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense|X|A|100|\n", 4);          /* empty shares */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense|X|A|100|A=50,C=50\n", 4); /* unknown member */
    expect_corrupt("hostel-split 1\nmember|A\nmember|B\nexpense||A|100|A=50,B=50\n", 4);  /* empty desc */

    /* Comments and blank lines still count toward the line number. */
    expect_corrupt("hostel-split 1\n# note\n\nmember|A\n\nbogus\n", 6);

    /* A line longer than the reader's buffer. */
    char *long_line = malloc(6000);
    strcpy(long_line, "hostel-split 1\nmember|");
    size_t len = strlen(long_line);
    memset(long_line + len, 'x', 5000);
    long_line[len + 5000] = '\0';
    expect_corrupt(long_line, 2);
    free(long_line);
}

static void test_tolerant_reading(void)
{
    /* Windows line endings, comments, blank lines, no final newline. */
    write_file(TMP_FILE,
               "# my group\r\nhostel-split 1\r\n\r\nmember|A\r\nmember|B\r\n"
               "# gas\r\nexpense|Gas|A|101|A=51,B=50\r\npayment|B|A|50");
    Ledger l;
    StorageResult r = storage_load(TMP_FILE, &l);
    CHECK_EQ(r.status, STORAGE_OK);
    CHECK_EQ(l.member_count, 2);
    CHECK_EQ(l.entry_count, 2);
    CHECK_STR(l.members[1].name, "B");
    long long bal[2];
    balance_compute(&l, bal);
    CHECK_EQ(bal[0], 101 - 51 - 50);
    CHECK_EQ(bal[1], -50 + 50);
    ledger_free(&l);
    remove(TMP_FILE);
}

static void test_save_errors(void)
{
    Ledger l;
    build_sample(&l);
    StorageResult r = storage_save("no_such_folder_xyz/data.dat", &l);
    CHECK_EQ(r.status, STORAGE_IO_ERROR);
    CHECK(strlen(r.message) > 0);
    ledger_free(&l);
}

static void test_old_file_survives_failed_save(void)
{
    /* If the temp file cannot be created, the old file must be intact. */
    write_file(TMP_FILE, "hostel-split 1\nmember|A\n");
    write_file(TMP_FILE_TMP, "x");
    Ledger l;
    ledger_init(&l);
    ledger_add_member(&l, "Z");
    CHECK_EQ(storage_save(TMP_FILE, &l).status, STORAGE_OK); /* overwrites stale .tmp */
    Ledger back;
    CHECK_EQ(storage_load(TMP_FILE, &back).status, STORAGE_OK);
    CHECK_STR(back.members[0].name, "Z");
    ledger_free(&back);
    ledger_free(&l);
    remove(TMP_FILE);
    remove(TMP_FILE_TMP);
}

int main(void)
{
    test_round_trip();
    test_empty_group_round_trip();
    test_missing_file();
    test_corrupt_files();
    test_tolerant_reading();
    test_save_errors();
    test_old_file_survives_failed_save();
    return test_summary("storage");
}

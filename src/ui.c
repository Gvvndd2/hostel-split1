#include "ui.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "report.h"
#include "storage.h"

#define INPUT_SIZE 256
#define DEFAULT_EXPORT_FILE "split-summary.txt"

typedef struct {
    Ledger *ledger;
    const char *path;
    int dirty; /* 1 if there are changes that are not saved yet */
    int eof;   /* 1 once stdin has ended */
} Ui;

/* ---------- input helpers ---------- */

static void trim(char *text)
{
    size_t len = strlen(text);
    while (len > 0 && isspace((unsigned char)text[len - 1])) {
        text[--len] = '\0';
    }
    size_t skip = 0;
    while (isspace((unsigned char)text[skip])) {
        skip++;
    }
    if (skip > 0) {
        memmove(text, text + skip, strlen(text + skip) + 1);
    }
}

/* Print a prompt and read one line with fgets (never scanf: scanf leaves
 * the newline behind and can overflow or loop on bad input).
 * Returns 1 with a trimmed line in buf, or 0 when input has ended. */
static int ask(Ui *ui, const char *prompt, char *buf, size_t size)
{
    for (;;) {
        printf("%s", prompt);
        fflush(stdout);
        if (fgets(buf, (int)size, stdin) == NULL) {
            printf("\n");
            ui->eof = 1;
            return 0;
        }
        size_t len = strlen(buf);
        if (len > 0 && buf[len - 1] == '\n') {
            trim(buf);
            return 1;
        }
        /* No newline: either the line was longer than our buffer, or the
         * last line of the input has no newline. Throw away the rest. */
        int c;
        while ((c = getchar()) != EOF && c != '\n') {
        }
        if (c == EOF && len < size - 1) {
            trim(buf); /* a short final line without newline: accept it */
            return 1;
        }
        printf("That line is too long (max %d characters). Try again.\n", (int)size - 2);
    }
}

static void show_members(const Ledger *ledger)
{
    for (int i = 0; i < ledger->member_count; i++) {
        printf("  %d. %s\n", i + 1, ledger->members[i].name);
    }
}

/* Ask for one member by number or name. Blank cancels.
 * Returns the member index, or -1 if cancelled / input ended. */
static int ask_member(Ui *ui, const char *prompt)
{
    char buf[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, prompt, buf, sizeof buf) || buf[0] == '\0') {
            return -1;
        }
        int index = ledger_resolve_member(ui->ledger, buf);
        if (index >= 0) {
            return index;
        }
        printf("No such member. Type a number or name from the list, or press Enter to cancel.\n");
    }
}

/* Ask for a money amount greater than zero. Blank cancels.
 * Returns 1 and sets *paise, or 0 if cancelled / input ended. */
static int ask_amount(Ui *ui, const char *prompt, long long *paise)
{
    char buf[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, prompt, buf, sizeof buf) || buf[0] == '\0') {
            return 0;
        }
        MoneyStatus st = money_parse(buf, paise);
        if (st != MONEY_OK) {
            printf("%s\n", money_status_text(st));
        } else if (*paise == 0) {
            printf("Amount must be more than zero.\n");
        } else {
            return 1;
        }
    }
}

/* Ask for a comma separated list such as "1,3,Member B".
 * Returns how many members were chosen (0 = cancelled / input ended). */
static int ask_member_list(Ui *ui, const char *prompt, int *who)
{
    char buf[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, prompt, buf, sizeof buf) || buf[0] == '\0') {
            return 0;
        }
        int count = 0;
        int bad = 0;
        char *start = buf;
        while (start != NULL && !bad) {
            char *comma = strchr(start, ',');
            if (comma != NULL) {
                *comma = '\0';
            }
            trim(start);
            int index = ledger_resolve_member(ui->ledger, start);
            if (index < 0 || count >= MAX_MEMBERS) {
                printf("'%s' is not a member.\n", start);
                bad = 1;
            } else {
                who[count++] = index;
            }
            start = comma == NULL ? NULL : comma + 1;
        }
        if (!bad) {
            return count;
        }
    }
}

/* Ask a yes/no question; returns 1 for yes. Input end counts as no. */
static int ask_yes_no(Ui *ui, const char *prompt, int default_yes)
{
    char buf[INPUT_SIZE];
    if (!ask(ui, prompt, buf, sizeof buf)) {
        return 0;
    }
    if (buf[0] == '\0') {
        return default_yes;
    }
    return buf[0] == 'y' || buf[0] == 'Y';
}

/* ---------- menu actions ---------- */

static void action_add_member(Ui *ui)
{
    char buf[INPUT_SIZE];
    if (!ask(ui, "Member name (Enter to cancel): ", buf, sizeof buf) || buf[0] == '\0') {
        return;
    }
    LedgerStatus st = ledger_add_member(ui->ledger, buf);
    if (st == LEDGER_OK) {
        printf("Added %s.\n", buf);
        ui->dirty = 1;
    } else {
        printf("Could not add member: %s\n", ledger_status_text(st));
    }
}

static int need_members(const Ledger *ledger)
{
    if (ledger->member_count < 2) {
        printf("Add at least two members first (menu option 1).\n");
        return 0;
    }
    return 1;
}

/* Exact split: ask every chosen member for their part until the parts
 * add up to the total (or the user cancels). Returns 1 if amounts[] is
 * filled in correctly. */
static int ask_exact_parts(Ui *ui, const int *who, int n, long long total,
                           long long *amounts)
{
    char total_text[MONEY_STR_SIZE];
    money_format(total, total_text, sizeof total_text);

    for (;;) {
        long long sum = 0;
        printf("Enter each person's part (they must add up to %s).\n", total_text);
        for (int i = 0; i < n; i++) {
            char prompt[NAME_MAX_LEN + 40];
            snprintf(prompt, sizeof prompt, "  %s owes: ", ui->ledger->members[who[i]].name);
            char buf[INPUT_SIZE];
            /* Unlike ask_amount, a part may be 0 (that person owes nothing). */
            for (;;) {
                if (!ask(ui, prompt, buf, sizeof buf) || buf[0] == '\0') {
                    return 0;
                }
                MoneyStatus st = money_parse(buf, &amounts[i]);
                if (st == MONEY_OK) {
                    break;
                }
                printf("%s\n", money_status_text(st));
            }
            sum += amounts[i];
        }
        if (sum == total) {
            return 1;
        }
        char sum_text[MONEY_STR_SIZE];
        money_format(sum, sum_text, sizeof sum_text);
        printf("The parts add up to %s, not %s. Let's try again (Enter to cancel).\n",
               sum_text, total_text);
    }
}

static void action_add_expense(Ui *ui)
{
    Ledger *ledger = ui->ledger;
    if (!need_members(ledger)) {
        return;
    }

    char desc[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, "Description (Enter to cancel): ", desc, sizeof desc) || desc[0] == '\0') {
            return;
        }
        LedgerStatus st = ledger_check_description(desc);
        if (st == LEDGER_OK) {
            break;
        }
        printf("%s\n", ledger_status_text(st));
    }

    show_members(ledger);
    int payer = ask_member(ui, "Who paid? (number or name): ");
    if (payer < 0) {
        return;
    }
    long long total;
    if (!ask_amount(ui, "Total amount in rupees (e.g. 450 or 99.50): ", &total)) {
        return;
    }

    printf("How to split?\n"
           "  1. Equally among everyone\n"
           "  2. Equally among chosen members\n"
           "  3. Exact amounts for chosen members\n");
    char choice[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, "Choose 1-3 (Enter to cancel): ", choice, sizeof choice) || choice[0] == '\0') {
            return;
        }
        if (strlen(choice) == 1 && choice[0] >= '1' && choice[0] <= '3') {
            break;
        }
        printf("Please type 1, 2 or 3.\n");
    }

    int who[MAX_MEMBERS];
    int n = 0;
    if (choice[0] == '1') {
        for (int i = 0; i < ledger->member_count; i++) {
            who[n++] = i;
        }
    } else {
        show_members(ledger);
        n = ask_member_list(ui, "Members to split between (e.g. 1,3): ", who);
        if (n == 0) {
            return;
        }
    }

    LedgerStatus st;
    if (choice[0] == '3') {
        long long amounts[MAX_MEMBERS];
        if (!ask_exact_parts(ui, who, n, total, amounts)) {
            return;
        }
        st = ledger_add_expense_exact(ledger, desc, payer, who, amounts, n, total);
    } else {
        st = ledger_add_expense_equal(ledger, desc, payer, who, n, total);
    }

    if (st != LEDGER_OK) {
        printf("Could not add expense: %s\n", ledger_status_text(st));
        return;
    }
    ui->dirty = 1;
    printf("Expense added:\n");
    /* Show the entry we just stored so the user can see the exact split. */
    const Entry *e = &ledger->entries[ledger->entry_count - 1];
    for (int i = 0; i < e->share_count; i++) {
        char text[MONEY_STR_SIZE];
        money_format(e->shares[i].amount, text, sizeof text);
        printf("  %s owes %s\n", ledger->members[e->shares[i].member].name, text);
    }
}

static void action_add_payment(Ui *ui)
{
    if (!need_members(ui->ledger)) {
        return;
    }
    show_members(ui->ledger);
    int from = ask_member(ui, "Who paid? (number or name): ");
    if (from < 0) {
        return;
    }
    int to = ask_member(ui, "Paid to whom? (number or name): ");
    if (to < 0) {
        return;
    }
    long long amount;
    if (!ask_amount(ui, "Amount in rupees: ", &amount)) {
        return;
    }
    LedgerStatus st = ledger_add_payment(ui->ledger, from, to, amount);
    if (st == LEDGER_OK) {
        ui->dirty = 1;
        printf("Payment recorded.\n");
    } else {
        printf("Could not record payment: %s\n", ledger_status_text(st));
    }
}

static void action_delete_entry(Ui *ui)
{
    Ledger *ledger = ui->ledger;
    if (ledger->entry_count == 0) {
        printf("There are no entries to delete.\n");
        return;
    }
    report_write_history(stdout, ledger);

    char buf[INPUT_SIZE];
    for (;;) {
        if (!ask(ui, "Entry number to delete (Enter to cancel): ", buf, sizeof buf) || buf[0] == '\0') {
            return;
        }
        char *end;
        long number = strtol(buf, &end, 10);
        if (*end != '\0' || number < 1 || number > ledger->entry_count) {
            printf("Please type a number from 1 to %d.\n", ledger->entry_count);
            continue;
        }
        if (!ask_yes_no(ui, "Really delete it? (y/N): ", 0)) {
            printf("Not deleted.\n");
            return;
        }
        ledger_delete_entry(ledger, (int)number - 1);
        ui->dirty = 1;
        printf("Entry deleted. Balances were recalculated from the history.\n");
        return;
    }
}

static void action_export(Ui *ui)
{
    char name[INPUT_SIZE];
    if (!ask(ui, "Export to file (Enter for " DEFAULT_EXPORT_FILE "): ", name, sizeof name)) {
        return;
    }
    if (name[0] == '\0') {
        snprintf(name, sizeof name, "%s", DEFAULT_EXPORT_FILE);
    }
    FILE *f = fopen(name, "w");
    if (f == NULL) {
        printf("Could not open '%s' for writing.\n", name);
        return;
    }
    report_write_summary(f, ui->ledger);
    if (ferror(f) || fclose(f) != 0) {
        printf("Error while writing '%s'.\n", name);
        return;
    }
    printf("Summary written to %s - open it and paste it into your group chat.\n", name);
}

/* Returns 1 on success. */
static int save_now(Ui *ui)
{
    StorageResult r = storage_save(ui->path, ui->ledger);
    if (r.status == STORAGE_OK) {
        ui->dirty = 0;
        printf("Saved to %s.\n", ui->path);
        return 1;
    }
    printf("Save failed: %s\n", r.message);
    return 0;
}

static void print_menu(void)
{
    printf("\n=== hostel-split ===\n"
           " 1. Add member\n"
           " 2. Add expense\n"
           " 3. Record a payment\n"
           " 4. Show balances\n"
           " 5. Settle up (suggested payments)\n"
           " 6. History\n"
           " 7. Delete an entry\n"
           " 8. Export summary to a file\n"
           " 9. Save\n"
           " 0. Quit\n");
}

int ui_run(Ledger *ledger, const char *path)
{
    Ui ui = { ledger, path, 0, 0 };
    int quit = 0;

    while (!quit && !ui.eof) {
        print_menu();
        char buf[INPUT_SIZE];
        if (!ask(&ui, "Choose 0-9: ", buf, sizeof buf)) {
            break;
        }
        if (strlen(buf) != 1) {
            printf("Please type a single number from the menu.\n");
            continue;
        }
        switch (buf[0]) {
        case '1':
            action_add_member(&ui);
            break;
        case '2':
            action_add_expense(&ui);
            break;
        case '3':
            action_add_payment(&ui);
            break;
        case '4':
            printf("Balances (+ = should receive, - = owes):\n");
            report_write_balances(stdout, ledger);
            break;
        case '5':
            printf("Suggested payments:\n");
            report_write_plan(stdout, ledger);
            break;
        case '6':
            report_write_history(stdout, ledger);
            break;
        case '7':
            action_delete_entry(&ui);
            break;
        case '8':
            action_export(&ui);
            break;
        case '9':
            save_now(&ui);
            break;
        case '0':
            quit = 1;
            break;
        default:
            printf("Please choose a number from the menu.\n");
            break;
        }
    }

    int status = 0;
    if (ui.dirty) {
        if (ui.eof) {
            /* Input ended (Ctrl-D or a script): save so nothing is lost. */
            printf("Input ended - saving your changes.\n");
            status = save_now(&ui) ? 0 : 1;
        } else if (ask_yes_no(&ui, "Save changes before quitting? (Y/n): ", 1) || ui.eof) {
            status = save_now(&ui) ? 0 : 1;
        }
    }
    printf("Bye!\n");
    return status;
}

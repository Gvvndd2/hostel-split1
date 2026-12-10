/* report.h - turns the ledger into plain text (screen, chat paste, file). */
#ifndef REPORT_H
#define REPORT_H

#include <stdio.h>
#include "ledger.h"

/* "Name   +Rs 10.00" lines, one per member. */
void report_write_balances(FILE *out, const Ledger *ledger);

/* "A pays B: Rs 10.00" lines, or a "settled" message. */
void report_write_plan(FILE *out, const Ledger *ledger);

/* Numbered list of expenses and payments. */
void report_write_history(FILE *out, const Ledger *ledger);

/* Balances + plan, ready to paste into a group chat. */
void report_write_summary(FILE *out, const Ledger *ledger);

#endif

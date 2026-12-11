/* web_api.h - a small C API for the web version (WebAssembly).
 *
 * The browser's JavaScript cannot call C structs directly, so everything
 * crosses the boundary as simple numbers and text strings in wasm memory:
 *
 *   - JS calls wasm_alloc(), copies a string in, calls a web_* function,
 *     then wasm_free()s the string.
 *   - Functions that return text give back a malloc'ed string. JS reads it
 *     and passes it to wasm_free().
 *   - Functions that return int give 0 on success and -1 on failure; the
 *     reason is then available from web_last_error().
 *
 * All business logic lives in the same files the command-line app uses
 * (ledger.c, balance.c, storage.c, report.c, money.c). This file only
 * translates between those and strings. There is one group at a time.
 *
 * Members are identified by their 0-based index in the member list.
 */
#ifndef WEB_API_H
#define WEB_API_H

#include <stddef.h>

/* Memory helpers for JS. */
void *wasm_alloc(size_t size);
void wasm_free(void *ptr);

/* Text of the last failure ("" if none). Points to a static buffer: copy it
 * right away, do not free it. */
const char *web_last_error(void);

/* Start an empty group (forgets the current one). */
int web_new_group(void);

/* Replace the group with the one in save-file text (the CLI's format).
 * On failure the current group is left untouched. */
int web_load(const char *file_text);

/* The group as save-file text (malloc'ed, free with wasm_free) or NULL. */
char *web_save(void);

int web_add_member(const char *name);

/* `who` is "*" for every member, or a comma list of member indexes such as
 * "0,2,3". `amount_text` is rupees typed by the user, e.g. "250.50". */
int web_add_expense_equal(const char *description, int payer, const char *who,
                          const char *amount_text);

/* Exact split: `who` is a comma list of member indexes and `amounts` is a
 * comma list of rupee strings, one per person in the same order. They must
 * add up to `total_text`. */
int web_add_expense_exact(const char *description, int payer, const char *who,
                          const char *amounts, const char *total_text);

int web_add_payment(int from, int to, const char *amount_text);

/* Delete the history entry at 0-based `index`. */
int web_delete_entry(int index);

/* JSON text (malloc'ed, free with wasm_free) or NULL on error:
 *   state: {"members":[{"name","balance"}],
 *           "entries":[{"index","type","description","payer","receiver",
 *                       "amount","participants":[{"member","amount"}]}]}
 *   plan:  {"transfers":[{"from","to","amount"}]}
 * All amounts are integer paise. */
char *web_state_json(void);
char *web_plan_json(void);

/* Plain-text summary for pasting into a chat (same text as the CLI). */
char *web_summary_text(void);

#endif

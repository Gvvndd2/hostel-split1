/* ui.h - the interactive numbered menu. */
#ifndef UI_H
#define UI_H

#include "ledger.h"

/* Run the menu until the user quits or input ends (EOF).
 * `path` is the data file used by Save and the auto-save on exit.
 * Returns 0 on a normal exit, 1 if the final save failed. */
int ui_run(Ledger *ledger, const char *path);

#endif

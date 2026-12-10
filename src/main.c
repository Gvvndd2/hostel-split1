#include <stdio.h>
#include <string.h>

#include "ledger.h"
#include "storage.h"
#include "ui.h"

#define DEFAULT_FILE "split.dat"

static void usage(const char *program)
{
    printf("Usage: %s [-f FILE]\n"
           "  -f FILE   data file to load and save (default: %s)\n"
           "  -h        show this help\n",
           program, DEFAULT_FILE);
}

int main(int argc, char **argv)
{
    const char *path = DEFAULT_FILE;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-f") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "error: -f needs a file name\n");
                usage(argv[0]);
                return 2;
            }
            path = argv[++i];
        } else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "error: unknown option '%s'\n", argv[i]);
            usage(argv[0]);
            return 2;
        }
    }

    Ledger ledger;
    StorageResult r = storage_load(path, &ledger);
    if (r.status == STORAGE_NOT_FOUND) {
        printf("No data file '%s' yet - starting a new group.\n", path);
    } else if (r.status != STORAGE_OK) {
        /* Refuse to continue: saving later would overwrite the user's file. */
        if (r.line > 0) {
            fprintf(stderr, "error: %s:%d: %s\n", path, r.line, r.message);
        } else {
            fprintf(stderr, "error: %s: %s\n", path, r.message);
        }
        return 1;
    } else {
        printf("Loaded %d member(s) and %d entr%s from %s.\n", ledger.member_count,
               ledger.entry_count, ledger.entry_count == 1 ? "y" : "ies", path);
    }

    int status = ui_run(&ledger, path);
    ledger_free(&ledger);
    return status;
}

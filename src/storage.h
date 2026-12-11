/* storage.h - save/load the ledger as a human-readable text file.
 *
 * File format (one record per line, fields separated by '|'):
 *
 *   hostel-split 1                      <- header, must come first
 *   # comment lines and blank lines are ignored
 *   member|Name
 *   expense|Description|Payer|TotalPaise|Name=Paise,Name=Paise,...
 *   payment|From|To|Paise
 *
 * Money in the file is whole paise (1250 = Rs 12.50), never decimals.
 * Records are replayed in order, so a member line must come before it
 * is used.
 */
#ifndef STORAGE_H
#define STORAGE_H

#include "ledger.h"

typedef enum {
    STORAGE_OK = 0,
    STORAGE_NOT_FOUND, /* load only: file does not exist (= new group) */
    STORAGE_IO_ERROR,  /* could not open/read/write */
    STORAGE_CORRUPT    /* file exists but its content is wrong */
} StorageStatus;

typedef struct {
    StorageStatus status;
    int line;          /* 1-based line of the problem, 0 if not about a line */
    char message[160]; /* what went wrong, for the user */
} StorageResult;

/* Load `path` into `ledger` (which is initialised by this function).
 * On any failure the ledger is left valid and empty. */
StorageResult storage_load(const char *path, Ledger *ledger);

/* Same as storage_load, but the file text is already in memory (a
 * '\0'-terminated string). Used by the web version, which has no files.
 * `ledger` is initialised by this function; on failure it is left empty. */
StorageResult storage_parse(const char *text, Ledger *ledger);

/* The text storage_save would write, as a malloc'ed string the caller must
 * free(). Returns NULL if memory runs out. */
char *storage_format(const Ledger *ledger);

/* Write to "<path>.tmp" first, then rename over `path`, so a crash while
 * saving cannot destroy the old file. */
StorageResult storage_save(const char *path, const Ledger *ledger);

#endif

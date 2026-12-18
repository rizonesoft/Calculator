#pragma once
#include "store.h"

/* Each call owns a short cross-process transaction. */
typedef enum {
    FILE_LOADED,
    FILE_FIRST_USE,
    FILE_RECOVERED,
    FILE_UNREADABLE,
    FILE_INCOMPATIBLE,
    FILE_NO_MEMORY,
    FILE_QUARANTINE_FAILED,
    FILE_SAVE_FAILED,
    FILE_RELOAD_REQUIRED,
    FILE_SAVED,
    FILE_OPENED
} FileStatus;

typedef struct {
    char *path; /* owned, immutable for this session */
    bool loaded;
} StoreFile;

/* Zero-initialize once. Close after the final save, including on error. */
FileStatus store_file_open(StoreFile *file);
void store_file_close(StoreFile *file);

/* Publish a new owner only for loaded, first use and recovered. The caller releases
 * its previous state. A failed read disallows saving until an explicit reload. */
FileStatus store_file_load(StoreFile *file, Store **out);
FileStatus store_file_save(StoreFile *file, const Store *state);

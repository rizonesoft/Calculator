#pragma once
#include "store.h"

/* File transaction primitives. The host supplies the resolved per-user path and holds
 * exclusive process coordination throughout each call, including any quarantine. */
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
    FILE_SAVED
} FileStatus;

typedef struct {
    const char *path; /* borrowed, immutable for this session */
    bool loaded;
} StoreFile;

/* Publish a new owner only for loaded, first use and recovered. The caller releases
 * its previous state. A failed read disallows saving until an explicit reload. */
FileStatus store_load_locked(StoreFile *file, Store **out);
FileStatus store_save_locked(StoreFile *file, const Store *state);
